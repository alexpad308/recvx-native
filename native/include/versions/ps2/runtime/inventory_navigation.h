#ifndef RECVX_INVENTORY_NAVIGATION_H
#define RECVX_INVENTORY_NAVIGATION_H

/* Compatibility include. The state machine is now console-independent; the
 * PS2 path keeps this include for existing Monitor callers. */
#include "game/inventory_navigation.h"

/* Only the live action's weapon may read or mutate its ammunition. WeaponSet
 * resolves the variant bits for the launcher and bowgun as well as base IDs. */
static inline int recvx_inventory_weapon_matches(const uint32_t *bag, unsigned weapon)
{
    uint8_t mapped = 0;
    return bag && bag[0] && bag[0] < 12u && weapon &&
        recvx_inventory_weapon_number(bag[bag[0]], 0, &mapped) == RECVX_INVENTORY_NAVIGATION_OK &&
        mapped == weapon;
}

#endif
