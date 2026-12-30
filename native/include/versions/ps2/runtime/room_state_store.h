#pragma once
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { RECVX_ROOM_STATE_SLOTS = 10, RECVX_ROOM_STATE_MANUAL_FIRST = 1,
    RECVX_ROOM_STATE_AUTO_COUNT = 3 };
/* Autosave FIFO order, oldest to newest when full. Slot 0 follows 9. */
static const unsigned recvx_room_state_auto_slots[RECVX_ROOM_STATE_AUTO_COUNT] = {8u, 9u, 0u};
static inline int recvx_room_state_is_auto(unsigned slot)
{
    for (unsigned i = 0; i < RECVX_ROOM_STATE_AUTO_COUNT; ++i)
        if (recvx_room_state_auto_slots[i] == slot) return 1;
    return 0;
}

typedef enum RecvxRoomStateResult {
    RECVX_ROOM_STATE_OK = 0, RECVX_ROOM_STATE_ABSENT = 1,
    RECVX_ROOM_STATE_DAMAGED = 2, RECVX_ROOM_STATE_INCOMPATIBLE = 3,
    RECVX_ROOM_STATE_IO = 4, RECVX_ROOM_STATE_BAD_ARGUMENT = 5
} RecvxRoomStateResult;

typedef struct RecvxRoomStateMetadata {
    uint8_t stage, room, room_case, entry, player;
    uint64_t entry_serial;
    uint8_t outfits; /* In memory only. Stored in an optional PC companion. */
} RecvxRoomStateMetadata;

/* In-memory catalog only. Every disk field has an explicit little-endian wire
 * encoding; no C struct, native pointer or device handle is written to disk. */
typedef struct RecvxRoomStateInfo {
    RecvxRoomStateResult status;
    unsigned slot, automatic;
    RecvxRoomStateMetadata metadata;
    uint32_t payload_size, payload_crc;
    uint64_t sequence, utc_filetime, session_id;
    char baseline_elf[65], source_identity[97], build_identity[65];
} RecvxRoomStateInfo;

/* Single serialized caller owner (the native host uses its IO worker). Do not
 * call concurrently or borrow directory/error strings across jobs.
 * Configure does not create or write files. The ELF
 * fingerprint checks the baseline executable only, not all user-supplied assets.
 * Source/build strings record provenance and do not reject compatible schemas.
 * Relative directories are resolved once, against the caller's current path. */
RecvxRoomStateResult recvx_room_state_store_configure(const wchar_t *directory,
    const char *baseline_elf, const char *source_identity);
RecvxRoomStateResult recvx_room_state_store_write(unsigned slot,
    const void *payload, size_t size, int automatic,
    const RecvxRoomStateMetadata *metadata, RecvxRoomStateInfo *written);
/* FIFO 8,9,0: compact by sequence after gaps or interrupted shifts.
 * A full ordered queue carries 9->8 and 0->9 before publishing 0.
 * Every file replacement is atomic; the multi-slot shift is not transactional.
 * Failure retains already-published prefixes; there is no cursor sidecar. */
RecvxRoomStateResult recvx_room_state_store_write_auto(const void *payload,
    size_t size, const RecvxRoomStateMetadata *metadata, RecvxRoomStateInfo *written);
/* Failed read leaves payload, actual_size and info untouched. The runtime must
 * still validate its own payload schema before retiring the current session. */
RecvxRoomStateResult recvx_room_state_store_read(unsigned slot, void *payload,
    size_t capacity, size_t *actual_size, RecvxRoomStateInfo *info);
/* Each slot distinguishes absent/damaged/incompatible/unreadable. Operational
 * failure leaves the caller's entire catalog untouched. */
RecvxRoomStateResult recvx_room_state_store_catalog(RecvxRoomStateInfo *slots, size_t count);
RecvxRoomStateResult recvx_room_state_store_latest(int automatic_only, unsigned *slot);
/* Optional JPEG with a checked identity trailer. Same serialized owner as
 * the store. A late photo may follow a shifted save but never a new occupant. */
enum { RECVX_STATE_JPEG_LIMIT = 512 * 1024 };
size_t recvx_room_photo_read(const RecvxRoomStateInfo *info, unsigned char *jpeg, size_t capacity);
int recvx_room_photo_publish(const RecvxRoomStateInfo *info, const unsigned char *jpeg, size_t size);
const wchar_t *recvx_room_state_store_directory(void);
const char *recvx_room_state_store_last_error(void);

#ifdef __cplusplus
}
#endif
