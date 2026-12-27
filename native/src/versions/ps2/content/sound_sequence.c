#include "versions/ps2/content/sound_sequence.h"
#include <string.h>

static uint32_t u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static int fits(size_t offset, size_t count, size_t size)
{
    return offset <= size && count <= size - offset;
}

int recvx_sound_sequence_view(const unsigned char *data, size_t size,
                               unsigned bank, unsigned list, RecvxSoundSequenceView *view)
{
    RecvxSoundSequenceView staged = {0};
    uint32_t offsets[64], lengths[64];
    unsigned count = 0;
    size_t header_end = 0;
    if (!data || !view || size > UINT32_MAX || bank > 15) return RECVX_SOUND_SEQUENCE_INVALID;
    for (; count < 64; ++count) {
        const size_t at = (size_t)count * 16;
        if (!fits(at, 16, size)) return RECVX_SOUND_SEQUENCE_INVALID;
        const uint32_t offset = u32(data + at), bytes = u32(data + at + 4);
        const uint32_t type = u32(data + at + 8), bank_no = u32(data + at + 12);
        if (!offset) { header_end = at + 16; break; }
        if (!bytes || !fits(offset, bytes, size)) return RECVX_SOUND_SEQUENCE_INVALID;
        offsets[count] = offset; lengths[count] = bytes;
        if (type == 5) {
            if (staged.environment_size || bytes < 16) return RECVX_SOUND_SEQUENCE_INVALID;
            staged.environment_offset = offset;
            staged.environment_size = bytes;
        }
        if (bank_no == bank && (type == 0 || type == 1)) {
            uint32_t *dest = type == 0 ? &staged.sequence_offset : &staged.program_offset;
            uint32_t *length = type == 0 ? &staged.sequence_size : &staged.program_size;
            if (*length) return RECVX_SOUND_SEQUENCE_INVALID;
            *dest = offset; *length = bytes;
        }
    }
    if (!header_end) return RECVX_SOUND_SEQUENCE_INVALID;
    for (unsigned i = 0; i < count; ++i) {
        if (offsets[i] < header_end) return RECVX_SOUND_SEQUENCE_INVALID;
        for (unsigned j = 0; j < i; ++j)
            if ((uint64_t)offsets[i] < (uint64_t)offsets[j] + lengths[j] &&
                (uint64_t)offsets[j] < (uint64_t)offsets[i] + lengths[i])
                return RECVX_SOUND_SEQUENCE_INVALID;
    }
    if (!staged.sequence_size || !staged.program_size) return RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundSequenceView payload = {0};
    const int result = recvx_sound_sequence_payload_view(data + staged.sequence_offset,
        staged.sequence_size, list, &payload);
    if (result) return result;
    payload.program_offset = staged.program_offset; payload.program_size = staged.program_size;
    payload.environment_offset = staged.environment_offset; payload.environment_size = staged.environment_size;
    payload.sequence_offset = staged.sequence_offset;
    payload.midi_offset += staged.sequence_offset; payload.record_offset += staged.sequence_offset;
    *view = payload;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_spq_headers(const unsigned char *data, size_t size, unsigned *headers)
{
    uint32_t offsets[64], lengths[64];
    size_t header_end = 0;
    unsigned count = 0;
    if (!data || !headers || size > UINT32_MAX) return RECVX_SOUND_SEQUENCE_INVALID;
    for (; count < 64; ++count) {
        const size_t at = (size_t)count * 16;
        if (!fits(at, 16, size)) return RECVX_SOUND_SEQUENCE_INVALID;
        const uint32_t start = u32(data + at), bytes = u32(data + at + 4);
        if (!start) { header_end = at + 16; break; }
        if (!bytes || !fits(start, bytes, size)) return RECVX_SOUND_SEQUENCE_INVALID;
        offsets[count] = start; lengths[count] = bytes;
    }
    if (!header_end) return RECVX_SOUND_SEQUENCE_INVALID;
    for (unsigned i = 0; i < count; ++i) {
        if (offsets[i] < header_end) return RECVX_SOUND_SEQUENCE_INVALID;
        for (unsigned j = 0; j < i; ++j)
            if ((uint64_t)offsets[i] < (uint64_t)offsets[j] + lengths[j] &&
                (uint64_t)offsets[j] < (uint64_t)offsets[i] + lengths[i])
                return RECVX_SOUND_SEQUENCE_INVALID;
    }
    *headers = count;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_spq_section(const unsigned char *data, size_t size,
    unsigned type, unsigned bank, uint32_t *offset, uint32_t *length)
{
    unsigned count = 0;
    uint32_t selected_offset = 0, selected_size = 0;
    if (!offset || !length || bank > 15 || type > 5) return RECVX_SOUND_SEQUENCE_INVALID;
    const int result = recvx_sound_spq_headers(data, size, &count);
    if (result) return result;
    for (unsigned i = 0; i < count; ++i) {
        const size_t at = (size_t)i * 16;
        if (u32(data + at + 8) == type && u32(data + at + 12) == bank) {
            if (selected_size) return RECVX_SOUND_SEQUENCE_INVALID;
            selected_offset = u32(data + at); selected_size = u32(data + at + 4);
        }
    }
    if (!selected_size) return RECVX_SOUND_SEQUENCE_REQUIRED;
    *offset = selected_offset; *length = selected_size;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_sequence_payload_view(const unsigned char *data, size_t size,
    unsigned list, RecvxSoundSequenceView *view)
{
    RecvxSoundSequenceView staged = {0};
    if (!data || !view || size > UINT32_MAX) return RECVX_SOUND_SEQUENCE_INVALID;
    const unsigned char *sq = data;
    const uint32_t sq_size = (uint32_t)size;
    staged.sequence_size = sq_size;
    if (sq_size < 48 || memcmp(sq, "IECSsreV", 8) || u32(sq+8) != 16 ||
        memcmp(sq+16, "IECSuqeS", 8) || u32(sq+24) != 32)
        return RECVX_SOUND_SEQUENCE_INVALID;
    /* Hash-pinned MODMIDI envelope and record consumers use the same
       offsets for both observed tags; unknown versions remain REQUIRED. */
    if (u32(sq+12) != 0x00020000u && u32(sq+12) != 0x00010000u)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    const uint32_t declared_size = u32(sq+28), midi = u32(sq+36);
    if (declared_size > sq_size || declared_size < 48 || midi < 48 ||
        !fits(midi, 16, declared_size)) return RECVX_SOUND_SEQUENCE_INVALID;
    const unsigned char *md = sq + midi;
    const uint32_t md_size = u32(md+8), maximum = u32(md+12);
    if (maximum == UINT32_MAX) return RECVX_SOUND_SEQUENCE_INVALID;
    const uint32_t sequences = maximum + 1; /* IECS stores the maximum index. */
    if (memcmp(md, "IECSidiM", 8) || md_size < 16 || !fits(midi, md_size, declared_size) ||
        sequences > (md_size - 16) / 4) return RECVX_SOUND_SEQUENCE_INVALID;
    if (list >= sequences) return RECVX_SOUND_SEQUENCE_INVALID;
    const uint32_t table_end = 16 + sequences * 4;
    uint32_t record = 0, end = md_size, previous = 0;
    for (uint32_t i = 0; i < sequences; ++i) {
        const uint32_t at = u32(md + 16 + i * 4);
        /* MODMIDI Select (0x2368..0x2378) reads only the selected slot;
         * UINT32_MAX is an authored absent list, not a record address.
         * Retain strict bounds/order for every populated entry. */
        if (at == UINT32_MAX) continue;
        if (at < table_end || !fits(at, 6, md_size)) return RECVX_SOUND_SEQUENCE_INVALID;
        if (previous && at <= previous) return RECVX_SOUND_SEQUENCE_INVALID;
        previous = at;
        if (i == list) record = at;
        if (i > list && end == md_size) end = at;
    }
    /* A requested hole remains unsupported, never substitute another list. */
    if (!record) return RECVX_SOUND_SEQUENCE_REQUIRED;
    const uint32_t events = u32(md + record);
    const uint16_t resolution = (uint16_t)(md[record+4] | (unsigned)md[record+5]<<8);
    if (events < 6 || events >= end - record || !resolution)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (events > UINT16_MAX) return RECVX_SOUND_SEQUENCE_REQUIRED;
    staged.midi_offset = midi; staged.midi_size = md_size;
    staged.sequence_count = sequences;
    staged.record_offset = staged.midi_offset + record; staged.record_size = end - record;
    staged.event_offset = (uint16_t)events; staged.ticks_per_quarter = resolution;
    *view = staged;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_sequence_begin(const unsigned char *data, size_t size,
                                const RecvxSoundSequenceView *view,
                                RecvxSoundSequenceCursor *cursor)
{
    RecvxSoundSequenceCursor staged = {0};
    if (!data || !view || !cursor || size > UINT32_MAX ||
        !fits(view->record_offset, view->record_size, size) || view->record_size < 7)
        return RECVX_SOUND_SEQUENCE_INVALID;
    const unsigned char *record = data + view->record_offset;
    const uint32_t start = u32(record);
    const unsigned resolution = (unsigned)record[4] | (unsigned)record[5] << 8;
    if (start < 6 || start >= view->record_size || !resolution)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (start != 6) return RECVX_SOUND_SEQUENCE_REQUIRED;
    staged.offset = view->record_offset + start;
    staged.end = view->record_offset + view->record_size;
    staged.resolution = (uint16_t)resolution;
    staged.nrpn=staged.loop_number=255;
    for(unsigned i=0;i<8;++i)staged.loops[i].id=staged.loops[i].remaining=255;
    *cursor = staged;
    return RECVX_SOUND_SEQUENCE_OK;
}

/* MODMIDI 0x984..0x9b4: big-endian base-128 variable length quantity.
 * Bound uint32 accumulation rather than wrapping source arithmetic. */
static int variable(const unsigned char *data, uint32_t end, uint32_t *at, uint32_t *value)
{
    uint32_t result = 0;
    for (unsigned bytes = 0; bytes < 5; ++bytes) {
        if (*at >= end || result > (UINT32_MAX >> 7)) return 0;
        const unsigned byte = data[(*at)++];
        result = (result << 7) | (byte & 127u);
        if (!(byte & 128u)) { *value = result; return 1; }
    }
    return 0;
}

int recvx_sound_sequence_peek_tick(const unsigned char *data, size_t size,
                                    const RecvxSoundSequenceCursor *cursor,
                                    uint32_t *tick)
{
    if (!data || !cursor || !tick || cursor->end > size ||
        cursor->offset > cursor->end || !cursor->resolution)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (cursor->ended) return RECVX_SOUND_SEQUENCE_END;
    uint32_t at = cursor->offset, delta = 0;
    if ((!cursor->skip_delta && !variable(data, cursor->end, &at, &delta)) ||
        delta > UINT32_MAX - cursor->tick)
        return RECVX_SOUND_SEQUENCE_INVALID;
    *tick = cursor->tick + delta;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_sequence_next(const unsigned char *data, size_t size,
                               RecvxSoundSequenceCursor *cursor,
                               RecvxSoundSequenceEvent *event)
{
    if (!data || !cursor || !event || cursor->end > size ||
        cursor->offset > cursor->end || !cursor->resolution)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (cursor->ended) return RECVX_SOUND_SEQUENCE_END;
    RecvxSoundSequenceCursor staged = *cursor;
    staged.loop_jumped=0;
    RecvxSoundSequenceEvent decoded = {0};
    decoded.offset = staged.offset;
    uint32_t delta = 0;
    if (!staged.skip_delta && !variable(data, staged.end, &staged.offset, &delta))
        return RECVX_SOUND_SEQUENCE_INVALID;
    staged.skip_delta = 0;
    if (delta > UINT32_MAX - staged.tick) return RECVX_SOUND_SEQUENCE_INVALID;
    /* Before an explicit tempo, only zero-delta events are accepted. Source
     * default timing is not inferred from the SMF convention. */
    if (delta && !staged.tempo) return RECVX_SOUND_SEQUENCE_REQUIRED;
    const uint64_t elapsed = (uint64_t)delta * staged.tempo;
    if (elapsed > UINT64_MAX - staged.time_scaled) return RECVX_SOUND_SEQUENCE_INVALID;
    staged.tick += delta; staged.time_scaled += elapsed;
    if (staged.offset >= staged.end) return RECVX_SOUND_SEQUENCE_INVALID;
    unsigned status = data[staged.offset++];
    if (status < 128u) {
        if (staged.running_status < 0x80 || staged.running_status >= 0xf0)
            return RECVX_SOUND_SEQUENCE_INVALID;
        status = staged.running_status;
        --staged.offset;
    }
    decoded.status = (uint8_t)status;
    if (status == 0xff) {
        if (staged.offset >= staged.end) return RECVX_SOUND_SEQUENCE_INVALID;
        const unsigned type = data[staged.offset++];
        uint32_t length;
        if (!variable(data, staged.end, &staged.offset, &length) ||
            !fits(staged.offset, length, staged.end)) return RECVX_SOUND_SEQUENCE_INVALID;
        decoded.data1 = (uint8_t)type;
        if (type == 0x51) {
            if (length != 3) return RECVX_SOUND_SEQUENCE_INVALID;
            const unsigned char *p = data + staged.offset;
            staged.tempo = (uint32_t)p[0]<<16 | (uint32_t)p[1]<<8 | p[2];
            if (!staged.tempo) return RECVX_SOUND_SEQUENCE_INVALID;
            staged.offset += 3;
        } else if (type == 0x2f) {
            if (length != 0) return RECVX_SOUND_SEQUENCE_INVALID;
            staged.ended = 1;
        } else return RECVX_SOUND_SEQUENCE_REQUIRED;
    } else if (status < 0xf0) {
        const unsigned kind = status & 0xf0;
        unsigned count;
        switch (kind) {
        case 0x80: case 0xc0: case 0xd0: count = 1; break;
        case 0x90: case 0xb0: case 0xe0: count = 2; break;
        default: return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        if (!fits(staged.offset, count, staged.end)) return RECVX_SOUND_SEQUENCE_INVALID;
        const unsigned first = data[staged.offset++];
        const unsigned second = count == 2 ? data[staged.offset++] : 0;
        /* MODMIDI 0x13c0 ORs BOTH channel data bytes for the skip marker. */
        staged.skip_delta = ((first | second) & 128u) != 0;
        decoded.data1 = (uint8_t)(first & 127u);
        decoded.data2 = (uint8_t)(second & 127u);
        decoded.data_count = (uint8_t)count;
        if (kind == 0xb0) {
            /* Controllers other than basic volume/pan/expression include
             * source loop and synthesizer operations, not disposable metadata. */
            if (decoded.data1 != 7 && decoded.data1 != 10 && decoded.data1 != 11 &&
                decoded.data1!=6 && decoded.data1!=38 && decoded.data1!=98 && decoded.data1!=99)
                return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        staged.running_status = (uint8_t)status;
        if(kind==0xb0 && staged.loops_enabled) {
            const unsigned controller=decoded.data1,value=decoded.data2;
            if(controller==99){staged.nrpn=(uint8_t)value;staged.loop_number=255;}
            else if(controller==6) {
                staged.loop_number=(uint8_t)value;
                if(staged.nrpn==0) {
                    unsigned slot=8;
                    for(unsigned i=0;i<8;++i)if(staged.loops[i].id==value){slot=i;break;}
                    if(slot==8)for(unsigned i=0;i<8;++i)if(staged.loops[i].id==255){slot=i;break;}
                    if(slot==8)return RECVX_SOUND_SEQUENCE_REQUIRED;
                    staged.loops[slot].id=(uint8_t)value;staged.loops[slot].remaining=255;
                    staged.loops[slot].offset=staged.offset;staged.loops[slot].tick=staged.tick;
                    staged.loops[slot].time_scaled=staged.time_scaled;
                    staged.loops[slot].running_status=staged.running_status;
                }
            } else if(controller==38 && staged.nrpn==1 && staged.loop_number!=255) {
                unsigned slot=8;
                for(unsigned i=0;i<8;++i)if(staged.loops[i].id==staged.loop_number){slot=i;break;}
                if(slot==8)return RECVX_SOUND_SEQUENCE_REQUIRED;
                if(staged.loops[slot].remaining==255)staged.loops[slot].remaining=(uint8_t)value;
                if(!value || staged.loops[slot].remaining) {
                    if(staged.loops[slot].offset>=staged.end)return RECVX_SOUND_SEQUENCE_INVALID;
                    staged.offset=staged.loops[slot].offset;staged.tick=staged.loops[slot].tick;
                    staged.time_scaled=staged.loops[slot].time_scaled;
                    staged.running_status=staged.loops[slot].running_status;
                    staged.loop_jumped=1;
                    if(value)--staged.loops[slot].remaining;
                } else staged.loops[slot].remaining=255;
            }
        }
    } else return RECVX_SOUND_SEQUENCE_REQUIRED;
    decoded.tick = staged.tick;
    decoded.tempo = staged.tempo;
    decoded.time_us = staged.time_scaled / staged.resolution;
    *cursor = staged;
    *event = decoded;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_sequence_runtime_begin(const unsigned char *data, size_t size,
                                       const RecvxSoundSequenceView *view,
                                       RecvxSoundSequenceRuntime *runtime)
{
    RecvxSoundSequenceRuntime staged = {0};
    if (!data || !view || !runtime || size > UINT32_MAX)
        return RECVX_SOUND_SEQUENCE_INVALID;
    staged.data = data;
    staged.size = size;
    staged.view = *view;
    const int result = recvx_sound_sequence_begin(data, size, view, &staged.cursor);
    if (result != RECVX_SOUND_SEQUENCE_OK)
        return result;
    staged.active = 1;
    *runtime = staged;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_sequence_runtime_tick(RecvxSoundSequenceRuntime *runtime,
                                      uint64_t elapsed_us, uint32_t budget,
                                      RecvxSoundSequenceDispatch dispatch,
                                      void *context, uint32_t *events)
{
    if (events)
        *events = 0;
    if (!runtime || !runtime->active || !dispatch)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (elapsed_us > UINT64_MAX / 128u ||
        elapsed_us * 128u > UINT64_MAX - runtime->now_fixed)
        return RECVX_SOUND_SEQUENCE_INVALID;

    return recvx_sound_sequence_runtime_tick_fixed(runtime, elapsed_us * 128u,
                                                   budget, dispatch, context, events);
}

static int deadline_due(uint64_t time_scaled, uint16_t resolution,
                        uint64_t now_fixed)
{
    const uint64_t quotient = time_scaled / resolution;
    const uint64_t remainder = time_scaled % resolution;
    const uint64_t now_whole = now_fixed / 128u;
    if (quotient < now_whole)
        return 1;
    if (quotient > now_whole || quotient > UINT64_MAX / 128u)
        return 0;
    /* The remaining product is bounded by uint16 resolution * 128. */
    return remainder * 128u <= (now_fixed - quotient * 128u) * resolution;
}

int recvx_sound_sequence_runtime_tick_fixed(RecvxSoundSequenceRuntime *runtime,
                                            uint64_t elapsed_fixed, uint32_t budget,
                                            RecvxSoundSequenceDispatch dispatch,
                                            void *context, uint32_t *events)
{
    if (events)
        *events = 0;
    if (!runtime || !runtime->active || !dispatch)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (elapsed_fixed > UINT64_MAX - runtime->now_fixed)
        return RECVX_SOUND_SEQUENCE_INVALID;

    RecvxSoundSequenceRuntime staged = *runtime;
    staged.now_fixed += elapsed_fixed;
    staged.now_us = staged.now_fixed / 128u;
    uint32_t delivered = 0;
    for (;;) {
        if (staged.cursor.ended)
            break;
        RecvxSoundSequenceCursor next_cursor = staged.cursor;
        RecvxSoundSequenceEvent decoded = {0};
        const int result = recvx_sound_sequence_next(staged.data, staged.size,
                                                      &next_cursor, &decoded);
        if (result == RECVX_SOUND_SEQUENCE_END)
            break;
        if (result != RECVX_SOUND_SEQUENCE_OK) {
            *runtime = staged;
            if (events) *events = delivered;
            return result;
        }
        /* Compare the rational deadline without multiplying host time (which
         * may overflow). time_us is only a floor for display, not a deadline. */
        if (!deadline_due(next_cursor.time_scaled, next_cursor.resolution,
                          staged.now_fixed))
            break;
        if (delivered == budget) {
            *runtime = staged;
            if (events) *events = delivered;
            return RECVX_SOUND_SEQUENCE_BUDGET;
        }
        if (staged.dispatched == UINT32_MAX) {
            *runtime = staged;
            if (events) *events = delivered;
            return RECVX_SOUND_SEQUENCE_INVALID;
        }
        const int callback = dispatch(context, &decoded);
        if (callback != 0) {
            *runtime = staged;
            if (events) *events = delivered;
            return callback == RECVX_SOUND_SEQUENCE_INVALID ?
                RECVX_SOUND_SEQUENCE_INVALID : RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        staged.cursor = next_cursor;
        ++staged.dispatched;
        ++delivered;
    }
    *runtime = staged;
    if (events) *events = delivered;
    return RECVX_SOUND_SEQUENCE_OK;
}
