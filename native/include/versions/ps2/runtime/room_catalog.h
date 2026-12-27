#ifndef RECVX_ROOM_CATALOG_H
#define RECVX_ROOM_CATALOG_H
#ifdef __cplusplus
extern "C" {
#endif
/* Generated from the pinned PS2 DVD directory. Case is part of the identity;
 * absent variants are rejected rather than silently loading case0. */
unsigned recvx_room_catalog_count(void);
const char *recvx_room_catalog_name(unsigned index);
int recvx_room_catalog_find(unsigned stage, unsigned room, unsigned room_case,
    unsigned *index, const char **name);
#ifdef __cplusplus
}
#endif
#endif
