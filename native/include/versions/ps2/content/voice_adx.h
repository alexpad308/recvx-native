#pragma once

#include "host/disc/disc.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Attach the already-open native disc. The owner keeps only the borrowed disc
 * pointer; lifetime remains with the title/monitor owner. */
void recvx_voice_runtime_attach(RecvxDisc *disc);
/* adv.c::CallSystemVoice: same voice slot, partition3 ADV.AFS. */
int recvx_voice_runtime_system(unsigned number);
void recvx_voice_runtime_reset(void);
int recvx_voice_runtime_can_stop(void);
int recvx_voice_runtime_idle_ready(void);
int recvx_voice_runtime_is_paused(void);

/* Read-only playback clock published by the native voice owner. Samples are
 * frames per channel from the current VOICE1.AFS entry. The snapshot remains
 * valid until the next voice request, stop, reset or disc attachment. System
 * ADV.AFS announcements publish inactive/UINT16_MAX to this subtitle view. */
typedef struct RecvxVoiceRuntimeSnapshot {
    uint64_t generation;
    uint16_t voice_number;
    uint8_t active;
    uint8_t paused;
    uint8_t started;
    uint8_t ended;
    uint32_t sample_rate;
    uint64_t total_samples;
    uint64_t played_samples;
} RecvxVoiceRuntimeSnapshot;
int recvx_voice_runtime_snapshot(RecvxVoiceRuntimeSnapshot *snapshot);

/* Event callback adapters. Return 0 only after a complete host request has
 * been accepted, -1 while source semantics or the device are unavailable,
 * and -2 for malformed host arguments. */
int recvx_voice_runtime_on(void *context, uint8_t position_kind,
                           uint8_t position_index, uint16_t voice_number,
                           uint8_t mode, uint16_t fade_rate);
int recvx_voice_runtime_wait(void *context, uint8_t position_kind,
                             uint8_t position_index, uint16_t voice_number,
                             uint8_t mode, uint16_t fade_rate);
int recvx_voice_runtime_on_bytes(uint16_t voice_number, uint8_t mode, uint16_t fade_rate,
                                 const uint8_t *encoded, size_t encoded_size);
int recvx_voice_runtime_start(void *context);
int recvx_voice_runtime_off(void *context, uint16_t stop_rate);
/* Advances the source ADX fade worker once at the VsyncFunc boundary. */
int recvx_voice_runtime_tick(void);
int recvx_voice_runtime_fade_volume(int volume, int frames);

#ifdef __cplusplus
}
#endif
