#include "versions/ps2/audio/midi_port.h"

_Static_assert(sizeof(RecvxMidiPort) == 48, "Native MIDI work value layout drift");

int recvx_midi_port_open(RecvxMidiPort work[RECVX_MIDI_WORK_COUNT], RecvxMidiPort **handle)
{
    if (!work || !handle) return RECVX_MIDI_PORT_INVALID;
    for (unsigned i = 0; i < RECVX_MIDI_WORK_COUNT; ++i) {
        if (!work[i].active) {
            work[i] = (RecvxMidiPort){1, 127, 64, 8192, 255, (int32_t)i, 0, 0, -1, 0, 0, 0};
            /* Source sdMidiOpenPort initializes these reserved route words
             * when work2 opens; they are not additional game slot handles. */
            if (i == 2) work[8].port = work[9].port = 255;
            *handle = work + i;
            return RECVX_MIDI_PORT_OK;
        }
    }
    return RECVX_MIDI_PORT_REQUIRED;
}

int recvx_midi_port_resolve(const RecvxMidiPort work[RECVX_MIDI_WORK_COUNT],
    const RecvxMidiPort *handle, unsigned *index)
{
    if (!work || !handle || !index) return RECVX_MIDI_PORT_INVALID;
    for (unsigned i = 0; i < RECVX_MIDI_WORK_COUNT; ++i) {
        if (handle == work + i && work[i].active) {
            if (work[i].port < 0 || work[i].port >= 10) return RECVX_MIDI_PORT_REQUIRED;
            *index = i;
            return RECVX_MIDI_PORT_OK;
        }
    }
    return RECVX_MIDI_PORT_INVALID;
}

int recvx_midi_slot_resolve(const RecvxMidiPort work[RECVX_MIDI_WORK_COUNT],
    RecvxMidiPort *const handles[RECVX_MIDI_SLOT_COUNT], unsigned slot, unsigned *index)
{
    if (!handles || slot >= RECVX_MIDI_SLOT_COUNT) return RECVX_MIDI_PORT_INVALID;
    return recvx_midi_port_resolve(work, handles[slot], index);
}

int recvx_midi_port_close(RecvxMidiPort work[RECVX_MIDI_WORK_COUNT], RecvxMidiPort *handle)
{
    unsigned index = 0;
    const int result = recvx_midi_port_resolve(work, handle, &index);
    if (result) return result;
    work[index] = (RecvxMidiPort){0, 127, 64, 0, 255, 0, 0, 0, -1, 0, 0, 0};
    return RECVX_MIDI_PORT_OK;
}
