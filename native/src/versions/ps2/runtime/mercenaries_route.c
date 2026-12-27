#include "versions/ps2/runtime/mercenaries_route.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/inventory_types.h"
#include <string.h>

/* The first item is equipped. Keep the two-cell SMGs first for ItemSort.
 * Wesker retains Battle's knife and three mixed herbs. */
static const RecvxMercKit kits[] = {
    {RECVX_MERC_CLAIRE, RECVX_PLAYER_APPEARANCE_CLAIRE, 4,
        {0x9000f,0x70018,0x80001,0x150001,0xc000f}},
    {RECVX_MERC_CLAIRE_RACING, RECVX_PLAYER_APPEARANCE_CLAIRE_RACING, 14,
        {0x60004,0x9000f,0x80001,0x150001,0x100002}},
    {RECVX_MERC_CHRIS, RECVX_PLAYER_APPEARANCE_CHRIS, 3,
        {0x50012,0x40007,0x80001,0x150001,0xc0012}},
    {RECVX_MERC_STEVE, RECVX_PLAYER_APPEARANCE_STEVE, 8,
        {0x220078,0x9000f,0x80001,0x150001}},
    {RECVX_MERC_WESKER, RECVX_PLAYER_APPEARANCE_WESKER, 2,
        {0x80001,0x1d0001,0x1d0001,0x1d0001}}
};

const RecvxMercKit *recvx_merc_kit(RecvxMercFighter fighter)
{
    for (unsigned i = 0; i < sizeof(kits)/sizeof(kits[0]); ++i)
        if (kits[i].fighter == fighter) return &kits[i];
    return NULL;
}

#include "mercenaries_maps.inc"

RecvxMercStatus recvx_merc_arena_layout(const RecvxMercRoute *route, RecvxRoomRuntimeView *view)
{
    if (!route || route->scenario != RECVX_MERC_ARENA || route->game.phase != RECVX_MERC_LOADING)
        return RECVX_MERC_STALE;
    const RecvxMercArena *arena = recvx_merc_room(route->game.run.map, route->destination);
    if (!arena || !view || !view->resource || view->resource->text_archive_entry != arena->text_entry)
        return RECVX_MERC_REQUIRED;
    if (route->destination != 6050u) return RECVX_MERC_ACCEPTED;
    /* RM6050 scd1 checks FLR0 at the south door to launch story event 9.
     * Do not offer that trigger in the arena. Keep physical floors, walls,
     * sounds, original enemy tasks and all event execution intact. */
    if (!view->collision.counts[2] || !view->collision.records[2]) return RECVX_MERC_REQUIRED;
    RecvxRoomCollisionRecord *trigger = view->collision.records[2];
    if (trigger->type || trigger->floor || trigger->attributes != 1u ||
        !(trigger->flags & 1u)) return RECVX_MERC_INVALID;
    trigger->flags &= 0xfeu;
    return RECVX_MERC_ACCEPTED;
}

/* Stage 6, case 0 only. Keys include the case digit. The two heights of
 * the sorting room are distinct entrances, including on the return trip. */
static const struct {
    unsigned from, atr;
    RecvxMercDoor to;
} doors[] = {
    {6000, 2, {6050,5,56,8}},
    {6050, 7, {6000,2,56,12}},
    {6050, 6, {6060,3,61,6}},
    {6050, 2, {6060,0,61,6}},
    {6060, 1, {6050,6,59,0}},
    {6060, 3, {6050,3,61,0}}
};

static int current(const RecvxMercRoute *route, const RecvxRoomRuntimeView *view)
{
    return route && !route->failure && !route->destination && view &&
        view->actor_graph_owner && route->game.room_generation &&
        route->game.room_generation == view->actor_graph_generation;
}

