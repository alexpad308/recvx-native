#include "versions/ps2/content/sound_program.h"
#include <string.h>
#include "versions/ps2/content/sound_pitch_tables.h"

typedef struct Bytes { const unsigned char *data; uint32_t size; } Bytes;
static uint16_t u16(const unsigned char *p) { return (uint16_t)(p[0] | (unsigned)p[1]<<8); }
static uint32_t u32(const unsigned char *p) { return u16(p) | (uint32_t)u16(p+2)<<16; }
static int span(uint32_t at, uint32_t n, uint32_t size) { return at <= size && n <= size-at; }
/* MODHSYN 04c0..0558 binds the same four tables for both bank versions.
 * Version byte 0x0e >= 2 additionally binds head+36; RM3020's v2 bank
 * leaves that optional table absent. Keep present extensions unsupported. */
static int supported_bank_version(uint32_t version, uint32_t extension)
{
    return version == 0x01010000u ||
        (version == 0x00020000u && extension == UINT32_MAX);
}
/* MODHSYN07b8..07f4 returns a null binding for an out-of-range or sparse
 * program. Validate the bank envelope/tables before accepting that absence;
 * malformed data and unsupported versions retain the normal rejection. */
int recvx_sound_program_authored_empty(const uint8_t *data, size_t size, unsigned program)
{
    if (!data || size < 16 || program > 127) return 0;
    const uint32_t hd = u32(data), hn = u32(data + 4);
    const uint32_t bd = u32(data + 8), bn = u32(data + 12);
    if (hd < 16 || hd > size || hn < 80 || hn > size - hd ||
        (uint64_t)bd < (uint64_t)hd + hn || bd > size || bn > size - bd) return 0;
    const uint8_t *h = data + hd;
    if (memcmp(h, "IECSsreV", 8) || u32(h + 8) != 16 ||
        !supported_bank_version(u32(h + 12), u32(h + 52)) ||
        memcmp(h + 16, "IECSdaeH", 8) ||
        u32(h + 24) != 64 || !u32(h + 32) || u32(h + 32) > bn) return 0;
    const uint32_t logical = u32(h + 28);
    if (logical < 80 || logical > hn) return 0;
    for (uint32_t i = logical; i < hn; ++i) if (h[i]) return 0;
    const char *tags[4] = {"IECSgorP", "IECStesS", "IECSlpmS", "IECSigaV"};
    uint32_t offsets[4]={0}, lengths[4]={0};
    for (unsigned i = 0; i < 4; ++i) {
        // IECSdaeH starts at h+16; the first table field is head.u32(20).
        offsets[i] = u32(h + 36 + i * 4);
        const uint32_t at = offsets[i];
        if (at < 80 || at > logical || logical - at < 16 ||
            memcmp(h + at, tags[i], 8)) return 0;
        lengths[i] = u32(h + at + 8);
        const uint32_t maximum = u32(h + at + 12);
        if (lengths[i] < 16 || lengths[i] > logical - at || maximum >= 128 ||
            maximum + 1u > (lengths[i] - 16) / 4) return 0;
        for (unsigned j = 0; j < i; ++j)
            if ((uint64_t)at < (uint64_t)offsets[j] + lengths[j] &&
                (uint64_t)offsets[j] < (uint64_t)at + lengths[i]) return 0;
        for (unsigned j = 0; j <= maximum; ++j) {
            const uint32_t record = u32(h + at + 16 + j * 4);
            if (record != UINT32_MAX && (record < 16 + (maximum + 1u) * 4 ||
                record >= lengths[i])) return 0;
        }
    }
    const uint8_t *table = h + offsets[0];
    return program > u32(table + 12) || u32(table + 16 + program * 4u) == UINT32_MAX;
}

static int signed_byte(uint8_t value) { return value < 128 ? value : (int)value - 256; }

static uint16_t adsr_field(uint16_t word, unsigned shift, unsigned mask,
                           uint8_t slope, uint8_t center, unsigned key)
{
    /* MODHSYN350c..3590: each field saturates independently; mode and
     * unrelated bits are preserved. Signed /12 truncates toward zero. */
    const int delta = signed_byte(slope) * ((int)key - center) / 12;
    int value = (int)((word >> shift) & mask) + delta;
    if (value < 0) value = 0;
    if (value > (int)mask) value = (int)mask;
    return (uint16_t)((word & ~(mask << shift)) | ((unsigned)value << shift));
}

