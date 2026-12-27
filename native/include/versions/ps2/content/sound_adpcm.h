#ifndef RECVX_SOUND_ADPCM_H
#define RECVX_SOUND_ADPCM_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { RECVX_ADPCM_OK=0, RECVX_ADPCM_INVALID=1,
       RECVX_ADPCM_REQUIRED=2, RECVX_ADPCM_STOPPED=3 };
/* Resource-relative block cursor. Caller owns immutable bytes for its lifetime.
 * No PS2 pointers, SPU RAM address, envelope or owner/list state is inferred.
 * end_seen is a sticky block marker, NOT a sample-clock ENDX observation.
 * A loop may set end_seen while stopped remains0. */
typedef struct RecvxAdpcmStream {
    uint32_t size, next_block, loop_block;
    int16_t recent, previous;
    uint8_t end_seen, stopped;
} RecvxAdpcmStream;

/* Size is bounded to16MiB and16-byte alignment. Loop defaults to start of
 * resource, as required by this explicit resource-local stream interface. */
int recvx_adpcm_stream_init(size_t size, RecvxAdpcmStream *output);
/* Decode one16-byte block with supplied history. Predictor0..4, shift0..12
 * and flags0..7 only; other encodings are REQUIRED, not silently repaired.
 * All failures preserve history, output samples and flags. Inputs and writable
 * outputs must occupy separate, nonoverlapping storage. */
int recvx_adpcm_block(const uint8_t *bytes, size_t size,
    int16_t *recent, int16_t *previous, int16_t output[28], uint8_t *flags);
/* Decode then follow block flags:4 records loop start,1 marks end,2 on an
 * end block repeats. Predictor history persists across loops. Missing next
 * block is INVALID. Failure preserves cursor and output. This is raw sample
 * fetching, not the SPU decode FIFO, pitch interpolation or mix timing. */
int recvx_adpcm_stream_next(const uint8_t *bytes, size_t size,
    RecvxAdpcmStream *stream, int16_t output[28]);

#ifdef __cplusplus
}
#endif
#endif
