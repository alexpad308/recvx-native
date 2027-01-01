#ifndef RECVX_PS2_INVENTORY_COMBINE_H
#define RECVX_PS2_INVENTORY_COMBINE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RECVX_INVENTORY_COMBINE_OK = 0,
    RECVX_INVENTORY_COMBINE_REQUIRED = 1,
    RECVX_INVENTORY_COMBINE_MALFORMED = 2,
    RECVX_INVENTORY_COMBINE_UNSUPPORTED = 3,
    /* ItemCombination selector 6 has an authored yes/no message phase. */
    RECVX_INVENTORY_COMBINE_PENDING = 4,
    RECVX_INVENTORY_COMBINE_CANCELLED = 5
};

/* Source ItemCombination/Combi_* work. The two words are the authoritative
 * inventory slots and are written in the same order as the PS2 functions,
 * including their partial-write and overflow results. */
typedef struct RecvxInventoryCombineWork {
    uint32_t first, second;
    uint8_t first_slot, second_slot, game_mode;
    uint8_t source_executed;
    uint8_t result; /* ItemCombination caller result, not the raw Combi return. */
    uint8_t equip_slot;
    /* 0 starts selector 6's message phase; 100/101 are the source
     * bhControlMessage selections consumed by ItemCombination. */
    uint8_t message_selection;
    uint16_t message;
    /* Transaction projection of pip[0]/pip[pip[0]] and WeaponSet state.
     * Zero/zero means unequipped. Event/player/menu fields are staged here so
     * the monitor can publish the source writes together after the transaction. */
    uint8_t equipped_slot;
    uint32_t equipped_item;
    uint32_t game_flags;
    uint32_t event_flags[32];
    uint32_t status_flags;
    uint8_t requested_weapon;
    uint8_t actor_mode;
    uint8_t menu_modes[4];
    uint8_t lighter_anim;
    /* Source movement mapped to native live(second)/saved(first) cursors. */
    uint8_t move_direction;
    uint8_t sound_request; /* 0: none; otherwise source system sound + 1. */
} RecvxInventoryCombineWork;

int recvx_ps2_inventory_combine(RecvxInventoryCombineWork *work);
/* Original ItemCombination's transient PARTS/timer state. Embedded in the
 * existing inventory owner; draw snapshots are read-only derived views. */
typedef struct RecvxInventoryCombineCursor {
    float pos[2];
    uint32_t atr;
    uint8_t anim, cen_no;
    float width;
    struct { float a, r, g, b; } col;
} RecvxInventoryCombineCursor;

typedef struct RecvxInventoryCombineAnimation {
    /* CursorInit also retires source PARTS[2]; combination draws use [0..1]. */
    RecvxInventoryCombineCursor cursor[3];
    float delta[2];
    uint8_t steps, delay, result, active;
} RecvxInventoryCombineAnimation;

/* Synchronous projection, never a second persistent menu/inventory owner.
 * subcursor uses original ItemCombination numbering (1 select,3 move,4 done). */
typedef struct RecvxInventoryCombineUi {
    uint32_t *items;
    uint16_t live_slot, saved_slot, live_screen, saved_screen, subcursor;
    uint32_t status_flags;
    uint32_t callback_flags;
    uint16_t subscreen_mode, item_id;
    float brightness;
    unsigned color_count, color_rising;
    uint8_t test_mode, sound_request;
    uint8_t keywait, boxwait; /* Same source repeat fields as ordinary selection. */
} RecvxInventoryCombineUi;

int recvx_ps2_inventory_combine_cursor_init(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui);
/* Full original CursorSet shared by ordinary and combination selection,
 * once after input/sort and never during the moving case3 animation.
 * Ordinary callers clear the secondary PARTS visible bit and project their
 * primary visibility; position, width and RGBA are source outputs. */
int recvx_ps2_inventory_combine_cursor_tick(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui);
/* Original case1 cancel: restores saved logical/screen cursor and PARTS,
 * retires the item-name flag and emits the original cancel sound request. */
int recvx_ps2_inventory_combine_cancel(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui);
int recvx_ps2_inventory_combine_animation_begin(RecvxInventoryCombineAnimation *animation,
    const RecvxInventoryCombineWork *work);
/* Advances the unchanged case3 control/retirement once; active becomes zero
 * only after original retirement. Source writes precede any later failure. */
int recvx_ps2_inventory_combine_animation_tick(RecvxInventoryCombineAnimation *animation,
    const RecvxInventoryCombineWork *work, RecvxInventoryCombineUi *ui);

/* Source bhSearchBullet/Combi_99 reload search over one player's inventory.
 * The inventory words are updated in place and remain the sole state owner. */
typedef struct RecvxInventoryReloadWork {
    uint32_t *items;
    uint16_t item_count;
    uint8_t game_mode, capacity;
    uint8_t source_executed;
    uint8_t result;
    /* Use the live pack bit. Combi_99 still needs the independent status flags. */
    uint32_t game_flags;
    uint32_t state_flags;
    uint8_t check_flags;
} RecvxInventoryReloadWork;

int recvx_ps2_inventory_reload_search(RecvxInventoryReloadWork *work);

#ifdef __cplusplus
}
#endif

#endif