RecvxMercStatus recvx_merc_route_start(RecvxMercRoute *route,
    const RecvxMercRun *run, RecvxMercScenario scenario, uint32_t standard_item, uint32_t loadout[12])
{
    if (!route || !run || !loadout) return RECVX_MERC_INVALID;
    if (scenario != RECVX_MERC_TRAVEL && scenario != RECVX_MERC_ARENA) return RECVX_MERC_INVALID;
    const RecvxMercArena *arena = recvx_merc_arena(run->map);
    const RecvxMercKit *kit = recvx_merc_kit(run->seats[0].fighter);
    if (!arena || run->player_count != 1 || !kit ||
        (unsigned)run->seats[0].view > RECVX_MERC_FIRST_PERSON) return RECVX_MERC_UNSUPPORTED;
    if (scenario == RECVX_MERC_TRAVEL && (run->map != RECVX_MERC_ANTARCTICA ||
        run->seats[0].fighter != RECVX_MERC_CLAIRE ||
        run->seats[0].view != RECVX_MERC_CLASSIC)) return RECVX_MERC_UNSUPPORTED;
    uint32_t input[12] = {2, standard_item};
    size_t count = 0;
    const uint16_t *types = recvx_ps2_us_inventory_item_types(&count);
    unsigned used = 0;
    if (!types || count != 156u) return RECVX_MERC_REQUIRED;
    for (unsigned i = 0; i < 8; ++i) {
        const uint32_t word = kit->items[i];
        if (!word) break;
        const unsigned item = word >> 16;
        uint16_t maximum = 0;
        if (item >= count || recvx_ps2_us_inventory_item_max((uint16_t)item, &maximum) ||
            (word & 65535u) > (item == 8 ? 1u : (types[item] & 0x200u) ? 999u : maximum)) return RECVX_MERC_REQUIRED;
        used += (types[item] & 0x100u) ? 2u : 1u;
        input[i + 2] = word;
    }
    if (!input[2] || used > 7u) return RECVX_MERC_INVALID;
    uint32_t prepared[12];
    unsigned boundary;
    if (recvx_ps2_us_inventory_sort(input, 12, 0, prepared, &boundary) ||
        prepared[2] != input[2]) return RECVX_MERC_REQUIRED;
    const RecvxMercSink sink = recvx_merc_sink(&route->game);
    const RecvxMercStatus status = sink.begin(sink.context, run);
    if (status != RECVX_MERC_ACCEPTED) return status;
    memcpy(loadout, prepared, sizeof(prepared));
    memset(route->ground, 0, sizeof(route->ground));
    memset(route->survivor, 0, sizeof(route->survivor));
    memset(&route->wave, 0, sizeof(route->wave));
    memset(&route->radio, 0, sizeof(route->radio));
    route->pending_link = 0;
    route->scenario = scenario;
    route->destination = scenario == RECVX_MERC_ARENA ?
        arena->stage * 1000u + arena->room * 10u : 6000u;
    route->position = scenario == RECVX_MERC_ARENA ? arena->position : 0u;
    route->failure = RECVX_MERC_ACCEPTED;
    route->failed_serial = 0;
    return RECVX_MERC_ACCEPTED;
}

static int primary(const RecvxMercArena *arena, const RecvxRoomRuntimeView *view, unsigned index)
{
    if (!arena || index >= arena->enemies) return 0;
    const unsigned record = arena->record + index;
    if (record >= view->enemy_count || record >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        !view->actor_source_valid[record]) return 0;
    const RecvxRoomEntityView *enemy = &view->enemies[record];
    return enemy->id == arena->actor_id && enemy->work_number == record &&
        enemy->model_version == arena->models[index] &&
        recvx_room_actor_graph_link_parent_valid(view, view->actor_source_identity[record],
            view->enemy_pool_slot[record]);
}

