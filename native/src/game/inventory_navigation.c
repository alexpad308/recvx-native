#include "game/inventory_navigation.h"

#include <string.h>

RecvxInventoryNavigationResult recvx_inventory_main_wait(
    unsigned wait, unsigned number, unsigned *next_wait,
    unsigned *next_number, int *execute)
{
    if (!next_wait || !next_number || !execute || wait > 4u || number > 2u)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    *next_wait = wait ? wait - 1u : 0u;
    *next_number = wait ? 2u : number;
    *execute = !wait && number == 2u;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_navigation_sound(
    RecvxInventoryCursor current, uint16_t sakai, uint16_t max_slots,
    uint16_t button_mask, int *play)
{
    RecvxInventoryCursor moved, horizontal = current;
    if (!play || recvx_inventory_navigation_move(current, sakai, max_slots,
            button_mask, &moved) != RECVX_INVENTORY_NAVIGATION_OK)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    if ((button_mask & 3u) && recvx_inventory_navigation_move(current, sakai,
            max_slots, button_mask & 3u, &horizontal) != RECVX_INVENTORY_NAVIGATION_OK)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    const int horizontal_sound = (button_mask & 1u) ? current.screen_slot != 1u :
        ((button_mask & 2u) && current.screen_slot < max_slots);
    const int vertical_sound = (button_mask & 8u) ?
        horizontal.screen_slot < max_slots + 1u :
        ((button_mask & 4u) && horizontal.screen_slot > 2u);
    *play = horizontal_sound || vertical_sound;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_navigation_compute(
    const uint32_t *player_items, size_t player_item_count,
    const uint16_t *item_types, size_t item_type_count,
    RecvxInventoryNavigation *output)
{
    RecvxInventoryNavigation result;
    size_t slot;

    if (!player_items || !item_types || !output || player_item_count < 3 ||
        item_type_count == 0 || item_type_count > 256) {
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }

    result.sakai = 0;
    result.first_empty_slot = 0;
    result.visible_slots = 0;
    for (slot = 2; slot < player_item_count; ++slot) {
        const unsigned item_id = (player_items[slot] >> 16) & 0xffu;
        if (item_id >= item_type_count) {
            return RECVX_INVENTORY_NAVIGATION_MALFORMED;
        }
        if ((item_types[item_id] & 0x100u) == 0) {
            result.sakai = (uint16_t)slot;
            result.first_empty_slot = (uint16_t)slot;
            result.visible_slots = (uint16_t)(slot - 2);
            *output = result;
            return RECVX_INVENTORY_NAVIGATION_OK;
        }
    }

    result.sakai = (uint16_t)player_item_count;
    result.first_empty_slot = (uint16_t)player_item_count;
    result.visible_slots = (uint16_t)(player_item_count - 2);
    *output = result;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_navigation_move(
    RecvxInventoryCursor current, uint16_t sakai, uint16_t max_slots,
    uint16_t button_mask, RecvxInventoryCursor *output)
{
    RecvxInventoryCursor result = current;

    if (!output || (max_slots != 8 && max_slots != 10) || current.list_index == 0 ||
        current.list_index >= 16 || current.screen_slot == 0 ||
        sakai > 16 ||
        current.screen_slot > (uint16_t)(max_slots + 1u) ||
        (button_mask & 0xfff0u) != 0 || (button_mask & 0x0fu) == 0) {
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }
    if (button_mask & 0x1u) {
        if (result.screen_slot >= 3) {
            if (result.list_index <= sakai) {
                --result.list_index;
                result.screen_slot -= 2;
            } else {
                result.list_index -= 2;
                result.screen_slot -= 2;
            }
        } else if (result.screen_slot == 2) {
            --result.list_index;
            --result.screen_slot;
        }
    } else if (button_mask & 0x2u) {
        if (result.screen_slot < max_slots) {
            if (result.list_index < sakai) {
                if ((result.screen_slot & 1u) && result.list_index == sakai - 1u)
                    result.list_index += 2;
                else
                    ++result.list_index;
                result.screen_slot += 2;
            } else {
                result.list_index += 2;
                result.screen_slot += 2;
            }
        }
    }
    if (button_mask & 0x8u) {
        if (result.screen_slot < (uint16_t)(max_slots + 1u)) {
            if (result.list_index < sakai) {
                if (result.screen_slot < max_slots) {
                    if (result.screen_slot & 1u)
                        ++result.screen_slot;
                    else
                        result.screen_slot += 2;
                    ++result.list_index;
                }
            } else {
                ++result.list_index;
                ++result.screen_slot;
            }
        }
    } else if (button_mask & 0x4u) {
        if (result.screen_slot > 2) {
            if (result.list_index < sakai) {
                if (result.list_index > 2) {
                    --result.list_index;
                    result.screen_slot -= 2;
                }
            } else {
                --result.list_index;
                --result.screen_slot;
            }
        }
    }
    if (result.list_index == 0 || result.list_index >= 16 ||
        result.screen_slot == 0 || result.screen_slot > max_slots + 1u)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    *output = result;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_navigation_repeat(
    RecvxInventoryKeyRepeat current, uint32_t pad_on, uint32_t pad_ps,
    RecvxInventoryKeyRepeat *output, int *trigger)
{
    RecvxInventoryKeyRepeat result = current;

    if (!output || !trigger) {
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }
    *trigger = 0;
    if (pad_ps & 0x5800u) {
        result.keywait = 0;
        result.boxwait = 0;
        goto publish;
    }
    if (pad_on & 0x0fu) {
        if (result.keywait > 4)
            ++result.boxwait;
        else
            ++result.keywait;
    } else {
        result.keywait = 0;
        result.boxwait = 0;
    }
    if (result.boxwait > 2 || result.keywait == 1) {
        result.boxwait = 0;
        *trigger = 1;
    }
publish:
    *output = result;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_navigation_confirm(
    RecvxInventoryCommandState current, uint32_t pad_ps, uint32_t status_flags,
    uint32_t monitor_modes, RecvxInventoryCommandState *output, int *trigger)
{
    if (!output || !trigger)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    *output = current;
    *trigger = 0;
    if ((pad_ps & 0x800u) && !(status_flags & 0x60u) && monitor_modes == 0 &&
        current.item_id != 0) {
        output->mode = 4;
        output->testmode = 0;
        output->flag = 0;
        *trigger = 1;
    }
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_command_repeat(
    RecvxInventoryKeyRepeat current, uint32_t pad_on,
    RecvxInventoryKeyRepeat *output, int *trigger)
{
    if (!output || !trigger)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    if (pad_on & 0x1800u) {
        *output = (RecvxInventoryKeyRepeat){0, 0};
        *trigger = 0;
        return RECVX_INVENTORY_NAVIGATION_OK;
    }
    return recvx_inventory_navigation_repeat(current, pad_on & 3u, 0, output, trigger);
}

RecvxInventoryNavigationResult recvx_inventory_command_move(
    uint16_t current, uint16_t maximum, uint16_t button_mask, uint16_t *output)
{
    if (!output || maximum == 0 || current > maximum ||
        (button_mask & 0xfffcu) != 0 || (button_mask & 0x3u) == 0)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    if (button_mask & 0x1u)
        *output = current == 0 ? maximum : (uint16_t)(current - 1u);
    else
        *output = current == maximum ? 0 : (uint16_t)(current + 1u);
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_command_max(
    uint16_t item_id, const uint16_t *item_types, size_t item_type_count,
    uint16_t *maximum)
{
    if (!item_types || !maximum || item_id >= item_type_count || item_id >= 156)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    if (item_types[item_id] & 0x1u)
        *maximum = item_id == 10 ? 4 : 3;
    else
        *maximum = 2;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_command_action(
    uint16_t item_id, uint16_t option, const uint16_t *item_types,
    size_t item_type_count, RecvxInventoryAction *action)
{
    uint16_t maximum = 0;
    if (!action || recvx_inventory_command_max(item_id, item_types, item_type_count,
                                               &maximum) != RECVX_INVENTORY_NAVIGATION_OK ||
        option > maximum)
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    if (item_id == 10 && option == 4)
        *action = RECVX_INVENTORY_ACTION_TOGGLE_LIGHTER;
    else if (option == 1)
        *action = RECVX_INVENTORY_ACTION_INSPECT;
    else if (option == 2)
        *action = RECVX_INVENTORY_ACTION_COMBINE;
    else if (option == 0 && (item_types[item_id] & 0x1u))
        *action = RECVX_INVENTORY_ACTION_EQUIP;
    else
        *action = RECVX_INVENTORY_ACTION_ITEM_USE;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_weapon_number(
    uint32_t item_word, uint8_t current_weapon, uint8_t *weapon_number)
{
    const unsigned item_id = (item_word >> 16) & 0xffu;
    uint8_t result;
    (void)current_weapon;

    if (!weapon_number || (item_word & 0xffff0000u) == 0) {
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }
    switch (item_id) {
    case 0:
        result = 0;
        break;
    case 1:
        result = 20;
        break;
    case 2:
        result = 12;
        break;
    case 3:
        result = 13;
        break;
    case 4:
        result = 11;
        break;
    case 5:
        result = 3;
        break;
    case 6:
        switch ((item_word >> 16) & 0x00007000u) {
        case 0x00001000u:
            result = 15;
            break;
        case 0x00002000u:
            result = 16;
            break;
        case 0x00004000u:
            result = 17;
            break;
        default:
            result = 14;
            break;
        }
        break;
    case 7:
        result = ((item_word >> 16) & 0x00002000u) ? 19 : 10;
        break;
    case 8:
        result = 2;
        break;
    case 9:
        result = 4;
        break;
    case 10:
        result = 5;
        break;
    case 11:
        result = 18;
        break;
    case 32:
        result = 6;
        break;
    case 33:
        result = 7;
        break;
    case 34:
        result = 8;
        break;
    case 55:
        result = 1;
        break;
    case 131:
        result = 3;
        break;
    case 142:
        result = 9;
        break;
    default:
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }
    *weapon_number = result;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_command_slide(
    unsigned remaining, int direction, int *displacement, unsigned *next)
{
    if (!displacement || !next || remaining > 4u ||
        (direction != -1 && direction != 1))
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    *displacement = remaining ? 24 * direction : 0;
    *next = remaining ? remaining - 1u : 0u;
    return RECVX_INVENTORY_NAVIGATION_OK;
}

RecvxInventoryNavigationResult recvx_inventory_equip_transition(
    RecvxInventoryEquipState current, uint32_t item_word, uint32_t selected_slot,
    RecvxInventoryEquipState *output)
{
    RecvxInventoryEquipState next = current;
    uint8_t mapped_weapon;
    if (!output || selected_slot < 1 || selected_slot >= 16 ||
        current.equipped_slot >= 16 || current.requested_weapon >= 30 ||
        recvx_inventory_weapon_number(item_word, current.requested_weapon,
                                      &mapped_weapon) != RECVX_INVENTORY_NAVIGATION_OK) {
        return RECVX_INVENTORY_NAVIGATION_MALFORMED;
    }
    next.requested_weapon = mapped_weapon;
    if (((item_word >> 16) & 0xffu) == 131)
        next.game_flags |= 0x10000000u;
    if (mapped_weapon == current.requested_weapon && current.equipped_slot == selected_slot) {
        next.requested_weapon = 0;
        next.equipped_slot = 0;
        next.game_flags &= ~0x10000000u;
    } else {
        next.equipped_slot = selected_slot;
    }
    *output = next;
    return RECVX_INVENTORY_NAVIGATION_OK;
}
