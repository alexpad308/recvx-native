#include "versions/ps2/content/sound_lfo.h"

uint32_t recvx_sound_synth_step(uint32_t interval_us)
{
    const uint32_t shifted = interval_us << 8;
    return (uint32_t)(((uint64_t)shifted * UINT32_C(0x10624dd3)) >> 38);
}

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static int16_t signed16(unsigned value)
{
    value &= 65535;
    return (int16_t)(value < 32768 ? (int)value : (int)value - 65536);
}
static int random16(uint32_t *rng)
{
    *rng = *rng * 0x41c64e6du + 0x3039u;
    return signed16(*rng >> 16);
}
static int valid(const RecvxSoundLfo *w)
{
    if (!w || w->bound != 1 || w->mode > 6 || w->release_enabled > 1) return 0;
    if (!w->mode && !w->release_enabled) return 1; /* Disabled source ignores stale work. */
    if (w->waveform < 1 || w->waveform > 5 || w->phase > 65535 ||
        w->phase_step > 65536 || w->fade_step > 65536) return 0;
    if ((w->mode == 1 || w->mode == 4) && !w->remaining) return 0;
    if ((w->mode == 2 || w->mode == 5) && (!w->fade_step || w->gain > 65536)) return 0;
    return 1;
}
static void start(RecvxSoundLfo *w)
{
    if (w->delay) { w->mode = 1; w->remaining = w->delay; }
    else if (w->fade_step) { w->mode = 2; w->gain = 0; }
    else w->mode = 3;
}

int recvx_sound_lfo_begin(const RecvxSoundProgramView *view, unsigned amplitude,
    uint32_t step, uint32_t *rng, RecvxSoundLfo *work)
{
    if (!view || !work || amplitude > 1) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundLfo next = *work;
    next.mode = next.release_enabled = 0;
    next.output = 0; next.bound = 1;
    const unsigned flags = view->sample[40] & (amplitude ? 0x70u : 7u);
    const unsigned wave = view->program[14 + amplitude];
    if (!flags || !wave || (!(wave & 128u) && wave >= 7)) {
        *work = next;
        return RECVX_SOUND_PROGRAM_OK;
    }
    if (wave > 5) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (!rng) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (!step) return RECVX_SOUND_PROGRAM_INVALID;
    const unsigned delay = word(view->sample + 32 + amplitude * 4);
    const unsigned fade = word(view->sample + 34 + amplitude * 4);
    const unsigned cycle = word(view->program + 20 + amplitude * 2);
    /* Source ADDU wraps before DIVU, delay stores only the low halfword. */
    next.delay = (uint16_t)(((uint32_t)(delay * 256u + step / 2)) / step);
    const uint32_t fade_ticks = (uint32_t)(fade * 256u + step / 2) / step;
    next.fade_step = fade_ticks ? 65536u / fade_ticks : 0;
    if (fade_ticks && !next.fade_step) next.fade_step = 1;
    const uint32_t cycle_ticks = (uint32_t)(cycle * 256u + step / 2) / step;
    if (!cycle_ticks) return RECVX_SOUND_PROGRAM_INVALID;
    next.phase_step = 65536u / cycle_ticks;
    uint32_t next_rng = *rng;
    const int random = random16(&next_rng);
    int phase = (int)(view->program[18 + amplitude] * 256u) * random / 65536 +
                view->program[16 + amplitude] * 256;
    if (phase < 0) phase += 65536;
    else if (phase > 65535) phase -= 65536;
    next.phase = (uint32_t)phase;
    next.waveform = (uint8_t)wave;
    next.release_enabled = (flags & 0x66u) != 0;
    if (flags & 0x55u) start(&next);
    *work = next;
    *rng = next_rng;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_lfo_tick(RecvxSoundLfo *work, uint32_t *rng)
{
    if (!valid(work)) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundLfo next = *work;
    uint32_t next_rng = rng ? *rng : 0;
    int value = 0;
    if (next.mode >= 2 && next.mode <= 5) {
        next.phase += next.phase_step;
        const int wrapped = next.phase > 65535;
        if (wrapped) next.phase -= 65536;
        const int phase = (int)next.phase;
        switch (next.waveform) {
        case 1: value = (phase - 32768) / 2; if ((phase - 32768) < 0 && (phase & 1)) --value; break;
        case 2: value = (32767 - phase) / 2; if (phase > 32767 && !(phase & 1)) --value; break;
        case 3: value = phase > 49151 ? phase - 65536 : phase > 16384 ? 32768 - phase : phase; break;
        case 4: value = phase > 32767 ? 16384 : -16384; break;
        case 5:
            if (wrapped) {
                if (!rng) return RECVX_SOUND_PROGRAM_REQUIRED;
                const int random = random16(&next_rng);
                value = random / 4;
                if (random < 0 && random % 4) --value;
            } else value = next.output;
            break;
        default: return RECVX_SOUND_PROGRAM_REQUIRED;
        }
    }
    switch (next.mode) {
    case 1:
        if (!--next.remaining) {
            next.mode = next.fade_step ? 2 : 3;
            if (next.fade_step) next.gain = 0;
        }
        break;
    case 2:
        value = (int)((int64_t)value * next.gain / 65536);
        next.gain += next.fade_step;
        if (next.gain > 65535) next.mode = 3;
        break;
    case 4:
        if (!--next.remaining) {
            next.mode = next.fade_step ? 5 : 6;
            if (next.fade_step) next.gain = 65536;
        }
        break;
    case 5: {
        value = (int)((int64_t)value * next.gain / 65536);
        const int32_t gain = (int32_t)next.gain - (int32_t)next.fade_step;
        next.gain = (uint32_t)gain;
        if (gain <= 0) next.mode = 6;
        break;
    }
    default: break;
    }
    next.output = (int16_t)value;
    *work = next;
    if (rng) *rng = next_rng;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_lfo_release(RecvxSoundLfo *work)
{
    if (!valid(work)) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundLfo next = *work;
    if (next.release_enabled) {
        if (!next.mode) start(&next);
        else if (next.mode == 2 || next.mode == 3) {
            if (next.delay) { next.mode = 4; next.remaining = next.delay; }
            else if (next.fade_step) { next.mode = 5; next.gain = 65536; }
            else next.mode = 6;
        } else next.mode = 6;
    }
    *work = next;
    return RECVX_SOUND_PROGRAM_OK;
}
