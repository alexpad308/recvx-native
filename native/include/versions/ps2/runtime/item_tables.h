#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Source-derived build inputs. Display ids and inventory ids remain distinct. */
typedef struct RecvxItemDisplayProfile { int16_t ax, ay, az; uint16_t hide; } RecvxItemDisplayProfile;
extern const RecvxItemDisplayProfile recvx_source_dsptbl[160];
extern const uint8_t recvx_source_itemflg[41][8];
extern const float recvx_source_hoseipos[10][3];
extern const uint32_t recvx_source_getbulletmax[156][4];
extern const uint16_t recvx_source_itemidtbl[16];
extern const uint16_t recvx_source_idsettbl[16];
extern const uint16_t recvx_source_getmestbl[16];
extern const uint16_t recvx_source_inventory_item_types[156];
extern const uint16_t recvx_source_inventory_item_max[156];
/* Use_00 curedata rows with healing or antidote effects. Red herb
 * (22) is a mixing ingredient and has a zero cure mask. */
static inline int recvx_inventory_recovery_item(unsigned id)
{
    return id>=20u && id<30u && id!=22u && (recvx_source_inventory_item_types[id]&0x5fu)==8u;
}
/* Source ItemModelCheck directional tables from item.c. */
extern const int16_t recvx_source_item_check_angles[14][6];
extern const uint16_t recvx_source_item_check_messages[14];
/* Checked callers provide 12 valid words and at least one non-priority slot.
 * Source ItemSort preserves words0/1; equipment retirement belongs to callers. */
int recvx_source_inventory_sort(uint32_t items[12], uint8_t check, unsigned *boundary);
/* Checked deletion caller supplies a valid slot and initialized boundary. */
int recvx_source_inventory_erase(uint32_t items[12], unsigned slot,
    uint8_t check, unsigned *boundary);
/* Live menu variants borrow the original uint16 sakai owner. Failure keeps
 * EraseItem's prior clear/decrement; callers must stop without copyback/rollback.
 * Return 2 for malformed bounds/terminal scan, 0 for accepted source execution. */
int recvx_source_inventory_sort_live(uint32_t items[12], uint8_t check, uint16_t *boundary);
int recvx_source_inventory_erase_live(uint32_t items[12], unsigned slot,
    uint8_t check, uint16_t *boundary);
/* Checked callers supply twelve readable words. Returns the first live match. */
uint32_t *recvx_source_inventory_search(uint32_t items[12], uint16_t itemid);
#ifdef __cplusplus
}
#endif