RecvxMercStatus recvx_merc_route_arrive(RecvxMercRoute *route, uint64_t run_id,
    unsigned stage, unsigned room, unsigned room_case, unsigned position,
    const RecvxRoomRuntimeView *view)
{
    if (!route || !view || !run_id) return RECVX_MERC_INVALID;
    if (route->failure || run_id != route->game.run.run_id || !route->destination ||
        position != route->position || stage > 9 || room_case || room > 99 ||
        stage * 1000u + 10u * room != route->destination) return RECVX_MERC_STALE;
    if (!view->actor_graph_owner || !view->actor_graph_generation ||
        !view->player_placement.valid || position >= view->state.position_count)
        return RECVX_MERC_REQUIRED;
    RecvxMercGame next = route->game;
    const uint64_t generation = view->actor_graph_generation;
    RecvxMercStatus status = recvx_merc_enter(&next, run_id, route->destination, generation);
    if (status != RECVX_MERC_ACCEPTED) return status;
    const RecvxMercArena *arena = recvx_merc_room(next.run.map, next.room);
    if (!arena && route->scenario == RECVX_MERC_ARENA) return RECVX_MERC_STALE;
    RecvxMercZone zones[RECVX_MERC_ZONE_COUNT] = {0};
    unsigned radio = 0;
    float point[3] = {0};
    unsigned slots[RECVX_MERC_ARENA_CAPACITY];
    for (unsigned i = 0; i < RECVX_MERC_ARENA_CAPACITY; ++i) slots[i] = UINT32_MAX;
    if (arena) {
        if (arena->enemies > RECVX_MERC_ARENA_CAPACITY || !arena->first ||
            arena->first + arena->enemies > 97u) return RECVX_MERC_INVALID;
        for (unsigned i = 0; i < arena->enemies; ++i) {
            const unsigned id = arena->first + i, record = arena->record + i;
            if (next.objects[id].consumed) continue;
            if (!primary(arena, view, i)) return RECVX_MERC_REQUIRED;
            slots[i] = view->enemy_pool_slot[record];
            for (unsigned j = 0; j < i; ++j)
                if (slots[i] == slots[j]) return RECVX_MERC_INVALID;
            status = recvx_merc_bind(&next, run_id, generation, id,
                view->actor_source_identity[record].slot_generation);
            if (status != RECVX_MERC_ACCEPTED) return status;
        }
    }
    if (route->scenario == RECVX_MERC_ARENA) {
        if (!arena || !view->resource || view->resource->text_archive_entry != arena->text_entry ||
            view->player_placement.floor != (int)arena->floor || !view->collision.records[1])
            return RECVX_MERC_REQUIRED;
        merc_room_zones(&next, arena, zones);
        for (unsigned i = 0; i < RECVX_MERC_ZONE_COUNT; ++i) {
            const RecvxMercZone zone = zones[i];
            if (!zone.objective) continue;
            for (unsigned j = 0; j < i; ++j)
                if (zones[j].objective && zones[j].atr == zone.atr) return RECVX_MERC_INVALID;
            if (zone.atr >= view->collision.counts[1]) return RECVX_MERC_REQUIRED;
            const RecvxRoomCollisionRecord *area = &view->collision.records[1][zone.atr];
            if (area->type != zone.type || area->floor != (int)arena->floor || !(area->flags & 1u) ||
                !(area->extent[0] > 0 && area->extent[2] > 0)) return RECVX_MERC_REQUIRED;
            if (recvx_merc_link(next.run.map, next.room, zone.objective)) continue;
            if (zone.objective > RECVX_MERC_EXIT) return RECVX_MERC_INVALID;
            if (next.objects[zone.objective].consumed) continue;
            status = recvx_merc_bind(&next, run_id, generation, zone.objective, generation);
            if (status != RECVX_MERC_ACCEPTED) return status;
        }
        status = merc_radio_bind(&next, arena, view, &radio, point);
        if (status) return status;
    } else {
        const unsigned objective = room == 0 ? RECVX_MERC_FIRST_PILLAR :
            room == 5 ? RECVX_MERC_FIRST_CHEST : RECVX_MERC_EXIT;
        if (!next.objects[objective].consumed) {
            status = recvx_merc_bind(&next, run_id, generation, objective, generation);
            if (status != RECVX_MERC_ACCEPTED) return status;
        }
    }
    route->radio.id = radio;
    route->radio.ticks = 0;
    route->radio.x = point[0];
    route->radio.y = point[1];
    route->radio.z = point[2];
    memcpy(route->zones, zones, sizeof(zones));
    memcpy(route->slots, slots, sizeof(slots));
    route->game = next;
    route->destination = 0;
    return RECVX_MERC_ACCEPTED;
}

RecvxMercStatus recvx_merc_route_door(const RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned atr, RecvxMercDoor *door)
{
    if (!door) return RECVX_MERC_INVALID;
    if (!current(route, view) || route->game.phase != RECVX_MERC_ACTIVE) return RECVX_MERC_STALE;
    if (route->scenario == RECVX_MERC_ARENA) {
        const RecvxMercArena *from = recvx_merc_room(route->game.run.map, route->game.room);
        if (!from || !view->collision.records[1] || atr >= view->collision.counts[1])
            return RECVX_MERC_REQUIRED;
        for (unsigned i = 0; i < RECVX_MERC_ZONE_COUNT; ++i) {
            const RecvxMercZone zone = route->zones[i];
            if (atr != zone.atr) continue;
            const RecvxMercArena *to = recvx_merc_link(route->game.run.map, route->game.room, zone.objective);
            if (!to) continue;
            const RecvxRoomCollisionRecord *area = &view->collision.records[1][atr];
            if (!(area->flags & 1u) || area->type != zone.type || area->floor != (int)from->floor)
                return RECVX_MERC_STALE;
            *door = (RecvxMercDoor){room_key(to), to->position, 255, 0};
            return RECVX_MERC_ACCEPTED;
        }
        return RECVX_MERC_UNSUPPORTED;
    }
    if (route->scenario != RECVX_MERC_TRAVEL) return RECVX_MERC_UNSUPPORTED;
    for (unsigned i = 0; i < sizeof(doors) / sizeof(doors[0]); ++i) {
        if (doors[i].from != route->game.room || doors[i].atr != atr) continue;
        if (!view->collision.records[1] || atr >= view->collision.counts[1])
            return RECVX_MERC_REQUIRED;
        const RecvxRoomCollisionRecord *record = &view->collision.records[1][atr];
        const RecvxMercDoor to = doors[i].to;
        if (record->type || record->parameters[0] != 6 ||
            record->parameters[1] != (to.room - 6000u) / 10u ||
            record->parameters[2] != to.position || record->parameters[3] != to.type ||
            (record->attributes & 0xffffu) != to.attributes) return RECVX_MERC_INVALID;
        if (!(record->flags & 1u)) return RECVX_MERC_REQUIRED;
        *door = to;
        return RECVX_MERC_ACCEPTED;
    }
    return RECVX_MERC_UNSUPPORTED;
}

