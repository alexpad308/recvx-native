#pragma once

#include <stddef.h>
#include <stdint.h>

#define RECVX_PS2_CONFIG_PAYLOAD_SIZE 0x34u
#define RECVX_PS2_SAVE_PAYLOAD_SIZE 0x838u

/* Native disk-only mode at SAVEFILE +0x10. 3 belongs to Battle checkpoints. */
#define RECVX_SAVE_HARD 4u
/* Timed Native saves only: 0x4e | timer:2 | announcement:4 | ticks:14 | mode:4.
 * One tick = two 60 Hz units. Old saves and untimed saves stay untagged. */
#define RECVX_TIMER_TAG 0x4e000000u
static inline uint32_t recvx_save_mode(uint32_t word)
{
    return (word >> 24) == (RECVX_TIMER_TAG >> 24) ? word & 15u : word;
}
static inline int recvx_story_mode_valid(uint32_t mode)
{
    return mode <= 2u || mode == RECVX_SAVE_HARD;
}

#ifdef __cplusplus
extern "C" {
#endif

/* Validate the Native extension against the matching ev67/69/70 marker
 * before publishing any SYS fields. The caller owns the fixed-size span. */
int recvx_save_timer_valid(uint32_t word, uint32_t flags);

/* PS2 memory-card payload checksum: sum every byte before the final u32. */
uint32_t recvx_ps2_payload_checksum(const uint8_t *payload, size_t size);

/* Validate one fixed-size CONFIGFILE or SAVEFILE payload without interpreting
 * host pointers or overlaying the PS2 disk layout onto a native struct. */
int recvx_ps2_config_payload_valid(const uint8_t *payload, size_t size);
int recvx_ps2_save_payload_valid(const uint8_t *payload, size_t size);

/* Semantic checks after envelope/checksum validation. Room checkpoints may
 * precede the first save. A typewriter slot with count zero must represent
 * the stage 6 handoff. Neither policy applies to PDM or live retry bytes. */
int recvx_story_save_fields_valid(const uint8_t *payload, size_t size);
int recvx_typewriter_slot_fields_valid(const uint8_t *payload, size_t size);

#ifdef __cplusplus
}
#endif
