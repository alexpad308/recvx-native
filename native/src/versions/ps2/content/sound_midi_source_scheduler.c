#include "versions/ps2/content/sound_midi_source_scheduler.h"

int recvx_sound_midi_source_period(uint32_t tempo, uint16_t ppqn, uint32_t scale,
                                   uint32_t *period)
{
    if (!period || !ppqn || !scale) return RECVX_SOUND_SEQUENCE_INVALID;
    const uint32_t first = (tempo << 7) / ppqn;
    const uint32_t value = (first << 8) / scale;
    if (!value) return RECVX_SOUND_SEQUENCE_REQUIRED;
    *period = value;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_midi_source_begin(const unsigned char *data, size_t size,
                                  const RecvxSoundSequenceView *view,
                                  uint32_t increment, uint32_t scale,
                                  RecvxSoundMidiSourceScheduler *scheduler)
{
    RecvxSoundMidiSourceScheduler staged = {0};
    if (!scheduler || !increment || !scale) return RECVX_SOUND_SEQUENCE_INVALID;
    int result = recvx_sound_sequence_begin(data, size, view, &staged.cursor);
    if (result) return result;
    if (view->ticks_per_quarter && view->ticks_per_quarter != staged.cursor.resolution)
        return RECVX_SOUND_SEQUENCE_INVALID;
    staged.tempo = 500000u; /* MODMIDI 0x1b88..0x1bac, not an SMF assumption. */
    result = recvx_sound_midi_source_period(staged.tempo, staged.cursor.resolution,
                                            scale, &staged.period);
    if (result) return result;
    staged.data = data; staged.size = size;
    staged.increment = increment; staged.scale = scale;
    staged.cursor.tempo = staged.tempo; staged.active = 1;
    staged.cursor.loops_enabled=1;
    *scheduler = staged;
    return RECVX_SOUND_SEQUENCE_OK;
}

static int callback_result(int result)
{
    return result == RECVX_SOUND_SEQUENCE_INVALID ?
        RECVX_SOUND_SEQUENCE_INVALID : RECVX_SOUND_SEQUENCE_REQUIRED;
}

int recvx_sound_midi_source_wake(RecvxSoundMidiSourceScheduler *s,
                                 uint32_t wakeups, uint32_t work_budget,
                                 RecvxSoundSequenceDispatch dispatch,
                                 RecvxSoundMidiSourceCleanup cleanup,
                                 void *context, uint32_t *events)
{
    if (events) *events = 0;
    uint32_t checked_period = 0;
    if (!s || s->active != 1 || !s->data || s->size > UINT32_MAX ||
        !s->increment || s->ended > 1 || s->scan_pending > 1 ||
        s->cleanup_pending > 1 || s->cleanup_index > 32 ||
        s->cursor.offset > s->cursor.end || s->cursor.end > s->size ||
        s->cursor.tempo != s->tempo || s->cursor.ended != s->ended ||
        recvx_sound_midi_source_period(s->tempo, s->cursor.resolution, s->scale,
                                       &checked_period) || checked_period != s->period ||
        s->pending_wakeups >= 4096 ||
        (!s->scan_pending && (s->pending_wakeups || s->cleanup_pending)) ||
        (!s->cleanup_pending && s->cleanup_index) ||
        (s->cleanup_pending && (!s->eot_cursor.ended ||
            s->eot_cursor.offset > s->cursor.end || s->eot_cursor.end != s->cursor.end ||
            s->eot_cursor.resolution != s->cursor.resolution ||
            s->eot_cursor.tempo != s->tempo || s->eot_cursor.tick > s->source_tick)) ||
        (s->scan_pending && (wakeups || s->ended)) ||
        (s->ended && (s->residual || s->used_channels)))
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (wakeups > 4096) return RECVX_SOUND_SEQUENCE_BUDGET;
    const uint64_t scans = wakeups ? wakeups :
        (uint64_t)s->pending_wakeups + s->scan_pending;
    if (s->wakeups > UINT64_MAX - scans) return RECVX_SOUND_SEQUENCE_INVALID;
    if (s->ended || !scans) return RECVX_SOUND_SEQUENCE_OK;
    if (!dispatch) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (wakeups) {
        s->residual += s->increment; /* MODMIDI addu, source uint32 wrap. */
        s->scan_pending = 1; s->pending_wakeups = wakeups - 1;
    }
    while (s->scan_pending) {
        if (s->cleanup_pending) {
            while (s->cleanup_index < 32) {
                const unsigned channel = s->cleanup_index / 2;
                if (!(s->used_channels & (1u << channel))) {
                    s->cleanup_index += 2;
                    continue;
                }
                if (!cleanup) return RECVX_SOUND_SEQUENCE_REQUIRED;
                if (!work_budget) return RECVX_SOUND_SEQUENCE_BUDGET;
                const int accepted = cleanup(context, channel,
                    (s->cleanup_index & 1) ? 123u : 64u);
                if (accepted) return callback_result(accepted);
                --work_budget; ++s->cleanup_index;
            }
            /* Source clears playing before 0x14bc and stores zero residual
             * after it. Host cleanup_pending represents that suspended seam;
             * completion is never exposed until every message is accepted. */
            s->cursor = s->eot_cursor; s->ended = 1; s->residual = 0;
            s->used_channels = 0; s->cleanup_pending = s->cleanup_index = 0;
            s->scan_pending = 0; s->pending_wakeups = 0;
            ++s->wakeups;
            break;
        }
        uint32_t due_tick = 0;
        int result = recvx_sound_sequence_peek_tick(s->data, s->size, &s->cursor, &due_tick);
        if (result) return result;
        if (due_tick <= s->source_tick) {
            RecvxSoundSequenceCursor next = s->cursor;
            RecvxSoundSequenceEvent decoded = {0};
            result = recvx_sound_sequence_next(s->data, s->size, &next, &decoded);
            if (result) return result;
            uint32_t period = 0;
            result = recvx_sound_midi_source_period(next.tempo, next.resolution,
                                                     s->scale, &period);
            if (result) return result; /* Validate before callback/tempo commit. */
            if (!work_budget) return RECVX_SOUND_SEQUENCE_BUDGET;
            if (next.ended) {
                s->eot_cursor = next; s->cleanup_pending = 1;
            } else {
                if (s->dispatched == UINT32_MAX) return RECVX_SOUND_SEQUENCE_INVALID;
                const uint32_t previous_tick=s->source_tick;
                if(next.loop_jumped)s->source_tick=next.tick;
                const int accepted = dispatch(context, &decoded);
                if (accepted) {s->source_tick=previous_tick;return callback_result(accepted);}
                s->cursor = next; s->tempo = next.tempo; s->period = period;
                if(next.loop_jumped)s->source_tick=next.tick;
                if (decoded.status < 0xf0)
                    s->used_channels |= (uint16_t)(1u << (decoded.status & 15u));
                ++s->dispatched;
                if (events) ++*events;
            }
            --work_budget;
            continue; /* 0xf78 drains all due events before returning to 0x1570. */
        }
        if (s->residual >= s->period) {
            if (!work_budget) return RECVX_SOUND_SEQUENCE_BUDGET;
            s->residual -= s->period; ++s->source_tick; --work_budget;
            continue;
        }
        ++s->wakeups;
        if (!s->pending_wakeups) { s->scan_pending = 0; break; }
        --s->pending_wakeups; s->residual += s->increment;
    }
    return RECVX_SOUND_SEQUENCE_OK;
}