RecvxMercStatus recvx_merc_route_depart(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned atr)
{
    RecvxMercDoor door = {0};
    const RecvxMercStatus status = recvx_merc_route_door(route, view, atr, &door);
    if (status != RECVX_MERC_ACCEPTED) return status;
    route->destination = door.room;
    route->position = door.position;
    route->game.phase = RECVX_MERC_LOADING;
    return RECVX_MERC_ACCEPTED;
}

#include "mercenaries_supplies.inc"

static RecvxMercStatus submit(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, const RecvxMercStep *step, uint32_t items[12])
{
    uint32_t prepared[12] = {0};
    int pickup = 0;
    for (unsigned i = 0; i < step->event_count; ++i) {
        const RecvxMercEvent *event = &step->events[i];
        if (event->kind == RECVX_MERC_PICKUP_COMMITTED) {
            if (pickup || event->object_id > UINT32_MAX) return RECVX_MERC_INVALID;
            const RecvxMercStatus result = recvx_merc_route_pickup_plan(route,
                (unsigned)event->object_id, items, prepared);
            if (result != RECVX_MERC_ACCEPTED) return result;
            pickup = 1;
        }
        if (event->kind != RECVX_MERC_KILL) continue;
        const RecvxMercArena *arena = recvx_merc_room(route->game.run.map, route->game.room);
        if (!arena || event->object_id < arena->first || event->object_id >= arena->first + arena->enemies)
            return RECVX_MERC_INVALID;
        const unsigned index = (unsigned)event->object_id - arena->first, record = arena->record + index;
        if (!primary(arena, view, index) || view->enemy_pool_slot[record] != route->slots[index] ||
            event->generation != view->actor_source_identity[record].slot_generation)
            return RECVX_MERC_STALE;
    }
    const RecvxMercSink sink = recvx_merc_sink(&route->game);
    const RecvxMercStatus result = sink.step(sink.context, step);
    if (result == RECVX_MERC_ACCEPTED && pickup) memcpy(items, prepared, sizeof(prepared));
    return result;
}

RecvxMercStatus recvx_merc_route_step(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, const RecvxMercStep *step, uint32_t items[12])
{
    if (!step || (step->event_count && !step->events) || step->event_count > RECVX_MERC_ARENA_CAPACITY + 2u)
        return RECVX_MERC_INVALID;
    if (!current(route, view) || step->run_id != route->game.run.run_id ||
        step->room_generation != route->game.room_generation ||
        step->serial != route->game.serial + 1 || !step->serial ||
        (route->game.phase != RECVX_MERC_ACTIVE && route->game.phase != RECVX_MERC_DECIDING))
        return RECVX_MERC_STALE;
    const RecvxMercStatus result = submit(route, view, step, items);
    /* A confirmed simulation step can contain irreversible damage, even
     * if the derived score/bag commit failed. Never replay that scan. */
    if (result != RECVX_MERC_ACCEPTED && step->active_tick == 1 &&
        route->game.phase == RECVX_MERC_ACTIVE) {
        route->failure = result;
        route->failed_serial = step->serial;
    }
    return result;
}

