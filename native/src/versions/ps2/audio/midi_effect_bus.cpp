#include "versions/ps2/audio/midi_effect_bus.h"
#include "versions/ps2/audio/midi_host_driver.h"
#include "versions/ps2/content/sound_sequence.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <utility>

namespace recvx
{
static int32_t apply_volume(int32_t value, int16_t volume)
{
    const int64_t product = int64_t{value} * volume;
    return product >= 0 ? static_cast<int32_t>(product / 32768) :
        static_cast<int32_t>(-((-product + 32767) / 32768));
}

static int32_t clamp_mix(int64_t value)
{
    return static_cast<int32_t>(std::clamp<int64_t>(value, -32768, 32767));
}

static bool supported_mixer_profile(const MidiEffectBusState &state)
{
    // Only the captured voice-only routing is supported. In this profile
    // PlayMode=1, Mute=0, master Reg_VOL=0x3fff (sweep disabled).
    // ADMA input is outside this interface; external wet gates must be zero
    // so independent per-core reverb can precede the external dry mix.
    if (state.configured != 1 || state.source_profile != 1 ||
        state.mixer_profile != 1 || state.registers_bound != 1)
        return false;
    const int32_t dry[2][6] = {
        {-1, -1, -1, -1, 0, 0}, {-1, -1, -1, -1, -1, -1}};
    const int32_t wet[2][6] = {
        {0, 0, -1, -1, 0, 0}, {0, 0, -1, -1, 0, 0}};
    if (std::memcmp(state.dry_gate, dry, sizeof(dry)) ||
        std::memcmp(state.wet_gate_signed, wet, sizeof(wet))) return false;
    for (unsigned core = 0; core < 2; ++core)
        for (unsigned side = 0; side < 2; ++side)
            if (state.master_volume[core][side] != 32766 ||
                state.ext_volume[core][side] != (core ? 32767 : 0))
                return false;
    return true;
}

int midi_effect_bus_init(MidiEffectBusState *state)
{
    if (!state) return RECVX_SOUND_SEQUENCE_INVALID;
    *state = MidiEffectBusState{};
    state->configured = 1;
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_set(MidiEffectBusState *state, unsigned core,
    int16_t depth, uint8_t mode)
{
    if (!state || core >= 2 || mode >= 10)
        return state && state->configured ? RECVX_SOUND_SEQUENCE_INVALID :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!state->configured) return RECVX_SOUND_SEQUENCE_REQUIRED;
    MidiEffectBusState next = *state;
    next.depth[core] = depth;
    next.mode[core] = mode;
    // TSNDDRV same-mode7808/7828 writes both signed FxVol registers. The
    // validated mode5 geometry/coefficients survive a depth-only update.
    if (next.source_profile == 1 && mode == 5) {
        next.effect_volume[core][0] = depth;
        next.effect_volume[core][1] = depth;
    }
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_bind_registers(MidiEffectBusState *state,
    const uint8_t wet_gate[2], const int16_t effect_volume[2][2],
    const uint32_t effect_start[2], const uint32_t effect_end[2])
{
    if (!state || !wet_gate || !effect_volume || !effect_start || !effect_end)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!state->configured) return RECVX_SOUND_SEQUENCE_REQUIRED;
    for (unsigned core = 0; core < 2; ++core) {
        if (effect_start[core] > effect_end[core] ||
            effect_end[core] >= 0x100000u)
            return RECVX_SOUND_SEQUENCE_INVALID;
    }
    MidiEffectBusState next = *state;
    for (unsigned core = 0; core < 2; ++core) {
        next.wet_gate[core] = wet_gate[core];
        next.effect_volume[core][0] = effect_volume[core][0];
        next.effect_volume[core][1] = effect_volume[core][1];
        next.effect_start[core] = effect_start[core];
        next.effect_end[core] = effect_end[core];
    }
    next.registers_bound = 1;
    next.source_profile = 0;
    next.mixer_profile = 0;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_bind_us_v263_profile(MidiEffectBusState *state)
{
    if (!state) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!state->configured) return RECVX_SOUND_SEQUENCE_REQUIRED;
    /* Values are fixed-width fields from the matching v2.6.3 SPU2 V_Core
     * snapshot, not pointers into the serialized file.  The two effect RAM
     * windows are expressed in SPU2 word addresses. */
    MidiEffectBusState next = *state;
    next.effect_start[0] = 0x0a910u;
    next.effect_end[0] = 0x0ffffu;
    next.effect_start[1] = 0xfa910u;
    next.effect_end[1] = 0xfffffu;
    next.effect_volume[0][0] = 4096;
    next.effect_volume[0][1] = 4096;
    next.effect_volume[1][0] = 4096;
    next.effect_volume[1][1] = 4096;
    next.registers_bound = 1;
    next.source_profile = 1;
    next.master_volume[0][0] = 32766;
    next.master_volume[0][1] = 32766;
    next.master_volume[1][0] = 32766;
    next.master_volume[1][1] = 32766;
    next.ext_volume[0][0] = 0;
    next.ext_volume[0][1] = 0;
    next.ext_volume[1][0] = 32767;
    next.ext_volume[1][1] = 32767;
    const int32_t dry[2][6] = {
        {-1, -1, -1, -1, 0, 0},
        {-1, -1, -1, -1, -1, -1},
    };
    const int32_t wet[2][6] = {
        {0, 0, -1, -1, 0, 0},
        {0, 0, -1, -1, 0, 0},
    };
    std::memcpy(next.dry_gate, dry, sizeof(dry));
    std::memcpy(next.wet_gate_signed, wet, sizeof(wet));
    next.mixer_profile = 1;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_process(const MidiEffectBusState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output,
    unsigned count)
{
    if (!state || !input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!state->configured) return RECVX_SOUND_SEQUENCE_REQUIRED;
    /* PCSX2's mixer gates the wet input before DoReverb and applies FxVol only
     * after the effect output.  The native host has not bound those buffers or
     * coefficients yet, so even a zero-depth configured mode cannot be
     * accepted as equivalent playback. */
    if (state->mode[0] || state->mode[1] || state->depth[0] || state->depth[1])
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (state->registers_bound) {
        /* A bound wet route still needs the effect algorithm and delay memory. */
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
    for (unsigned i = 0; i < count; ++i) {
        if (input[i].wet_left[0] || input[i].wet_right[0] ||
            input[i].wet_left[1] || input[i].wet_right[1])
            return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
    std::memcpy(output, input, sizeof(*output) * count);
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_validate_reverb(const MidiEffectBusState *state,
    const Spu2ReverbState *reverb)
{
    if (!state || !reverb) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!supported_mixer_profile(*state))
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!reverb->initialized) return RECVX_SOUND_SEQUENCE_REQUIRED;
    // Mode5 coefficients/window are bound; signed depth changes are output
    // gain writes, not a reset or a change to delay/FIR/sample history.
    for (unsigned core = 0; core < 2; ++core) {
        const auto &profile = reverb->core[core].profile();
        if (state->mode[core] != 5 ||
            state->effect_start[core] != profile.effects_start ||
            state->effect_end[core] != profile.effects_end ||
            state->effect_volume[core][0] != state->depth[core] ||
            state->effect_volume[core][1] != state->depth[core])
            return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
    return RECVX_SOUND_SEQUENCE_OK;
}

static int process_reverb_staged(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input,
    RecvxMidiHostBuses *output, unsigned count)
{
    if (!input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    const int validated = midi_effect_bus_validate_reverb(state, reverb);
    if (validated) return validated;
    for (unsigned core = 0; core < 2; ++core) {
        const int result = reverb->core[core].set_effect_volume(
            state->effect_volume[core][0], state->effect_volume[core][1]);
        if (result) return result;
    }
    std::array<RecvxMidiHostBuses, 200> block{};
    const int result = detail::spu2_reverb_process_staged(reverb, input, block.data(), count);
    if (result) return result;
    std::copy_n(block.data(), count, output);
    return RECVX_SOUND_SEQUENCE_OK;
}

int midi_effect_bus_process_reverb(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input,
    RecvxMidiHostBuses *output, unsigned count)
{
    if (!state || !reverb || !input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        Spu2ReverbState next = *reverb;
        std::array<RecvxMidiHostBuses,200> block{};
        const int result=process_reverb_staged(state,&next,input,block.data(),count);
        if (result) return result;
        *reverb=std::move(next);
        std::copy_n(block.data(),count,output);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) {
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
}

int midi_effect_bus_mix_output(const MidiEffectBusState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output,
    unsigned count)
{
    if (!state || !input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!supported_mixer_profile(*state))
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    // Input is already the per-core dry + scaled reverb sum. Never discard
    // an unprocessed wet bus, including one appearing late in a block.
    for (unsigned i = 0; i < count; ++i)
        for (unsigned core = 0; core < 2; ++core)
            if (input[i].wet_left[core] || input[i].wet_right[core])
                return RECVX_SOUND_SEQUENCE_REQUIRED;
        std::array<RecvxMidiHostBuses, 200> block{};
        for (unsigned i = 0; i < count; ++i) {
            const int32_t c0l = apply_volume(clamp_mix(input[i].dry_left[0]),
                state->master_volume[0][0]);
            const int32_t c0r = apply_volume(clamp_mix(input[i].dry_right[0]),
                state->master_volume[0][1]);
            const int32_t extl = apply_volume(c0l, state->ext_volume[1][0]);
            const int32_t extr = apply_volume(c0r, state->ext_volume[1][1]);
            const int32_t c1l = apply_volume(
                clamp_mix(int64_t{input[i].dry_left[1]} + extl),
                state->master_volume[1][0]);
            const int32_t c1r = apply_volume(
                clamp_mix(int64_t{input[i].dry_right[1]} + extr),
                state->master_volume[1][1]);
            block[i].dry_left[0] = c1l;
            block[i].dry_right[0] = c1r;
        }
        std::copy_n(block.data(), count, output);
        return RECVX_SOUND_SEQUENCE_OK;
}

namespace
{
struct ReverbSubmission
{
    const MidiEffectBusState *state;
    Spu2ReverbState *reverb;
    RecvxMidiHostSink sink;
    void *context;
    Spu2ReverbState *scratch = nullptr;
};

int reverb_submit(void *context, const RecvxMidiHostBuses *input, unsigned count)
{
    auto &submission = *static_cast<ReverbSubmission *>(context);
    // Reuse the service's two private delay windows at steady state.
    // Standalone submissions have no persistent owner and stage locally.
    try {
        std::optional<Spu2ReverbState> local;
        auto &next = submission.scratch ? *submission.scratch : local.emplace();
        next = *submission.reverb;
        std::array<RecvxMidiHostBuses, 200> output{};
        std::array<RecvxMidiHostBuses, 200> mixed{};
        const int result = process_reverb_staged(submission.state,
            &next, input, output.data(), count);
        if (result) return result;
        const int mixed_result = midi_effect_bus_mix_output(submission.state,
            output.data(), mixed.data(), count);
        if (mixed_result) return mixed_result;
        const int accepted = submission.sink(submission.context, mixed.data(), count);
        if (accepted) return accepted;
        // Publish only after acceptance. Rejection never swaps history,
        // including on the first retry after a control change.
        for (unsigned core = 0; core < 2; ++core)
            submission.reverb->core[core].swap(next.core[core]);
        std::swap(submission.reverb->initialized, next.initialized);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}
}

int midi_effect_bus_process_submit(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input, unsigned count,
    RecvxMidiHostSink sink, void *context)
{
    if (!state || !reverb || !input || !count || count>200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    ReverbSubmission submission{state,reverb,sink,context};
    return reverb_submit(&submission,input,count);
}

int midi_effect_bus_render_submit(RecvxMidiHostSession *session,
    const MidiEffectBusState *state, Spu2ReverbState *reverb, unsigned count,
    RecvxMidiHostSink sink, void *context)
{
    if (!session || !state || !reverb || !count)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    ReverbSubmission submission{state, reverb, sink, context};
    return recvx_midi_host_render_submit(session, count, reverb_submit, &submission);
}

int MidiEffectBusDelivery::submit(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input, unsigned count,
    RecvxMidiHostSink sink, void *context)
{
    if (!state || !reverb || !input || !count || count > 200 ||
        (pending_count_ && count != pending_count_)) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    const auto controls = pending_count_ ? pending_state_ : *state;
    struct Forward {
        RecvxMidiHostSink sink;
        void *context;
        bool invoked;
    } forward{sink, context, false};
    const auto publish = [](void *opaque, const RecvxMidiHostBuses *frames, unsigned frames_count) -> int {
        auto &target = *static_cast<Forward *>(opaque);
        target.invoked = true;
        return target.sink(target.context, frames, frames_count);
    };
    ReverbSubmission submission{&controls, reverb, publish, &forward, &scratch_};
    const int result = reverb_submit(&submission, input, count);
    if (!result) pending_count_ = 0;
    else if (forward.invoked && !pending_count_) {
        pending_state_ = controls;
        pending_count_ = count;
    }
    return result;
}

int midi_effect_bus_render_driver_submit(MidiHostDriver *driver,
    const MidiEffectBusState *state, Spu2ReverbState *reverb, unsigned count,
    RecvxMidiHostSink sink, void *context)
{
    if (!driver || !state || !reverb || !count)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    ReverbSubmission submission{state, reverb, sink, context};
    return driver->render_submit(count, reverb_submit, &submission);
}

extern "C" int recvx_midi_effect_bus_init(RecvxMidiEffectBusOpaque *opaque)
{
    static_assert(sizeof(MidiEffectBusState) <= sizeof(RecvxMidiEffectBusOpaque));
    if (!opaque) return RECVX_SOUND_SEQUENCE_INVALID;
    MidiEffectBusState state{};
    const int result = midi_effect_bus_init(&state);
    if (!result) std::memcpy(opaque->bytes, &state, sizeof(state));
    return result;
}

extern "C" int recvx_midi_effect_bus_set(RecvxMidiEffectBusOpaque *opaque,
    unsigned core, int16_t depth, uint8_t mode)
{
    if (!opaque) return RECVX_SOUND_SEQUENCE_INVALID;
    MidiEffectBusState state{};
    std::memcpy(&state, opaque->bytes, sizeof(state));
    const int result = midi_effect_bus_set(&state, core, depth, mode);
    if (!result) std::memcpy(opaque->bytes, &state, sizeof(state));
    return result;
}

extern "C" int recvx_midi_effect_bus_bind_registers(
    RecvxMidiEffectBusOpaque *opaque, const uint8_t wet_gate[2],
    const int16_t effect_volume[2][2], const uint32_t effect_start[2],
    const uint32_t effect_end[2])
{
    if (!opaque) return RECVX_SOUND_SEQUENCE_INVALID;
    MidiEffectBusState state{};
    std::memcpy(&state, opaque->bytes, sizeof(state));
    const int result = midi_effect_bus_bind_registers(&state, wet_gate,
        effect_volume, effect_start, effect_end);
    if (!result) std::memcpy(opaque->bytes, &state, sizeof(state));
    return result;
}

extern "C" int recvx_midi_effect_bus_bind_us_v263_profile(
    RecvxMidiEffectBusOpaque *opaque)
{
    if (!opaque) return RECVX_SOUND_SEQUENCE_INVALID;
    MidiEffectBusState state{};
    std::memcpy(&state, opaque->bytes, sizeof(state));
    const int result = midi_effect_bus_bind_us_v263_profile(&state);
    if (!result) std::memcpy(opaque->bytes, &state, sizeof(state));
    return result;
}
}