int recvx_sound_program_adsr(const RecvxSoundProgramView *view, unsigned key,
                             RecvxSoundAdsr *output)
{
    if (!view || !output || key > 127) return RECVX_SOUND_PROGRAM_INVALID;
    const uint8_t *sample = view->sample;
    RecvxSoundAdsr staged = {u16(sample + 18), u16(sample + 20)};
    staged.adsr1 = adsr_field(staged.adsr1, 8, 127, sample[22], sample[23], key);
    staged.adsr1 = adsr_field(staged.adsr1, 4, 15, sample[24], sample[25], key);
    staged.adsr1 = adsr_field(staged.adsr1, 0, 15, sample[30], sample[31], key);
    staged.adsr2 = adsr_field(staged.adsr2, 6, 127, sample[26], sample[27], key);
    staged.adsr2 = adsr_field(staged.adsr2, 0, 31, sample[28], sample[29], key);
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

static int64_t signed_low32(int64_t value)
{
    const uint32_t bits = (uint32_t)value;
    return bits <= INT32_MAX ? (int64_t)bits : (int64_t)bits - 4294967296LL;
}

static int signed_half(uint16_t value) { return value < 32768 ? value : (int)value - 65536; }

static int clamp_signed(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

static int64_t curve_square(int64_t value)
{
    return signed_low32(value * value) / 16384;
}

static int depth_velocity(unsigned velocity, unsigned center, unsigned type, int slope, int *output)
{
    if (type & 0xf0u) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (type > 10) type = 0; /* Original861c low-nibble dispatch fallback. */
    const int difference = (int)velocity - (int)center;
    const int64_t x = ((int)velocity - 1) * 32768 / 126;
    const int64_t y = ((int)center - 1) * 32768 / 126;
    int64_t curve = 0;
    switch (type) {
    case 0: curve = difference * 65536 / 126; break;
    case 1: curve = -difference * 65536 / 126; break;
    case 2: curve = signed_low32(x*x - y*y) / 16384; break;
    case 3: curve = curve_square(y) - curve_square(x); break;
    case 4: curve = curve_square(65536-y) - curve_square(65536-x); break;
    case 5: curve = curve_square(65536-x) - curve_square(65536-y); break;
    case 6: case 7: case 8: case 9:
        if (difference) {
            const int divisor = difference > 0 ? 127 - (int)center : (int)center - 1;
            if (!divisor) return RECVX_SOUND_PROGRAM_INVALID;
            if (type <= 7) curve = (int64_t)difference * 65536 / divisor * (type == 7 ? -1 : 1);
            else {
                const int64_t normalized = (int64_t)difference * 32768 / divisor;
                if (type == 8) curve = curve_square(normalized) * (difference > 0 ? 1 : -1);
                else curve = difference > 0 ? 65536 - curve_square(32768-normalized) :
                                              curve_square(32768+normalized) - 65536;
            }
        }
        break;
    case 10: curve = velocity; break;
    default: return RECVX_SOUND_PROGRAM_REQUIRED;
    }
    *output = (int)(signed_low32(curve * slope) / 65536);
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_modulation_depth(const RecvxSoundProgramView *view, unsigned key,
    unsigned velocity, const RecvxSoundChannel *channel, RecvxSoundModulationDepth *output)
{
    if (!view || !channel || !output || key > 127 || !velocity || velocity > 127 ||
        channel->amplitude_modulation > 128 || channel->pitch_modulation > 128)
        return RECVX_SOUND_PROGRAM_INVALID;
    int pitch_velocity, volume_velocity;
    int result = depth_velocity(velocity, view->sample[6], view->sample[7],
                                signed_byte(view->sample[5]), &pitch_velocity);
    if (result) return result;
    result = depth_velocity(velocity, view->sample[9], view->sample[10],
                            signed_byte(view->sample[8]), &volume_velocity);
    if (result) return result;
    const int pitch_follow = ((int)key - view->split[11]) * signed_byte(view->split[10]) / 12;
    const int volume_follow = ((int)key - view->split[13]) * signed_byte(view->split[12]) / 12;
    RecvxSoundModulationDepth next = {0};
    next.pitch_base_positive = (int16_t)clamp_signed(signed_half(u16(view->program+24)) +
        pitch_follow + pitch_velocity, -32768, 32767);
    next.pitch_base_negative = (int16_t)clamp_signed(signed_half(u16(view->program+26)) +
        pitch_follow + pitch_velocity, -32768, 32767);
    next.volume_base_positive = (int8_t)clamp_signed(signed_byte(view->program[32]) +
        volume_follow + volume_velocity, -128, 127);
    next.volume_base_negative = (int8_t)clamp_signed(signed_byte(view->program[33]) +
        volume_follow + volume_velocity, -128, 127);
    next.pitch_positive = (int16_t)clamp_signed(next.pitch_base_positive +
        signed_half(u16(view->program+28)) * channel->pitch_modulation / 128, -32768, 32767);
    next.pitch_negative = (int16_t)clamp_signed(next.pitch_base_negative +
        signed_half(u16(view->program+30)) * channel->pitch_modulation / 128, -32768, 32767);
    next.volume_positive = (int8_t)clamp_signed(next.volume_base_positive +
        signed_byte(view->program[34]) * channel->amplitude_modulation / 128, -128, 127);
    next.volume_negative = (int8_t)clamp_signed(next.volume_base_negative +
        signed_byte(view->program[35]) * channel->amplitude_modulation / 128, -128, 127);
    *output = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_channel_note_off_state(RecvxSoundChannel *channel, unsigned key)
{
    if (!channel || key > 127) return RECVX_SOUND_PROGRAM_INVALID;
    if (channel->portamento_key <= 128) channel->portamento_key = (uint8_t)key;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_portamento_begin(const RecvxSoundChannel *channel, unsigned key,
    const uint32_t *cadence, RecvxSoundPortamento *work)
{
    if (!channel || !work || key > 127) return RECVX_SOUND_PROGRAM_INVALID;
    if ((channel->portamento_key & 128u) || !channel->portamento_time)
        return RECVX_SOUND_PROGRAM_OK;
    if (!cadence) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundPortamento next = *work;
    next.offset = ((int)channel->portamento_key - (int)key) * 128;
    next.flags |= next.offset < 0 ? 2u : 4u;
    const uint32_t magnitude = (uint32_t)(next.offset < 0 ? -next.offset : next.offset);
    /* MULT/MFLO, DIVU, then signed /256 and low-halfword store. No minimum. */
    const uint32_t quotient = (magnitude * *cadence) / channel->portamento_time;
    next.step = (uint16_t)(signed_low32(quotient) / 256);
    *work = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_portamento_tick(RecvxSoundPortamento *work)
{
    if (!work) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundPortamento next = *work;
    if (next.flags & 2u) {
        next.offset = (int32_t)signed_low32((int64_t)next.offset + next.step);
        if (next.offset >= 0) { next.offset = 0; next.flags &= 0xfffdu; }
    } else if (next.flags & 4u) {
        next.offset = (int32_t)signed_low32((int64_t)next.offset - next.step);
        if (next.offset <= 0) { next.offset = 0; next.flags &= 0xfffbu; }
    }
    *work = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_pitch_bend(const RecvxSoundProgramView *view, const RecvxSoundChannel *channel,
                           RecvxSoundPitchBend *output)
{
    if (!view || !channel || !output) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundPitchBend staged = {0};
    staged.captured_override = channel->pitch_override;
    staged.effective_bend = (int16_t)((channel->pitch_override & 0x8000u) ? channel->pitch_bend :
        (int)channel->pitch_override - 8192);
    const unsigned range = u16(view->split + (staged.effective_bend < 0 ? 6 : 8));
    staged.offset = (int32_t)((int64_t)range * staged.effective_bend / 8192);
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_program_pitch(const RecvxSoundProgramView *view, unsigned key,
    int32_t bend_offset, int32_t modulation_offset, RecvxSoundPitch *output)
{
    if (!view || !output || key > 127 || !view->rate) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundPitch staged = {0};
    staged.rate_scale = (uint32_t)(((uint64_t)view->rate * 65536u * 0x057619f1u) >> 42);
    int note = (int)key + signed_byte(view->program[8]) + signed_byte(view->split[18]);
    int fine = (int)signed_low32((int64_t)bend_offset + modulation_offset);
    fine = (int)signed_low32((int64_t)fine + signed_byte(view->program[9]) +
                           signed_byte(view->split[19]) + signed_byte(view->sample[12]));
    /* 3ff4..402c normalizes negative fine before the signed16 LIBSD call. */
    if (fine < 0) {
        const int quotient = (int)(fine / 128);
        note += quotient;
        fine -= quotient * 128;
        if (fine) { fine += 128; --note; }
    }
    staged.note = (uint16_t)note;
    staged.base_note = view->sample[11];
    staged.fine = (int16_t)signed_half((uint16_t)fine);
    /* LIBSD33a0..34b0 with center fine0. Keep signed16 note difference and
     * MIPS variable shift masking. Bounds guard unusual negative-fine table
     * indices instead of reading adjacent original memory. */
    const int whole = staged.fine / 128;
    int remainder = staged.fine - whole * 128;
    const int distance = signed_half((uint16_t)(staged.note + whole - staged.base_note));
    const int octave = distance / 12;
    const int semitone = distance - octave * 12;
    int index = semitone, shift = octave - 2;
    if (semitone < 0 || (!semitone && remainder < 0)) { index += 12; --shift; }
    if (remainder < 0) { index = index - 1 + whole; remainder += (whole + 1) * 128; }
    if (index < 0 || index >= 12 || remainder < 0 || remainder >= 128)
        return RECVX_SOUND_PROGRAM_REQUIRED;
    uint32_t value = (uint32_t)recvx_pitch_semitone[index] * recvx_pitch_fine[remainder] >> 16;
    if (shift < 0) {
        const unsigned right = (unsigned)-shift;
        value = (value + (1u << ((right - 1) & 31u))) >> (right & 31u);
    }
    staged.note_pitch = (uint16_t)value;
    value = ((uint32_t)staged.note_pitch * staged.rate_scale) >> 16;
    staged.register_pitch = (uint16_t)(value > 0x3fff ? 0x3fff : value);
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_channel_pitch_bend(RecvxSoundChannel *channel, unsigned low,
    unsigned high, RecvxSoundBendVoice *voices, size_t count)
{
    if (!channel || low > 127 || high > 127 || count > 48 || (count && !voices))
        return RECVX_SOUND_PROGRAM_INVALID;
    const int16_t bend = (int16_t)((int)(low + high * 128u) - 8192);
    if (channel->pitch_bend == bend) return RECVX_SOUND_PROGRAM_OK;
    int32_t offsets[48];
    for (size_t i = 0; i < count; ++i) {
        const unsigned range = bend < 0 ? voices[i].range_negative : voices[i].range_positive;
        offsets[i] = (int32_t)((int64_t)range * bend / 8192);
    }
    for (size_t i = 0; i < count; ++i) voices[i].offset = offsets[i];
    channel->pitch_bend = bend;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_pitch_prepare(const RecvxSoundProgramView *view, unsigned key,
    const RecvxSoundPitchInput *input, int32_t cache, RecvxSoundPitchUpdate *output)
{
    if (!view || !input || !output || key > 127) return RECVX_SOUND_PROGRAM_INVALID;
    const int depth = input->lfo < 0 ? input->depth_negative : input->depth_positive;
    const int32_t lfo = (int32_t)((int64_t)input->lfo * depth / 16384);
    const int32_t total = (int32_t)signed_low32((int64_t)lfo + input->bend + input->additive +
                                              (input->extra_mode == 1 ? input->extra : 0));
    RecvxSoundPitchUpdate next = {0};
    next.next_cache = cache;
    if (total != cache) {
        if (input->instrument_mode == 1) return RECVX_SOUND_PROGRAM_REQUIRED;
        const int result = recvx_sound_program_pitch(view, key, 0, total, &next.pitch);
        if (result) return result;
        next.next_cache = total;
        if (input->forced) {
            next.pitch.register_pitch = input->forced;
            next.next_cache = input->forced;
        }
        next.write_required = 1;
    }
    *output = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_pitch_update(const RecvxSoundProgramView *view, unsigned key,
    const RecvxSoundPitchInput *input, int32_t *cache,
    RecvxSoundPitchWrite write, void *context)
{
    if (!cache) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundPitchUpdate next;
    const int result = recvx_sound_pitch_prepare(view, key, input, *cache, &next);
    if (result || !next.write_required) return result;
    if (!write) return RECVX_SOUND_PROGRAM_REQUIRED;
    const int accepted = write(context, &next.pitch);
    if (accepted) return accepted;
    *cache = next.next_cache;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_volume(const RecvxSoundVoiceVolumeInput *input,
                             const RecvxSoundPan *pan, RecvxSoundVoiceVolume *output)
{
    if (!input || !pan || !output || pan->left > 128 || pan->right > 128 || pan->positive > 1)
        return RECVX_SOUND_PROGRAM_INVALID;
    /* 4104..4190: MULT/MFLO wraps before each signed division. C division
     * truncates toward zero like the source sign-dependent rounding bias. */
    int64_t level = signed_low32(((int64_t)input->gain + input->additive) * input->group) / 256;
    const int depth = input->lfo < 0 ? input->depth_negative : input->depth_positive;
    const int factor = 16384 + input->lfo * depth / 128;
    level = signed_low32(level * factor) / 16384;
    if (level < 0) level = 0;
    /* 4194..4254: logical shifts, clamp before polarity. Negative fixed
     * volume uses 15-bit two's complement, not int16_t negation alone. */
    uint32_t left = (uint32_t)((uint64_t)level * pan->left) >> 7;
    uint32_t right = (uint32_t)((uint64_t)level * pan->right) >> 7;
    RecvxSoundVoiceVolume staged = {0};
    staged.left = (uint16_t)(left < 16384 ? left : 16383);
    staged.right = (uint16_t)(right < 16384 ? right : 16383);
    staged.register_left = pan->positive ? staged.left : (uint16_t)((0u - staged.left) & 0x7fff);
    staged.register_right = pan->positive ? staged.right : (uint16_t)((0u - staged.right) & 0x7fff);
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

static RecvxSoundPan apply_channel_pan(RecvxSoundPan staged, unsigned surround,
                                       int channel_pan, unsigned stereo)
{
    staged.left = staged.right = 128;
    if (!stereo) return staged; /* 454c skips even the polarity update in mono. */
    int base = staged.base, pan;
    if (surround) {
        staged.positive = 1;
        if (base < 0) { base = -base; staged.positive = 0; }
        pan = base + channel_pan;
        if (pan < 0) { pan = -pan; staged.positive ^= 1; }
        else if (pan >= 128) { pan = 256 - pan; staged.positive ^= 1; }
        pan -= 64;
    } else pan = base + channel_pan - 64;
    if (pan > 0)
        staged.left = (uint8_t)(pan >= 63 ? 0 : (63 - pan) * 128 / 63);
    else if (pan < 0)
        staged.right = (uint8_t)(pan <= -63 ? 0 : (pan + 63) * 128 / 63);
    return staged;
}

int recvx_sound_voice_pan(const RecvxSoundPan *source, unsigned surround,
                          int pan, unsigned stereo, RecvxSoundPan *output)
{
    if (!source || !output || surround > 1 || stereo > 1 || pan < -63 || pan > 63 ||
        source->base < (surround ? -128 : 0) || source->base > 127 ||
        source->positive > 1 || source->left > 128 || source->right > 128)
        return RECVX_SOUND_PROGRAM_INVALID;
    *output = apply_channel_pan(*source, surround, pan, stereo);
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_program_pan(const RecvxSoundProgramView *view, unsigned note,
                            int channel_pan, RecvxSoundPan *output)
{
    if (!view || !output || note > 127 || channel_pan < -63 || channel_pan > 63)
        return RECVX_SOUND_PROGRAM_INVALID;
    /* 3924..397c: signed key-follow terms /12, truncated toward zero. */
    const int follow = (((int)note - view->split[15]) * signed_byte(view->split[14]) +
                        ((int)note - view->program[11]) * signed_byte(view->program[10])) / 12;
    int program = signed_byte(view->program[7]);
    int split = signed_byte(view->split[17]);
    int sample = signed_byte(view->sample[13]);
    const int surround = view->program[12] & 1;
    RecvxSoundPan staged = {0};
    staged.left = staged.right = 128;
    if (!surround) {
        if (program < 0) program = -program;
        if (split < 0) split = -split;
        if (sample < 0) sample = -sample;
    }
    int base = program - 128 + split + sample + follow;
    if (surround) {
        /* Source wraps by 255, not 256. Keep both signed endpoints. */
        while (base >= 128) base -= 255;
        while (base < -128) base += 255;
    } else {
        if (base < 0) base = 0;
        if (base > 127) base = 127;
    }
    staged.base = (int16_t)base;
    staged.positive = 1;
    *output = apply_channel_pan(staged, surround, channel_pan, 1);
    return RECVX_SOUND_PROGRAM_OK;
}

void recvx_sound_channel_init(RecvxSoundChannel *channel)
{
    /* MODHSYN 06fc..0744: full volume/expression, centered pan. Program
     * identity is deliberately unresolved until a stream program change. */
    if (channel) *channel = (RecvxSoundChannel){255, 128, 128, 0, 255, 255, 0, 65535, 0, 255, 0, 0, 0, 255, 255, 255};
}

int recvx_sound_channel_control(RecvxSoundChannel *channel, unsigned status,
                                unsigned data1, unsigned data2)
{
    if (!channel || status < 0x80 || status > 0xef || data1 > 127 || data2 > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundChannel staged = *channel;
    if ((status & 0xf0) == 0xc0) staged.program = (uint8_t)data1;
    else if ((status & 0xf0) == 0xb0) {
        /* MODHSYN 0978/09d4 signed multiply-by-reciprocal implements
         * integer (value*128)/127; CC127 becomes internal128. */
        if (data1 == 7) staged.volume = (uint8_t)(data2*128/127);
        else if (data1 == 11) staged.expression = (uint8_t)(data2*128/127);
        else if (data1 == 10) staged.pan = (int8_t)(data2 == 0 ? -63 : (int)data2-64);
        else if (data1 == 5) staged.portamento_time = (uint16_t)(data2 * 20u);
        else if (data1 == 65) {
            if (!data2) staged.portamento_key = 255;
            else if (staged.portamento_key == 255)
                staged.portamento_key = staged.portamento_control = 128;
        }
        else if (data1 == 84) staged.portamento_control = (uint8_t)data2;
        /* MODHSYN10b0 dispatch: CC99/98 stage Channel35/36. CC6
         * consumes them; parameters2/3 invoke bank controls not yet bound.
         * CC38 dispatches directly to1258 (no synth-side write). The source
         * MIDI worker separately executes its loop effect. */
        else if(data1==99){staged.nrpn=(uint8_t)data2;staged.nrpn_lsb=staged.nrpn_data=255;}
        else if(data1==98)staged.nrpn_lsb=(uint8_t)data2;
        else if(data1==6) {
            if(staged.nrpn_lsb!=255 && (staged.nrpn==2 || staged.nrpn==3))return RECVX_SOUND_PROGRAM_REQUIRED;
            staged.nrpn=staged.nrpn_lsb=staged.nrpn_data=255;
        }
        else if(data1==38) { /* Proven empty MODHSYN case. */ }
        else return RECVX_SOUND_PROGRAM_REQUIRED;
    } else return RECVX_SOUND_PROGRAM_REQUIRED;
    *channel = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_controls_begin(const RecvxSoundChannel *channel,
                                     const RecvxSoundProgramNote *note,
                                     RecvxSoundVoiceControls *output)
{
    if (!channel || !note || !output || channel->volume > 128 || channel->expression > 128 ||
        channel->pan < -63 || channel->pan > 63 || note->selected > 1)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceControls staged = {0};
    /* MODHSYN 637c..6390 copies both channel overrides for ordinary notes.
     * 3980..39fc resolves them using different sentinel rules. */
    staged.expression_override = channel->expression_override;
    staged.pan_override = channel->pan_override;
    staged.expression = staged.expression_override == 255 ? channel->expression :
                                                            staged.expression_override;
    int pan = staged.pan_override & 128 ? channel->pan : (int)staged.pan_override - 64;
    staged.pan = (int8_t)(pan < -63 ? -63 : pan);
    /* 426c..42a0: preserve the halfword store even for raw override >128.
     * The largest product (128*254*65535) fits uint32_t. */
    staged.gain = note->selected ? (uint16_t)((uint32_t)channel->volume * staged.expression *
                                              note->base_gain / 16384) : 0;
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_channel_control_voices(RecvxSoundChannel *channel, unsigned status,
    unsigned data1, unsigned data2, RecvxSoundControlledVoice *voices, size_t count,
    unsigned stereo)
{
    if (!channel || count > 48 || (count && !voices) || stereo > 1 ||
        channel->volume > 128 || channel->expression > 128 ||
        channel->pan < -63 || channel->pan > 63) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundChannel next = *channel;
    const int result = recvx_sound_channel_control(&next, status, data1, data2);
    if (result) return result;
    RecvxSoundControlledVoice staged[48];
    for (size_t i = 0; i < count; ++i) {
        staged[i] = voices[i];
        const RecvxSoundControlledVoice *v = staged + i;
        if (v->surround > 1 || v->pan.base < (v->surround ? -128 : 0) ||
            v->pan.base > 127 || v->pan.left > 128 || v->pan.right > 128 ||
            v->pan.positive > 1 || v->controls.pan < -63 || v->controls.pan > 63)
            return RECVX_SOUND_PROGRAM_INVALID;
    }
    const int volume = next.volume != channel->volume;
    const int expression = next.expression != channel->expression;
    const int pan = next.pan != channel->pan;
    for (size_t i = 0; i < count; ++i) {
        RecvxSoundControlledVoice *v = staged + i;
        /* 0918..0930: CC11 replaces Voice54 regardless of Voice55. */
        if (expression) v->controls.expression = next.expression;
        if (volume || expression)
            v->controls.gain = (uint16_t)((uint32_t)next.volume *
                v->controls.expression * v->base_gain / 16384);
        if (pan) {
            v->controls.pan = next.pan;
            v->pan = apply_channel_pan(v->pan, v->surround, next.pan, stereo);
        }
    }
    if (volume || expression || pan)
        for (size_t i = 0; i < count; ++i) voices[i] = staged[i];
    *channel = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_channel_gain(const RecvxSoundChannel *channel,
                             const RecvxSoundProgramNote *note, uint16_t *gain)
{
    if (!gain) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceControls staged;
    const int result = recvx_sound_voice_controls_begin(channel, note, &staged);
    if (result == RECVX_SOUND_PROGRAM_OK) *gain = staged.gain;
    return result;
}

int recvx_sound_note_start(RecvxSoundChannel *channel, const RecvxSoundProgramView *view,
                           unsigned key, unsigned velocity,
                           RecvxSoundNoteAccept accept, void *context)
{
    if (!channel || !view || channel->volume > 128 || channel->expression > 128 ||
        channel->pan < -63 || channel->pan > 63 || key > 127 || !velocity || velocity > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (channel->program == 255) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (view->program_index != channel->program) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundNoteStart staged = {0};
    staged.key = (uint8_t)key;
    int result = recvx_sound_program_note(view, key, velocity, &staged.selection);
    if (result) return result;
    if (!staged.selection.selected) return RECVX_SOUND_PROGRAM_OK;
    result = recvx_sound_voice_controls_begin(channel, &staged.selection, &staged.controls);
    if (result) return result;
    result = recvx_sound_program_pan(view, key, staged.controls.pan, &staged.pan);
    if (result) return result;
    result = recvx_sound_program_adsr(view, key, &staged.adsr);
    if (result) return result;
    result = recvx_sound_pitch_bend(view, channel, &staged.pitch_bend);
    if (result) return result;
    result = recvx_sound_modulation_depth(view, key, velocity, channel, &staged.modulation);
    if (result) return result;
    if (!accept) return RECVX_SOUND_PROGRAM_REQUIRED;
    result = accept(context, view, &staged);
    if (result != RECVX_SOUND_PROGRAM_OK)
        return result == RECVX_SOUND_PROGRAM_INVALID ? result : RECVX_SOUND_PROGRAM_REQUIRED;
    /* 63dc/63e8 marks successful allocation; 64b0..64c4 resets one-shot
     * channel overrides only when at least one voice was allocated. Do not
     * reset at preview or before an accepting backend. This view is single-sample. */
    channel->expression_override = 255;
    channel->pan_override = 255;
    channel->pitch_override = 65535;
    return RECVX_SOUND_PROGRAM_OK;
}

static int chunk(Bytes header, uint32_t at, const char *tag, Bytes *out)
{
    if (!span(at, 16, header.size) || memcmp(header.data+at, tag, 8)) return 0;
    const uint32_t n = u32(header.data+at+8);
    if (n < 16 || !span(at, n, header.size)) return 0;
    *out = (Bytes){header.data+at, n};
    return 1;
}

static int record(Bytes table, unsigned index, Bytes *out)
{
    const uint32_t maximum = u32(table.data+12);
    if (maximum >= (table.size-16)/4 || index > maximum) return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t floor = 16+(maximum+1)*4;
    const uint32_t at = u32(table.data+16+index*4);
    uint32_t end = table.size;
    /* Tables can contain holes and shared records. The next greater valid
     * offset bounds this record, independent of logical index order. */
    for (uint32_t i = 0; i <= maximum; ++i) {
        const uint32_t candidate = u32(table.data+16+i*4);
        if (candidate == UINT32_MAX) continue;
        if (candidate < floor || candidate >= table.size) return RECVX_SOUND_PROGRAM_INVALID;
        if (candidate > at && candidate < end) end = candidate;
    }
    if (at == UINT32_MAX) return RECVX_SOUND_PROGRAM_REQUIRED;
    *out = (Bytes){table.data+at, end-at};
    return RECVX_SOUND_PROGRAM_OK;
}

/* MODHSYN 4680..47d4: velocity fade, then key fade, retaining integer
 * truncation at each division. Selection guarantees the outer bounds. */
static uint32_t fade(uint32_t factor, unsigned value, const uint8_t *range)
{
    const unsigned center = range[3];
    const unsigned edge = range[value < center ? 2 : 4];
    if (!(edge & 128u) || (edge & 127u) == center) return factor;
    if (value < center) {
        const int low = (int)(edge & 127u)-1;
        return (factor * (uint32_t)((int)value-low)) / (uint32_t)((int)center-low);
    }
    const unsigned high = (edge & 127u)+1;
    return (factor * (high-value)) / (high-center);
}

int recvx_sound_program_note(const RecvxSoundProgramView *view, unsigned note,
                            unsigned velocity, RecvxSoundProgramNote *output)
{
    if (!view || !output || note > 127 || velocity > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundProgramNote staged = {0};
    /* MODHSYN 72d0..73f8 strips the fade flag only from split/sample bounds.
     * The sample-set velocity limits use their complete byte values. */
    if (note < (view->split[2] & 127u) || note > (view->split[4] & 127u) ||
        velocity < view->sample_set[1] || velocity > view->sample_set[2] ||
        velocity < (view->sample[2] & 127u) || velocity > (view->sample[4] & 127u)) {
        *output = staged;
        return RECVX_SOUND_PROGRAM_OK;
    }
    if (view->velocity_curve || view->program[6] > 128 || view->split[16] > 128 ||
        view->sample[16] > 128) return RECVX_SOUND_PROGRAM_REQUIRED;
    staged.selected = 1;
    staged.velocity = (uint8_t)velocity;
    staged.crossfade = fade(fade(65536, velocity, view->sample), note, view->split);
    const uint32_t gain = (uint32_t)view->program[6] * view->split[16] *
                          view->sample[16] * velocity / 16384;
    /* MIPS multiplies into LO, shifts unsigned, then stores a halfword. */
    staged.base_gain = (uint16_t)((gain * staged.crossfade) >> 16);
    *output = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

static int sound_program_view_internal(const unsigned char *data, size_t size,
                                        unsigned index, int requested_note,
                                        RecvxSoundProgramView *view)
{
    if (!data || !view || size < 16 || size > UINT32_MAX) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundProgramView staged = {0};
    const uint32_t hd = u32(data), hn = u32(data+4), bd = u32(data+8), bn = u32(data+12);
    if (hd < 16 || hn < 80 || !span(hd, hn, (uint32_t)size) ||
        bd < hd+hn || !span(bd, bn, (uint32_t)size)) return RECVX_SOUND_PROGRAM_INVALID;
    Bytes header = {data+hd, hn}, version, head, tables[4], program, set, sample, wave;
    if (!chunk(header, 0, "IECSsreV", &version) || version.size != 16 ||
        !chunk(header, 16, "IECSdaeH", &head) || head.size != 64)
        return RECVX_SOUND_PROGRAM_INVALID;
    /* SHOT banks can store an aligned header span larger than IECSdaeH's
     * logical extent (US ARMS_003: 2112 stored, 2080 logical, 32 zero bytes).
     * Table offsets are bounded by the logical extent, not its padding. */
    const uint32_t logical_header = u32(head.data+12);
    if (logical_header < 80 || logical_header > hn) return RECVX_SOUND_PROGRAM_INVALID;
    for (uint32_t i = logical_header; i < hn; ++i)
        if (header.data[i]) return RECVX_SOUND_PROGRAM_REQUIRED;
    header.size = logical_header;
    if (!supported_bank_version(u32(version.data+12), u32(head.data+36)))
        return RECVX_SOUND_PROGRAM_REQUIRED;
    staged.body_size = u32(head.data+16);
    if (!staged.body_size || staged.body_size > bn) return RECVX_SOUND_PROGRAM_INVALID;
    const char *tags[4] = {"IECSgorP", "IECStesS", "IECSlpmS", "IECSigaV"};
    uint32_t offsets[4];
    for (unsigned i = 0; i < 4; ++i) {
        offsets[i] = u32(head.data+20+i*4);
        if (offsets[i] < 80 || !chunk(header, offsets[i], tags[i], &tables[i]))
            return RECVX_SOUND_PROGRAM_INVALID;
        for (unsigned j = 0; j < i; ++j)
            if ((uint64_t)offsets[i] < (uint64_t)offsets[j]+tables[j].size &&
                (uint64_t)offsets[j] < (uint64_t)offsets[i]+tables[i].size)
                return RECVX_SOUND_PROGRAM_INVALID;
    }
    int result = record(tables[0], index, &program);
    if (result) return result;
    if (program.size < 36) return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t split = u32(program.data);
    const unsigned splits = program.data[4], stride = program.data[5];
    if (!splits || stride < 20 || split < 36 || !span(split, splits*stride, program.size))
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!stride || stride < 20 || splits > (program.size - split) / stride)
        return RECVX_SOUND_PROGRAM_INVALID;
    unsigned selected = 0;
    if (splits != 1) {
        if (requested_note < 0) return RECVX_SOUND_PROGRAM_REQUIRED;
        int found = 0;
        for (unsigned i = 0; i < splits; ++i) {
            const unsigned char *candidate = program.data + split + i * stride;
            const unsigned low = candidate[2] & 127u;
            const unsigned high = candidate[4] & 127u;
            if ((unsigned)requested_note >= low && (unsigned)requested_note <= high) {
                selected = i;
                found = 1;
                break;
            }
        }
        if (!found) return RECVX_SOUND_PROGRAM_OK;
    } else if (stride != 20) {
        return RECVX_SOUND_PROGRAM_REQUIRED;
    }
    staged.program_index = index;
    staged.set_index = u16(program.data + split + selected * stride);
    result = record(tables[1], staged.set_index, &set);
    if (result) return result;
    if (set.size < 4 || !set.data[3] || !span(4, (unsigned)set.data[3]*2, set.size))
        return RECVX_SOUND_PROGRAM_INVALID;
    if (set.data[3] != 1) return RECVX_SOUND_PROGRAM_REQUIRED;
    staged.sample_index = u16(set.data+4);
    result = record(tables[2], staged.sample_index, &sample);
    if (result) return result;
    if (sample.size < 42) return RECVX_SOUND_PROGRAM_INVALID;
    staged.wave_index = u16(sample.data);
    result = record(tables[3], staged.wave_index, &wave);
    if (result) return result;
    if (wave.size < 8) return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t start = u32(wave.data);
    uint32_t stop = staged.body_size;
    if (staged.wave_index < u32(tables[3].data+12)) {
        Bytes next;
        result = record(tables[3], staged.wave_index+1, &next);
        if (result) return result;
        if (next.size < 8) return RECVX_SOUND_PROGRAM_INVALID;
        stop = u32(next.data);
    }
    if (start >= stop || stop > staged.body_size || (start & 15u) || ((stop-start) & 15u))
        return RECVX_SOUND_PROGRAM_INVALID;
    staged.wave_offset = bd+start; staged.wave_size = stop-start;
    staged.rate = u16(wave.data+4); staged.loop = wave.data[6];
    if (!staged.rate) return RECVX_SOUND_PROGRAM_INVALID;
    staged.adsr1 = u16(sample.data+18); staged.adsr2 = u16(sample.data+20);
    staged.base_note = sample.data[11]; staged.spu_attributes = sample.data[41];
    staged.velocity_curve = set.data[0];
    memcpy(staged.program, program.data, 36);
    memcpy(staged.split, program.data+split+selected*stride, 20);
    memcpy(staged.sample_set, set.data, 4); memcpy(staged.sample, sample.data, 42);
    *view = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_program_view(const unsigned char *data, size_t size,
                              unsigned index, RecvxSoundProgramView *view)
{
    return sound_program_view_internal(data, size, index, -1, view);
}

int recvx_sound_program_view_for_note(const unsigned char *data, size_t size,
                                      unsigned index, unsigned note,
                                      RecvxSoundProgramView *view)
{
    if (note > 127) return RECVX_SOUND_PROGRAM_INVALID;
    return sound_program_view_internal(data, size, index, (int)note, view);
}