RecvxMercStatus recvx_merc_route_observe(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned objective, int died, uint32_t items[12], int hp)
{
    if (!current(route, view) || route->game.phase != RECVX_MERC_ACTIVE) return RECVX_MERC_STALE;
    const RecvxMercGame *game = &route->game;
    const RecvxMercArena *arena = recvx_merc_room(game->run.map, game->room);
    if (!arena && route->scenario == RECVX_MERC_ARENA) return RECVX_MERC_REQUIRED;
    RecvxMercEvent events[RECVX_MERC_ARENA_CAPACITY + 2] = {0};
    uint64_t order[RECVX_MERC_ARENA_CAPACITY] = {0};
    RecvxMercSupplies supplies = {0};
    unsigned count = 0;
    for (unsigned i = 0; arena && i < arena->enemies; ++i) {
        const unsigned id = arena->first + i, record = arena->record + i;
        const RecvxMercObject *spawn = &game->objects[id];
        if (spawn->consumed || (route->wave.mask & (1u << i))) continue;
        RecvxZombieDeath death = {0};
        if (!primary(arena, view, i) || view->enemy_pool_slot[record] != route->slots[i] ||
            spawn->generation != view->actor_source_identity[record].slot_generation ||
            !recvx_room_actor_graph_enemy_death(view, view->actor_source_identity[record], &death))
            return RECVX_MERC_REQUIRED;
        if (!death.order) continue;
        if (death.weapon && !game->run.scoring_only && !supplies.max_hp) {
            const RecvxMercStatus status = merc_supplies(items, hp < 0 ? 0 : hp, &supplies);
            if (status) return status;
        }
        unsigned at = count++;
        while (at && order[at - 1] > death.order) {
            order[at] = order[at - 1];
            events[at] = events[at - 1];
            --at;
        }
        order[at] = death.order;
        events[at] = (RecvxMercEvent){id, spawn->generation, RECVX_MERC_KILL,
            death.volley ? RECVX_MERC_TRIPLE_BOLT : RECVX_MERC_STANDARD,
            (uint8_t)(death.weapon ? 0 : RECVX_MERC_NO_PLAYER), death.weapon,
            game->run.scoring_only ? NULL : &supplies};
    }
    const unsigned deaths = count;
    if (objective >= RECVX_MERC_FIRST_DROP) {
        uint32_t prepared[12];
        const RecvxMercStatus status = recvx_merc_route_pickup_plan(route, objective, items, prepared);
        if (status == RECVX_MERC_BAG_FULL) objective = 0;
        else if (status) return status;
    }
    if (objective) {
        RecvxMercEventKind kind;
        if (objective >= RECVX_MERC_FIRST_PILLAR && objective < RECVX_MERC_FIRST_CHEST)
            kind = RECVX_MERC_TIME_PILLAR;
        else if (objective >= RECVX_MERC_FIRST_CHEST && objective < RECVX_MERC_FIRST_RESCUE)
            kind = RECVX_MERC_BONUS_CHEST;
        else if (objective >= RECVX_MERC_FIRST_RESCUE && objective < RECVX_MERC_EXIT) {
            if (objective != route->radio.id || route->radio.ticks != RECVX_MERC_RESCUE_TICKS)
                return RECVX_MERC_INVALID;
            kind = RECVX_MERC_RESCUE;
        } else if (objective == RECVX_MERC_EXIT) kind = RECVX_MERC_EXAMINE_EXIT;
        else if (objective >= RECVX_MERC_FIRST_DROP) kind = RECVX_MERC_PICKUP_COMMITTED;
        else return RECVX_MERC_INVALID;
        events[count++] = (RecvxMercEvent){objective, game->room_generation, kind,
            RECVX_MERC_STANDARD, 0, 0, NULL};
    }
    if (died) events[count++] = (RecvxMercEvent){0, game->room_generation,
        RECVX_MERC_PLAYER_DIED, RECVX_MERC_STANDARD, 0, 0, NULL};
    const RecvxMercStep scan = {game->run.run_id, game->serial + 1,
        game->room_generation, events, count, 1};
    const RecvxMercStatus result = recvx_merc_route_step(route, view, &scan, items);
    if (result || !arena) return result;
    for (unsigned i = 0; i < deaths; ++i) {
        const unsigned id = (unsigned)events[i].object_id;
        if (!game->drops[id - 1].kind) continue;
        const unsigned slot = route->slots[id - arena->first];
        route->ground[id - 1].x = view->enemy_state[slot].position[0];
        route->ground[id - 1].z = view->enemy_state[slot].position[2];
        route->ground[id - 1].floor = view->actor_state[slot].floor;
    }
    return result;
}

void recvx_merc_route_retire(RecvxMercRoute *route, uint64_t run_id)
{
    if (!route || run_id != route->game.run.run_id) return;
    const RecvxMercSink sink = recvx_merc_sink(&route->game);
    sink.retire(sink.context, run_id);
    route->destination = route->position = route->pending_link = 0;
    memset(route->survivor, 0, sizeof(route->survivor));
    memset(&route->wave, 0, sizeof(route->wave));
    memset(&route->radio, 0, sizeof(route->radio));
    route->failure = RECVX_MERC_ACCEPTED;
    route->failed_serial = 0;
}
