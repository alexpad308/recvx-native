#ifndef RECVX_SOUND_MIDI_VOLUME_H
#define RECVX_SOUND_MIDI_VOLUME_H
#include "versions/ps2/content/sound_sequence.h"
#ifdef __cplusplus
extern "C" {
#endif
/* MODMIDI sequence38, per-channel48, master32. These are byte controls,
 * distinct from MODHSYN's uint16 group multiplier. Resetting a sequence
 * restores only the authored channel values; master/trim remain live. */
typedef struct RecvxSoundMidiVolume {
    uint8_t sequence[16], trim[16], master, bound;
} RecvxSoundMidiVolume;
typedef struct RecvxSoundMidiVolumeBatch {
    uint8_t channel[16], value[16], count;
} RecvxSoundMidiVolumeBatch;
/* Atomic all-channel CC7 delivery. Rejection must preserve the sink's state.
 * This accepts real downstream controls only when used for playback. */
typedef int (*RecvxSoundMidiVolumeAccept)(void *, const RecvxSoundMidiVolumeBatch *);
void recvx_sound_midi_volume_init(RecvxSoundMidiVolume *state);
int recvx_sound_midi_volume_sequence_reset(RecvxSoundMidiVolume *state);
int recvx_sound_midi_volume_value(const RecvxSoundMidiVolume *state,unsigned channel,uint8_t *output);
/* selector0..15 sets trim;255 sets master. active is the caller's actual
 * MODMIDI running binding, not inferred from a decoded note or timer. */
int recvx_sound_midi_volume_set(RecvxSoundMidiVolume *state,unsigned selector,unsigned value,
    unsigned active,RecvxSoundMidiVolumeAccept accept,void *context);
/* Transform authored CC7 before downstream dispatch. All other events pass
 * through untouched. Both control state and downstream state are atomic. */
int recvx_sound_midi_volume_dispatch(RecvxSoundMidiVolume *state,
    const RecvxSoundSequenceEvent *event,RecvxSoundSequenceDispatch dispatch,void *context);
#ifdef __cplusplus
}
#endif
#endif
