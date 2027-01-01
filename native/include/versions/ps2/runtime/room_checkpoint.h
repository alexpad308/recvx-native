#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Native room-entry checkpoint: explicit 0x838-byte PS2 SAVEFILE prefix,
 * followed by magic/schema/size, US CRT RNG, costume, entry flags and the
 * 64-byte expanded RDX SHA256. Schema 2 flags also retain the sound branch,
 * practice status and crossbow mode. Schema 3 adds an inherited SHOT source
 * in unused flag bits and stores two binary SHA256s in the same 64 bytes
 * (expanded room, enemy SHOT). No pointers, device resources or system
 * configuration are stored.
 * This rebuilds a room through the source saved-game path (retry semantics),
 * rather than restoring a frame or serializing transient actor/event state. */
#define RECVX_ROOM_CHECKPOINT_BYTES 0x894u

/* Call only after a successful complete original task scan. Returns 1 once for
 * each newly certified natural room, 2 for a restored entry (no autosave),
 * 0 while pending/already certified, -1 if that
 * room's snapshot could not be encoded. Certification needs InitEvent, room
 * sound arrival and the first successful Game generation. */
int recvx_monitor_checkpoint_confirm(void);
/* Copies the immutable certified entry baseline. Never captures current-frame
 * gameplay. Returns 0 for no certified entry, bad size or changed room owner. */
int recvx_monitor_checkpoint_capture(uint8_t *out, size_t size, uint64_t *serial);
/* Pure schema/supported-player validation; does not retire or mutate live work. */
int recvx_monitor_checkpoint_validate(const uint8_t *data, size_t size);
/* Requires a freshly reopened Title session at monitor phase0. Executes the
 * real bhFirstGameStart with ss_flg0x200, retaining zero save/retry counters.
 * The later room attach checks the immutable RDX digest before FinishRoom.
 * It does not read/write regular save slots or restore CONFIGFILE settings. */
int recvx_monitor_checkpoint_load(const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif
