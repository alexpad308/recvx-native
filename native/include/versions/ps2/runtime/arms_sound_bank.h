#pragma once
#include "host/disc/disc.h"
#include "versions/ps2/cri/adxf.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxArmsSoundBank
{
    unsigned char *data;
    size_t size;
    unsigned request, read_mode, arms_number, entry, disc_number;
    unsigned standalone;
    uint32_t offset, bytes, type, bank;
    uint16_t key;
    size_t header_cursor;
    unsigned completed;
    unsigned source_load_failed;
    int (*install)(unsigned bank, const unsigned char *data, size_t size);
    int (*finish_fx)(void);
    /* LoadSoundPackFile type5 consumes the shared source environment owner. */
    int (*environment)(const unsigned char *data, size_t size);
    /* Production transport only. Isolated tick/validate retain their contract.
     * The common file service advances ADXF; no status query pumps it. */
    ADXF index_handle, pack_handle;
    unsigned char *index_data;
    size_t index_size, index_capacity, pack_capacity;
    RecvxAfs archive;
    RecvxDisc *read_disc;
    unsigned read_phase, read_disc_number, read_arms_number, read_standalone;
    uint16_t read_key;
    int read_result; /* sticky until cold reset; accepted prefixes retained */
} RecvxArmsSoundBank;

enum { RECVX_ARMS_SOUND_WAITING = 1 };

void recvx_arms_sound_bank_reset(RecvxArmsSoundBank *state);
/* Source WpnTab snd_wpno -> RequestArmsSoundBank, then Vsync loader.
 * Returns 0 accepted, -1 required, -2 malformed. Completion requires an
 * accepted native installation and original room-FX bookkeeping.
 * Disc/IDX/AFS data stays host-owned until completion/reset; missing input is an error,
 * not source-style failure silently mistaken for a successful transfer. */
int recvx_arms_sound_bank_request(RecvxArmsSoundBank *state, unsigned weapon, unsigned disc_number);
int recvx_arms_sound_bank_tick(RecvxArmsSoundBank *state, RecvxDisc *disc);
/* Production Vsync entry: pending returns 0 while request stays 2. The shared
 * title file service performs I/O. READEND is host transport completion only;
 * SHOT/FX acceptance does not claim PS2 IOP/DMA/device timing. */
int recvx_arms_sound_bank_tick_live(RecvxArmsSoundBank *state, RecvxDisc *disc);
/* Bounded host SPQ table audit; updates metadata only after all entries pass. */
int recvx_arms_sound_bank_validate(RecvxArmsSoundBank *state);

#ifdef __cplusplus
}
#endif
