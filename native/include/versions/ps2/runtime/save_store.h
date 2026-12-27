#pragma once
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
#include "versions/ps2/runtime/save_format.h"
#include "versions/ps2/runtime/typewriter_menu.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Native saves retain PS2 size. Export projects the extended mode word
 * (Hard and active countdown) before writing the PS2 checksum. The store
 * owns path selection, validation and atomic replacement; callers own the
 * source/control state used to build the payload. PC implementation lives in
 * platform/pc/modern/storage. A copied slot file may be renamed to any valid
 * slot filename; its header slot records provenance, not destination binding. */
int recvx_save_store_write_slot(unsigned slot, const uint8_t *payload, size_t size);
int recvx_save_store_read_slot(unsigned slot, uint8_t *payload, size_t size);
/* Optional cosmetic companion, bound to a validated slot payload. */
unsigned recvx_save_store_read_outfits(unsigned slot,const uint8_t *payload,size_t size);
void recvx_save_store_write_outfits(unsigned slot,const uint8_t *payload,size_t size,unsigned choices);
int recvx_save_store_write_system(const uint8_t *payload, size_t size);
int recvx_save_store_read_system(uint8_t *payload, size_t size);
/* Initial settings admission: 0 valid, 1 malformed/IO failure, 2 absent.
 * Only an absent file permits original default settings. */
int recvx_save_store_read_system_optional(uint8_t *payload, size_t size);
/* Read-only slot catalog. Missing, zero-initialized, damaged and unreadable
 * entries are distinct. A failed scan leaves the caller's catalog untouched. */
int recvx_save_store_catalog(RecvxSaveSlotInfo *slots, size_t count);
/* Mirror a committed logical payload into a new PS2 card image. The source
 * Slots0..14 use RECVX_PS2_CARD_TEMPLATE/RECVX_PS2_CARD_MIRROR;
 * slots15..29 use RECVX_PS2_CARD2_TEMPLATE/RECVX_PS2_CARD2_MIRROR.
 * Both defaults can use the supplied first-card template; outputs are distinct.
 * Return 0 on commit, 1 when unconfigured, 2 on a
 * configured mirror failure. Native save ownership remains independent. */
int recvx_save_store_mirror_slot(unsigned slot, const uint8_t *payload, size_t size);
/* Single owned subprocess, polled by the modal task without blocking rendering.
 * Begin/poll return 3 while pending, otherwise the results above. No second
 * save may replace its input files until completion/cancel. Timeout is 10s;
 * native commits remain valid on mirror failure. Cancel on owner teardown. */
int recvx_save_store_mirror_begin(unsigned slot, const uint8_t *payload, size_t size);
int recvx_save_store_mirror_poll(void);
void recvx_save_store_mirror_cancel(void);
/* Select the logical slot used by the native title/typewriter bridge. The
 * host UI may replace this value later; RECVX_SAVE_SLOT provides a stable
 * test and headless configuration seam and defaults to slot 0. */
unsigned recvx_save_store_selected_slot(void);
const wchar_t *recvx_save_store_directory(void);

#ifdef __cplusplus
}
#endif
