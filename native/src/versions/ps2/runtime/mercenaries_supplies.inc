/* Included by mercenaries_route.c. The live SYS span is read only here.
 * Only a successful scoring step can publish a prepared bag. */
#include "game/inventory_navigation.h"
#include "versions/ps2/runtime/player_health.h"

/* WeaponSet number -> reserve item from Combi_00/01/02 and Combi_99.
 * Use a nominal single-shot motion 101 duration (SYSTEM.AFS) or the
 * automatic fire interval (WpnTab.fend_ct + 1) for supply priority only.
 * No timing or reload state is written back to the weapon controller. */
static const struct {
    unsigned ammo, ticks;
} merc_reload[17] = {
    [3] = {12,16}, [4] = {12,16}, [5] = {12,12}, [6] = {13,20},
    [8] = {38,3}, [10] = {18,9}, [11] = {14,28}, [12] = {42,4},
    [13] = {40,30}, [14] = {15,41}, [15] = {16,41}, [16] = {17,41}
};

static RecvxMercStatus merc_bag_layout(const uint32_t items[12], const uint16_t **types,
    unsigned *occupied)
{
    size_t count = 0;
    *types = recvx_ps2_us_inventory_item_types(&count);
    if (!*types || count != 156u) return RECVX_MERC_REQUIRED;
    if (items[0] >= 10u || items[10] || items[11] || (items[0] && !items[items[0]]))
        return RECVX_MERC_INVALID;
    *occupied = 0;
    for (unsigned i = 2; i < 10; ++i) {
        const unsigned id = (items[i] >> 16) & 255u;
        if (!items[i]) continue;
        if (!id || id >= count || (items[i] & 0x08000000u)) return RECVX_MERC_INVALID;
        *occupied += ((*types)[id] & 0x100u) ? 2u : 1u;
    }
    return *occupied <= 8u ? RECVX_MERC_ACCEPTED : RECVX_MERC_INVALID;
}

static RecvxMercStatus merc_supplies(const uint32_t items[12], int hp, RecvxMercSupplies *out)
{
    if (!items || !out || hp < 0 || hp > recvx_player_max_hp(0)) return RECVX_MERC_INVALID;
    const uint16_t *types;
    unsigned occupied;
    const RecvxMercStatus status = merc_bag_layout(items, &types, &occupied);
    if (status) return status;
    RecvxMercSupplies result = {0};
    result.hp = hp;
    result.max_hp = recvx_player_max_hp(0);
    for (unsigned i = 2; i < 10; ++i) {
        const unsigned id = (items[i] >> 16) & 255u;
        if (!(types[id] & 1u)) continue;
        uint8_t weapon = 0;
        if (recvx_inventory_weapon_number(items[i], 0, &weapon) != RECVX_INVENTORY_NAVIGATION_OK)
            return RECVX_MERC_INVALID;
        if (weapon >= sizeof(merc_reload)/sizeof(merc_reload[0]) || !merc_reload[weapon].ammo)
            continue;
        unsigned rounds = items[i] & 65535u;
        /* Count a shared reserve once per distinct weapon, even with duplicates. */
        if (!(result.compatible & (1u << weapon))) {
            for (unsigned j = 2; j < 10; ++j)
                if (((items[j] >> 16) & 255u) == merc_reload[weapon].ammo)
                    rounds += items[j] & 65535u;
        }
        result.compatible |= 1u << weapon;
        result.fire_ticks[weapon] += rounds * merc_reload[weapon].ticks;
    }
    *out = result;
    return RECVX_MERC_ACCEPTED;
}

RecvxMercStatus recvx_merc_route_pickup_plan(const RecvxMercRoute *route,
    unsigned drop_id, const uint32_t items[12], uint32_t prepared[12])
{
    if (!route || !items || !prepared || prepared == items || drop_id < RECVX_MERC_FIRST_DROP ||
        drop_id >= RECVX_MERC_FIRST_DROP + RECVX_MERC_KILL_LIMIT) return RECVX_MERC_INVALID;
    const unsigned index = drop_id - RECVX_MERC_FIRST_DROP;
    const RecvxMercGame *game = &route->game;
    if (route->failure || game->phase != RECVX_MERC_ACTIVE || !game->room ||
        game->objects[index + 1].room != game->room) return RECVX_MERC_STALE;
    const RecvxMercDrop drop = game->drops[index];
    /* tick() expires a one-tick pickup before applying this scan's events. */
    if (!drop.kind || drop.ticks == 1u) return RECVX_MERC_STALE;
    unsigned id;
    if (drop.kind == RECVX_MERC_GREEN_HERB) id = 21;
    else if (drop.kind == RECVX_MERC_AMMO && drop.weapon < sizeof(merc_reload)/sizeof(merc_reload[0]) &&
        merc_reload[drop.weapon].ammo) id = merc_reload[drop.weapon].ammo;
    else return RECVX_MERC_UNSUPPORTED;
    if (!drop.quantity || !drop.ticks || (id == 21u && drop.quantity != 1u)) return RECVX_MERC_INVALID;

    /* Preserve GetItem's stack flag and eight-cell occupancy. SMG magazines
     * (38) are individual items even though their counter is a percentage. */
    const uint16_t *types;
    unsigned used;
    const RecvxMercStatus status = merc_bag_layout(items, &types, &used);
    if (status) return status;
    uint32_t staged[12];
    memcpy(staged, items, sizeof(staged));
    unsigned empty = 0, amount = drop.quantity;
    for (unsigned slot = 2; slot < 10; ++slot) {
        const unsigned item = (items[slot] >> 16) & 255u;
        if (!item && !empty) empty = slot;
        if (item == id && (types[id] & 0x200u)) {
            const unsigned have = items[slot] & 65535u;
            if (have > 999) return RECVX_MERC_INVALID;
            const unsigned add = amount < 999 - have ? amount : 999 - have;
            staged[slot] += add;
            amount -= add;
        }
    }
    if (amount) {
        if (used == 8 || !empty) return RECVX_MERC_BAG_FULL;
        staged[empty] = (id << 16) | amount;
    }
    unsigned boundary;
    uint32_t sorted[12];
    if (recvx_ps2_us_inventory_sort(staged, 12, 0, sorted, &boundary))
        return RECVX_MERC_REQUIRED;
    if (items[0] && sorted[items[0]] != items[items[0]]) return RECVX_MERC_INVALID;
    memcpy(prepared, sorted, sizeof(sorted));
    return RECVX_MERC_ACCEPTED;
}
