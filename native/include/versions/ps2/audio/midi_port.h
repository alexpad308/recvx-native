#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Bounded native SND_WORK view. Work index, game slot and routed port are
 * separate identities. No EE pointer layout, device or driver borrow lives here.
 * Source initialization owns ten work entries and eight game slot handles.
 * Work2 can route to port8/9 while its handle remains at the same address. */
typedef struct RecvxMidiPort {
    int32_t active, volume, pan, pitch, request, port, volume_timer;
    int32_t bank, sequence, priority, sequence_cursor, sequence_started;
} RecvxMidiPort;
enum { RECVX_MIDI_PORT_OK = 0, RECVX_MIDI_PORT_INVALID = 1,
       RECVX_MIDI_PORT_REQUIRED = 2, RECVX_MIDI_WORK_COUNT = 10,
       RECVX_MIDI_SLOT_COUNT = 8, RECVX_MIDI_ROUTED_PORT_COUNT = 10 };

/* Serialized CPU access only. Open selects the first free work entry and
 * publishes the handle last; failure preserves work and caller handle. */
int recvx_midi_port_open(RecvxMidiPort work[RECVX_MIDI_WORK_COUNT], RecvxMidiPort **handle);
int recvx_midi_port_resolve(const RecvxMidiPort work[RECVX_MIDI_WORK_COUNT],
    const RecvxMidiPort *handle, unsigned *index);
int recvx_midi_slot_resolve(const RecvxMidiPort work[RECVX_MIDI_WORK_COUNT],
    RecvxMidiPort *const handles[RECVX_MIDI_SLOT_COUNT], unsigned slot, unsigned *index);
/* Caller must first stop/join or detach every borrower. CPU release alone
 * does not cancel playback, drain a device or invalidate a reused address. */
int recvx_midi_port_close(RecvxMidiPort work[RECVX_MIDI_WORK_COUNT], RecvxMidiPort *handle);

#ifdef __cplusplus
}
#endif
