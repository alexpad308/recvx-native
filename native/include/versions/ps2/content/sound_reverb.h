#ifndef RECVX_SOUND_REVERB_H
#define RECVX_SOUND_REVERB_H
#include "versions/ps2/content/sound_sequence.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxSoundReverbCore {
    int16_t depth;
    uint8_t mode, delay, feedback;
    uint32_t command;
} RecvxSoundReverbCore;

typedef struct RecvxSoundReverbQueued {
    uint32_t command;
    uint8_t data[4];
} RecvxSoundReverbQueued;

#define RECVX_SOUND_REVERB_QUEUE_CAPACITY 128u
/* SdrSetRev (command byte 0x44) uses makebuff8(..., 6, ...): the
 * four-byte command followed by delay and feedback. The queue entry remains
 * the source eight-byte SNDQUE_DATA layout, but data[2]/data[3] are not sent
 * by this command. */
#define RECVX_SOUND_REVERB_PACKET_SIZE 6u

typedef struct RecvxSoundReverbState {
    RecvxSoundReverbCore core[2];
    uint32_t generation;
    uint8_t configured;
    uint8_t queue_read;
    uint8_t queue_write;
    uint16_t queued;
    RecvxSoundReverbQueued queue[RECVX_SOUND_REVERB_QUEUE_CAPACITY];
} RecvxSoundReverbState;

void recvx_sound_reverb_init(RecvxSoundReverbState *state);
/* Decode one source SdrSetRev command. The command layout is fixed-width and
 * contains no host pointers: 0x44, encoded core/mode, signed depth, delay,
 * feedback. State is unchanged on every failure. */
int recvx_sound_reverb_command(RecvxSoundReverbState *state,
    uint32_t command, uint8_t delay, uint8_t feedback);
/* Source sndque_tbl[128] write boundary. Enqueue does not update the applied
 * core state; the caller must drain it at the IOP/device boundary. */
int recvx_sound_reverb_enqueue(RecvxSoundReverbState *state,
    uint32_t command, uint8_t delay, uint8_t feedback);
/* Exact fixed-width queue variant for an IOP caller that owns all four
 * SNDQUE_DATA bytes. The applied core uses data[0]/data[1], while the queue
 * preserves data[2]/data[3] even though SdrSetRev does not transmit them. */
int recvx_sound_reverb_enqueue_data(RecvxSoundReverbState *state,
    uint32_t command, const uint8_t data[4]);
/* Consume one queued command in source order. */
int recvx_sound_reverb_drain(RecvxSoundReverbState *state);
unsigned recvx_sound_reverb_pending(const RecvxSoundReverbState *state);
/* Serialize the FIFO head exactly as sending_req/makebuff8 sends command
 * 0x44: big-endian command word followed by data[0]/data[1].
 * Peek is read-only;
 * the caller commits with recvx_sound_reverb_drain after accepted delivery. */
int recvx_sound_reverb_peek_packet(const RecvxSoundReverbState *state,
    uint8_t packet[RECVX_SOUND_REVERB_PACKET_SIZE]);
typedef int (*RecvxSoundReverbPacketSink)(void *context,
    const uint8_t packet[RECVX_SOUND_REVERB_PACKET_SIZE], unsigned size);
/* Submit the FIFO head to an IOP/DSP-owned sink. Queue state advances only
 * after the sink accepts the complete six-byte 0x44 packet. */
int recvx_sound_reverb_submit(RecvxSoundReverbState *state,
    RecvxSoundReverbPacketSink sink, void *context);
/* Source sdSysServer writes both cores as one logical room update. */
int recvx_sound_reverb_pair(RecvxSoundReverbState *state, int16_t depth,
    uint8_t mode, uint8_t delay, uint8_t feedback);
#ifdef __cplusplus
}
#endif
#endif
