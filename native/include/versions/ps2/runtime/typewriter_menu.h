#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { RECVX_PS2_CARD_SLOTS = 15, RECVX_TYPEWRITER_SLOTS = 30, RECVX_TYPEWRITER_ROWS = 5,
    RECVX_TYPEWRITER_WAIT_TICKS = 12 };
typedef enum RecvxSaveSlotStatus {
    RECVX_SAVE_SLOT_EMPTY, RECVX_SAVE_SLOT_READY,
    RECVX_SAVE_SLOT_DAMAGED, RECVX_SAVE_SLOT_UNAVAILABLE
} RecvxSaveSlotStatus;
typedef struct RecvxSaveSlotInfo {
    RecvxSaveSlotStatus status;
    uint32_t save_count, game_mode;
    uint8_t player, stage, room, save_room;
} RecvxSaveSlotInfo;
typedef enum RecvxTypewriterPhase {
    RECVX_TYPEWRITER_SELECT, RECVX_TYPEWRITER_CONFIRM,
    RECVX_TYPEWRITER_TRANSFER, RECVX_TYPEWRITER_SUCCESS,
    RECVX_TYPEWRITER_ERROR, RECVX_TYPEWRITER_FINISHED,
    RECVX_TYPEWRITER_CANCELLED, RECVX_TYPEWRITER_PRINTING
} RecvxTypewriterPhase;

typedef struct RecvxTypewriterPrint {
    unsigned count, visible, maximum, timer, active;
    uint32_t sound; /* Source MIDI cue; zero means no cue this tick. */
} RecvxTypewriterPrint;
/* Original McSaveFile draw/count order expressed as one logic-tick snapshot.
 * Draw consumers read visible without advancing count or producing sounds. */
int recvx_typewriter_print_begin(RecvxTypewriterPrint *state, unsigned room, unsigned player);
int recvx_typewriter_print_tick(RecvxTypewriterPrint *state, unsigned player);
typedef struct RecvxTypewriterMenu {
    RecvxTypewriterPhase phase;
    unsigned loading, selected, top, choice, timer, released;
    unsigned key_wait, key_repeat;
    int menu_sound; /* -1 none; source system SE0/2/3. Caller accepts output. */
    RecvxTypewriterPrint printing;
    RecvxSaveSlotInfo slots[RECVX_TYPEWRITER_SLOTS];
} RecvxTypewriterMenu;
/* Explicit scalar state only. Source: SaveScreen/LoadScreen file selection,
 * McSaveFile five-row scrolling, default confirmation and success timer20.
 * File I/O, resource lifetime, task masks and presentation belong to callers. */
int recvx_typewriter_menu_open(RecvxTypewriterMenu *menu, unsigned loading,
    unsigned selected, const RecvxSaveSlotInfo *slots);
int recvx_typewriter_menu_tick(RecvxTypewriterMenu *menu, uint32_t on, uint32_t press);
int recvx_typewriter_menu_complete(RecvxTypewriterMenu *menu, int success);
/* Source bup_00::RoomNameSwitch, zero means no reviewed save-room label. */
unsigned recvx_typewriter_save_room(unsigned stage, unsigned room);
typedef enum RecvxTypewriterRowKind {
    RECVX_TYPEWRITER_ROW_MESSAGE, RECVX_TYPEWRITER_ROW_FONT, RECVX_TYPEWRITER_ROW_MARKER
} RecvxTypewriterRowKind;
typedef struct RecvxTypewriterRowCommand {
    RecvxTypewriterRowKind kind;
    unsigned x, code, count;
    uint32_t color;
} RecvxTypewriterRowCommand;
typedef struct RecvxTypewriterRow {
    unsigned count;
    RecvxTypewriterRowCommand commands[8];
} RecvxTypewriterRow;
/* Source McSaveFile row calls in submission order, including repeated name
 * draws. No glyph decoding, renderer, resource allocation or state advance. */
int recvx_typewriter_row(const RecvxSaveSlotInfo *slot, unsigned printing,
    unsigned visible, RecvxTypewriterRow *row);
#ifdef __cplusplus
}
#endif
