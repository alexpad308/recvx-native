#ifndef RECVX_GAME_INVENTORY_NAVIGATION_H
#define RECVX_GAME_INVENTORY_NAVIGATION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

typedef enum RecvxInventoryNavigationResult
{
    RECVX_INVENTORY_NAVIGATION_OK = 0,
    RECVX_INVENTORY_NAVIGATION_MALFORMED = 1
} RecvxInventoryNavigationResult;

typedef struct RecvxInventoryNavigation
{
    uint16_t sakai;
    uint16_t first_empty_slot;
    uint16_t visible_slots;
} RecvxInventoryNavigation;

typedef struct RecvxInventoryCursor
{
    uint16_t list_index;
    uint16_t screen_slot;
} RecvxInventoryCursor;

typedef struct RecvxInventoryKeyRepeat
{
    uint16_t keywait;
    uint16_t boxwait;
} RecvxInventoryKeyRepeat;

typedef struct RecvxInventoryCommandState
{
    uint16_t mode;
    uint16_t testmode;
    uint16_t item_id;
    uint16_t flag;
} RecvxInventoryCommandState;

typedef enum RecvxInventoryAction
{
    RECVX_INVENTORY_ACTION_ITEM_USE = 0,
    RECVX_INVENTORY_ACTION_EQUIP = 1,
    RECVX_INVENTORY_ACTION_INSPECT = 2,
    RECVX_INVENTORY_ACTION_TOGGLE_LIGHTER = 3,
    RECVX_INVENTORY_ACTION_COMBINE = 4
} RecvxInventoryAction;

RecvxInventoryNavigationResult recvx_inventory_main_wait(
    unsigned wait, unsigned number, unsigned *next_wait,
    unsigned *next_number, int *execute);
RecvxInventoryNavigationResult recvx_inventory_navigation_compute(
    const uint32_t *player_items, size_t player_item_count,
    const uint16_t *item_types, size_t item_type_count,
    RecvxInventoryNavigation *output);
RecvxInventoryNavigationResult recvx_inventory_navigation_move(
    RecvxInventoryCursor current, uint16_t sakai, uint16_t max_slots,
    uint16_t button_mask, RecvxInventoryCursor *output);
RecvxInventoryNavigationResult recvx_inventory_navigation_sound(
    RecvxInventoryCursor current, uint16_t sakai, uint16_t max_slots,
    uint16_t button_mask, int *play);
RecvxInventoryNavigationResult recvx_inventory_navigation_repeat(
    RecvxInventoryKeyRepeat current, uint32_t pad_on, uint32_t pad_ps,
    RecvxInventoryKeyRepeat *output, int *trigger);
RecvxInventoryNavigationResult recvx_inventory_navigation_confirm(
    RecvxInventoryCommandState current, uint32_t pad_ps, uint32_t status_flags,
    uint32_t monitor_modes, RecvxInventoryCommandState *output, int *trigger);
RecvxInventoryNavigationResult recvx_inventory_command_move(
    uint16_t current, uint16_t maximum, uint16_t button_mask, uint16_t *output);
RecvxInventoryNavigationResult recvx_inventory_command_repeat(
    RecvxInventoryKeyRepeat current, uint32_t pad_on,
    RecvxInventoryKeyRepeat *output, int *trigger);
RecvxInventoryNavigationResult recvx_inventory_command_max(
    uint16_t item_id, const uint16_t *item_types, size_t item_type_count,
    uint16_t *maximum);
RecvxInventoryNavigationResult recvx_inventory_command_action(
    uint16_t item_id, uint16_t option, const uint16_t *item_types,
    size_t item_type_count, RecvxInventoryAction *action);
RecvxInventoryNavigationResult recvx_inventory_weapon_number(
    uint32_t item_word, uint8_t current_weapon, uint8_t *weapon_number);

typedef struct RecvxInventoryEquipState
{
    uint32_t equipped_slot;
    uint32_t game_flags;
    uint8_t requested_weapon;
} RecvxInventoryEquipState;

RecvxInventoryNavigationResult recvx_inventory_equip_transition(
    RecvxInventoryEquipState current, uint32_t item_word, uint32_t selected_slot,
    RecvxInventoryEquipState *output);
RecvxInventoryNavigationResult recvx_inventory_command_slide(
    unsigned remaining, int direction, int *displacement, unsigned *next);

#ifdef __cplusplus
}
#endif

#endif
