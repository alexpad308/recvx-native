#ifndef RECVX_ROOM_DIRECTORY_H
#define RECVX_ROOM_DIRECTORY_H
#ifdef __cplusplus
extern "C" {
#endif
/* Generated from the pinned room atlas; do not edit.
 * Authority: JP disc map names and geometry; the ZH/EN room names are the
 * atlas's editorial translations, the chapter labels below are editorial too.
 * Room indices match recvx_room_catalog (the pinned PS2 DVD directory), so
 * index n addresses the same RDX in both tables. */
typedef struct RecvxRoomDirectoryEntry {
    unsigned char stage, room, room_case, chapter;
    const char *name_ja, *name_zh, *name_en;
} RecvxRoomDirectoryEntry;

typedef struct RecvxRoomChapter {
    const char *name_zh, *name_en, *name_ja;
} RecvxRoomChapter;

typedef struct RecvxRoomRoute {
    unsigned area, rank, positions, preferred, first_link, links;
    int sound_case; /* travel entrance only, independent of RDX case */
    const char *extra_zh, *extra_en, *extra_ja; /* editorial, no map label */
} RecvxRoomRoute;
typedef struct RecvxRoomLink {
    unsigned target, position;
    int dx, dz; /* signs in original map axes, both zero when unknown */
} RecvxRoomLink;
/* The disc retains the selection backdrop. Only the picker hides it. */
int recvx_room_travel_visible(unsigned index);
const RecvxRoomRoute *recvx_room_route(unsigned index);
const RecvxRoomLink *recvx_room_link(unsigned index);

unsigned recvx_room_directory_count(void);
const RecvxRoomDirectoryEntry *recvx_room_directory_entry(unsigned index);
unsigned recvx_room_chapter_count(void);
const RecvxRoomChapter *recvx_room_chapter(unsigned index);
/* Chapter membership is a contiguous span in catalog order. */
int recvx_room_chapter_span(unsigned chapter, unsigned *first, unsigned *count);
/* 0 = JP, 1 = ZH, 2 = EN. Returns NULL for an unknown entry/ language. */
const char *recvx_room_directory_name(unsigned index, unsigned language);
/* Index of stage/room/room_case, or -1. Case is part of the identity. */
int recvx_room_directory_find(unsigned stage, unsigned room, unsigned room_case);
/* Match visible room names (including editorial EN) and RM#### or RM_####.
 * The console rejects non-ASCII input, so this search is ASCII-only by design.
 * Returns the number of matches written, or -1 when there are more than `cap`. */
int recvx_room_directory_search(const char *needle, unsigned *out, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
