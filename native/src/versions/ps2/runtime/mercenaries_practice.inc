/* Included by monitor.c. Title owns a fresh session. Console practice
 * borrows the live player and never installs the prepared inventory. */
/* The game owns the seat once the opening loadout has been accepted. */
static RecvxMercMap merc_map;
static RecvxMercSeat merc_seat;
static uint64_t merc_replay_seed;
static int merc_replay;

void recvx_monitor_select_merc(void)
{
    merc_title_session = 1;
    merc_replay = 0;
    merc_map = RECVX_MERC_ANTARCTICA;
    merc_seat = (RecvxMercSeat){RECVX_MERC_CLAIRE, RECVX_MERC_CLASSIC};
}

int recvx_monitor_merc_select(RecvxMercMap map, RecvxMercSeat seat)
{
    const RecvxMercKit *kit = recvx_merc_kit(seat.fighter);
    if (!merc_title_session || merc_route.game.phase != RECVX_MERC_IDLE ||
        !recvx_merc_arena(map) || !kit ||
        (unsigned)seat.view > RECVX_MERC_FIRST_PERSON) return 0;
    merc_replay = 0;
    merc_map = map;
    merc_seat = seat;
    recvx_monitor_set_player_appearance(kit->appearance);
    return 1;
}

int recvx_monitor_merc_replay(RecvxMercMap map, RecvxMercSeat seat, uint64_t seed)
{
    if (!recvx_monitor_merc_select(map, seat)) return 0;
    merc_replay = 1;
    merc_replay_seed = seed;
    return 1;
}

RecvxMercMap recvx_monitor_merc_map(void)
{
    return merc_route.game.phase == RECVX_MERC_IDLE ? merc_map : merc_route.game.run.map;
}
static RecvxMercSeat merc_selection(void)
{
    return merc_route.game.phase == RECVX_MERC_IDLE ? merc_seat : merc_route.game.run.seats[0];
}
RecvxMercFighter recvx_monitor_merc_fighter(void) { return merc_selection().fighter; }
RecvxMercView recvx_monitor_merc_view(void) { return merc_selection().view; }
static const RecvxMercArena *merc_arena(void)
{
    const RecvxMercGame *game = &merc_route.game;
    if (game->phase == RECVX_MERC_IDLE) return recvx_merc_arena(merc_map);
    return recvx_merc_room(game->run.map, merc_route.destination ? merc_route.destination : game->room);
}
static int merc_eye(void)
{
    return merc_title_session && recvx_monitor_merc_view() == RECVX_MERC_FIRST_PERSON;
}
int recvx_monitor_merc_session(void) { return merc_title_session; }

int recvx_monitor_merc_finished(void)
{
    return merc_title_session && (merc_route.failure ||
        merc_route.game.phase == RECVX_MERC_EXTRACTED ||
        merc_route.game.phase == RECVX_MERC_TIMEOUT ||
        merc_route.game.phase == RECVX_MERC_DEAD ||
        (room_resource_generation && recvx_monitor_gameover_draw()));
}

static RecvxMercStatus merc_solo_start(uint32_t plan[12])
{
    RecvxMercRun run = {merc_route.game.run.run_id + 1, 0, RECVX_MERC_RULES_V1,
        RECVX_MERC_ANTARCTICA, 1, {{RECVX_MERC_CLAIRE, RECVX_MERC_CLASSIC}}, 1};
    if (merc_title_session) {
        run.scoring_only = 0;
        run.seed = merc_replay ? merc_replay_seed :
            ((uint64_t)time(NULL) << 32) ^ (uint32_t)sys->eor_ct ^ run.run_id;
        run.map = merc_map;
        run.seats[0] = merc_seat;
    }
    return recvx_merc_route_start(&merc_route, &run,
        merc_title_session ? RECVX_MERC_ARENA : RECVX_MERC_TRAVEL,
        sys->itm[16u * (unsigned char)sys->ply_id + 1u], plan);
}

static int merc_player_matches(void)
{
    if (merc_title_session) {
        const RecvxMercSeat seat = merc_selection();
        const RecvxMercKit *kit = recvx_merc_kit(seat.fighter);
        return kit && player_appearance == kit->appearance &&
            (unsigned char)sys->ply_id == recvx_player_appearance_profile(kit->appearance, 0u) &&
            sys->costume == recvx_player_appearance_costume(kit->appearance, 0) &&
            shoulder_enabled == (seat.view == RECVX_MERC_MODERN);
    }
    if (shoulder_enabled) return 0;
    return sys->ply_id == 0 && monitor_player_profile() == 0 &&
        !recvx_player_appearance_overlay(player_appearance) && !monitor_player_costume(player_appearance);
}

/* Only Monitor case 5, after AllItemInit and before the weapon read.
 * AllItemInit leaves pip on Steve. Rebind it before any live consumer. */
static int merc_title_loadout(void)
{
    uint32_t plan[12];
    const RecvxMercArena *arena = merc_arena();
    if (!arena || sys->gm_mode || (unsigned)sys->stg_no != arena->stage || (unsigned)sys->rom_no != arena->room ||
        sys->rcase || (unsigned)sys->pos_no != arena->position || !merc_player_matches()) return 0;
    const RecvxMercStatus status = merc_solo_start(plan);
    if (status) {
        fprintf(stderr,"boundary=merc.entry.loadout caller=bhSysCallMonitor.case5 result=%d\n",(int)status);
        return 0;
    }
    const unsigned player = (unsigned char)sys->ply_id;
    const RecvxMercKit *kit = recvx_merc_kit(recvx_monitor_merc_fighter());
    inventory_work.pip = &sys->itm[player * 16u];
    memcpy(inventory_work.pip, plan, sizeof(plan));
    player_weapon = (char)kit->weapon;
    sys->ply_wno[player] = player_weapon;
    fprintf(stderr,"merc.kit run=%llu fighter=%u player=%u costume=%d slot=%u item=%u weapon=%u seed=%llu\n",
        (unsigned long long)merc_route.game.run.run_id, (unsigned)kit->fighter, player,
        sys->costume, plan[0], plan[plan[0]] >> 16, kit->weapon, (unsigned long long)merc_route.game.run.seed);
    return 1;
}

static int merc_practice_control(void)
{
    return monitor_travel_live() && (merc_title_session || monitor_travel_practice) && sys->gm_mode != 3 &&
        merc_player_matches() && (merc_eye() || !(sys->gm_flg & 0x40u)) &&
        !inventory_active && !item_box_resume.active && !typewriter_active &&
        !door_room_load_pending && !room_runtime.event_camera_active &&
        player_initialized && player_actor.mode[0] == 1u && !player_actor.mode[1] &&
        player_gameplay_input_active() && recvx_player_control_gate(sys->sp_flg, player_stflg) &&
        monitor_teleport.state != 2u && monitor_teleport.state != 3u;
}

static RecvxMercStatus merc_practice_arrive(void)
{
    const unsigned entry = room_view.text_archive_entry;
    if (merc_title_session) {
        if (!merc_arena() || entry != merc_arena()->text_entry) return RECVX_MERC_STALE;
    } else if ((event_runtime.room_number == 0 && entry != 113u) ||
        (event_runtime.room_number == 5 && entry != 118u) ||
        (event_runtime.room_number == 6 && entry != 120u)) return RECVX_MERC_STALE;
    return recvx_merc_route_arrive(&merc_route, merc_route.game.run.run_id,
        event_runtime.stage, event_runtime.room_number, event_runtime.room_case,
        event_runtime.position_number, &room_runtime);
}

static const RecvxRoomCollisionRecord *merc_arena_area(const RecvxMercZone *zone)
{
    if (!zone->objective || merc_route.scenario != RECVX_MERC_ARENA || merc_route.game.room_generation != room_resource_generation ||
        room_runtime.actor_graph_generation != room_resource_generation ||
        !room_runtime.collision.records[1] || zone->atr >= room_runtime.collision.counts[1]) return NULL;
    const RecvxRoomCollisionRecord *area = &room_runtime.collision.records[1][zone->atr];
    return (area->flags & 1u) && area->type == zone->type &&
        area->floor == (int)merc_arena()->floor ? area : NULL;
}

static int merc_direction(unsigned id)
{
    return id == RECVX_MERC_FORWARD || id == RECVX_MERC_BACK;
}

static int merc_available(unsigned id)
{
    const RecvxMercGame *game = &merc_route.game;
    if (!id || merc_pending) return 0;
    if (merc_direction(id)) return merc_title_session &&
        sys->door_demo_mode != 1u && !(sys->cb_flg & 1u) &&
        recvx_merc_link(game->run.map, game->room, id) != NULL;
    if (id >= RECVX_MERC_FIRST_DROP) {
        uint32_t prepared[12];
        return recvx_merc_route_pickup_plan(&merc_route, id, inventory_work.pip, prepared) ==
            RECVX_MERC_ACCEPTED;
    }
    if (id >= RECVX_MERC_FIRST_RESCUE && id < RECVX_MERC_EXIT)
        return id == merc_route.radio.id && recvx_merc_rescue_available(game, id);
    if (id > RECVX_MERC_EXIT || game->objects[id].consumed) return 0;
    if (id >= RECVX_MERC_FIRST_PILLAR && id < RECVX_MERC_FIRST_CHEST)
        return game->score.remaining < 300u * RECVX_MERC_TICKS_PER_SECOND;
    if (id >= RECVX_MERC_FIRST_CHEST && id < RECVX_MERC_FIRST_RESCUE)
        return !game->score.chest_ticks;
    return id == RECVX_MERC_EXIT;
}

/* Rescue uses a radio contact at an authored ground position. Keep the
 * distance check pure: HUD reads never enter the actor collision owner. */
static int merc_radio_near(void)
{
    const RecvxMercGame *game = &merc_route.game;
    const unsigned id = merc_route.radio.id;
    if (!recvx_merc_rescue_available(game, id) || !game->room_generation ||
        game->room_generation != room_resource_generation ||
        game->objects[id].generation != game->room_generation ||
        game->objects[id].room != game->room || (int)merc_arena()->floor != player_actor.floor)
        return 0;
    const float *pos = room_runtime.player_state.position;
    const float dx = merc_route.radio.x - pos[0], dz = merc_route.radio.z - pos[2];
    return dx * dx + dz * dz <= 15.0f * 15.0f && fabsf(merc_route.radio.y - pos[1]) < 5.0f;
}

/* Use the original examine reach and resolve overlaps by nearest usable point. */
static unsigned merc_practice_near(void)
{
    if (merc_title_session) {
        const RecvxMercArena *arena = merc_arena();
        const float *pos = room_runtime.player_state.position;
        float best = 4.5f * 4.5f;
        unsigned selected = 0, full = 0;
        for (unsigned i = 0; i < RECVX_MERC_ZONE_COUNT; ++i) {
            const RecvxMercZone *zone = &merc_route.zones[i];
            const RecvxRoomCollisionRecord *area = merc_arena_area(zone);
            if (!area || area->floor != player_actor.floor || !merc_available(zone->objective)) continue;
            float x = pos[0] - area->position[0], z = pos[2] - area->position[2];
            if (x > 0) x = x > area->extent[0] ? x - area->extent[0] : 0;
            if (z > 0) z = z > area->extent[2] ? z - area->extent[2] : 0;
            const float distance = x * x + z * z;
            if (distance > best) continue;
            best = distance;
            selected = zone->objective;
        }
        for (unsigned i = 0; i < arena->enemies; ++i) {
            const unsigned index = arena->first + i - 1;
            if (merc_route.game.drops[index].ticks <= 1u ||
                merc_route.ground[index].floor != player_actor.floor) continue;
            const float x = pos[0] - merc_route.ground[index].x;
            const float z = pos[2] - merc_route.ground[index].z;
            const float distance = x * x + z * z;
            if (distance > best) continue;
            const unsigned id = RECVX_MERC_FIRST_DROP + index;
            uint32_t prepared[12];
            const RecvxMercStatus status = recvx_merc_route_pickup_plan(&merc_route, id,
                inventory_work.pip, prepared);
            if (status == RECVX_MERC_BAG_FULL) { full = id; continue; }
            if (status) continue;
            best = distance;
            selected = id;
        }
        if (!selected && merc_radio_near()) return merc_route.radio.id;
        return selected ? selected : full;
    }
    const unsigned room = merc_route.game.room;
    const unsigned atr = room == 6000 ? 4u : room == 6050 ? 22u : 12u;
    if (room_runtime.actor_graph_generation != merc_route.game.room_generation ||
        !room_runtime.collision.records[1] || atr >= room_runtime.collision.counts[1]) return 0;
    const RecvxRoomCollisionRecord *area = &room_runtime.collision.records[1][atr];
    const float *position = room_runtime.player_state.position;
    if (area->type != 3 || area->floor != player_actor.floor ||
        !(position[0] >= area->position[0] && position[0] <= area->position[0] + area->extent[0] &&
          position[2] >= area->position[2] && position[2] <= area->position[2] + area->extent[2])) return 0;
    return room == 6000 ? RECVX_MERC_FIRST_PILLAR :
        room == 6050 ? RECVX_MERC_FIRST_CHEST : RECVX_MERC_EXIT;
}

static unsigned merc_title_candidate(void)
{
    if (merc_route.failure || merc_route.game.phase != RECVX_MERC_ACTIVE ||
        local_controls_blocked || (player_stflg & 0x10080u) ||
        (sys->player_flags & 0x4000004u) || (sys->cb_flg & 0x4017u) ||
        !merc_practice_control()) return 0;
    return merc_practice_near();
}

static unsigned merc_title_examine(void)
{
    const unsigned id = merc_title_candidate();
    return merc_available(id) ? id : 0;
}

static void merc_practice_fail(RecvxMercStatus status)
{
    merc_route.failure = status;
    merc_route.failed_serial = merc_route.game.serial + 1;
    fprintf(stderr,"boundary=merc.practice.scan caller=%s run=%llu serial=%llu "
        "room=%d/%d/%d generation=%llu frame=%d result=%d\n",
        door_room_load_pending ? "bhStartDoorDemo" : "bhSysCallGame",
        (unsigned long long)merc_route.game.run.run_id,(unsigned long long)merc_route.failed_serial,
        sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
        sys->eor_ct,(int)status);
}

static void merc_decide(int extract)
{
    const RecvxMercGame *game = &merc_route.game;
    const RecvxMercEvent vote = {game->vote, game->room_generation,
        extract ? RECVX_MERC_VOTE_EXTRACT : RECVX_MERC_VOTE_CONTINUE, RECVX_MERC_STANDARD, 0, 0, NULL};
    const RecvxMercStep decision = {game->run.run_id, game->serial + 1,
        game->room_generation, &vote, 1, 0};
    const RecvxMercStatus status = recvx_merc_route_step(&merc_route, &room_runtime, &decision, NULL);
    if (status) merc_practice_fail(status);
}

int recvx_monitor_merc_preview(uint64_t *total)
{
    const RecvxMercGame *game = &merc_route.game;
    if (!total || !merc_title_session || merc_route.failure || game->phase != RECVX_MERC_DECIDING)
        return 0;
    *total = recvx_merc_preview(game).total;
    return 1;
}

void recvx_monitor_merc_vote(int extract)
{
    if (merc_title_session && !merc_route.failure && merc_route.game.phase == RECVX_MERC_DECIDING)
        merc_decide(extract);
}

/* Store only health across allocations. Zero is alive until the source
 * commits a negative HP death. Pending hits must resolve in this room. */
static RecvxMercStatus merc_survivors(const RecvxMercArena *arena, int *busy)
{
    const RecvxMercGame *game = &merc_route.game;
    uint16_t health[RECVX_MERC_ARENA_CAPACITY] = {0};
    *busy = 0;
    for (unsigned i = 0; i < arena->enemies; ++i) {
        if (game->objects[arena->first + i].consumed || (merc_route.wave.mask & (1u << i))) continue;
        const BH_PWORK *actor = merc_target_work(arena, i);
        if (!actor) return RECVX_MERC_STALE;
        if ((actor->flg & 4u) || actor->hp < 0) {
            *busy = 1;
            return RECVX_MERC_ACCEPTED;
        }
        if (actor->hp > UINT16_MAX) return RECVX_MERC_INVALID;
        health[i] = (uint16_t)actor->hp;
    }
    for (unsigned i = 0; i < arena->enemies; ++i) {
        const unsigned id = arena->first + i;
        if (game->objects[id].consumed || (merc_route.wave.mask & (1u << i))) continue;
        merc_route.survivor[id - 1].hp = health[i];
        merc_route.survivor[id - 1].saved = 1;
    }
    return RECVX_MERC_ACCEPTED;
}

static RecvxMercStatus merc_request_link(unsigned direction, int retry)
{
    const RecvxMercGame *game = &merc_route.game;
    const RecvxMercArena *from = merc_arena();
    const RecvxMercArena *to = recvx_merc_link(game->run.map, game->room, direction);
    if (!from || !to) return RECVX_MERC_STALE;
    unsigned i = 0;
    while (i < RECVX_MERC_ZONE_COUNT && merc_route.zones[i].objective != direction) ++i;
    if (i == RECVX_MERC_ZONE_COUNT) return RECVX_MERC_INVALID;
    const unsigned atr = merc_route.zones[i].atr;
    RecvxMercDoor door = {0};
    const RecvxMercStatus status = recvx_merc_route_door(&merc_route, &room_runtime, atr, &door);
    if (status) return status;
    int busy = 0;
    const RecvxMercStatus saved = merc_survivors(from, &busy);
    if (saved) return saved;
    if (busy) {
        merc_route.pending_link = direction;
        if (!retry) fprintf(stderr,"merc.door.wait run=%llu room=%u serial=%llu reason=damage\n",
            (unsigned long long)game->run.run_id, game->room, (unsigned long long)game->serial);
        return RECVX_MERC_ACCEPTED;
    }
    const int index = recvx_room_directory_find(to->stage, to->room, 0u);
    const RecvxRoomRoute *route = index < 0 ? NULL : recvx_room_route((unsigned)index);
    if (!route || (unsigned)index + 1u != to->text_entry || door.position >= route->positions)
        return RECVX_MERC_REQUIRED;
    char error[160] = {0};
    if (!monitor_destination_preflight(to->stage, to->room, 0, door.position, 1, error, sizeof(error))) {
        fprintf(stderr,"boundary=merc.door.preflight from=%u atr=%u to=%u pos=%u error=%s\n",
            game->room, atr, door.room, door.position, error);
        return RECVX_MERC_REQUIRED;
    }
    monitor_travel_publish(to->stage, to->room, 0, door.position, route);
    merc_door_index = atr;
    fprintf(stderr,"merc.door.request run=%llu generation=%llu from=%u atr=%u to=%u pos=%u sound_case=%d\n",
        (unsigned long long)game->run.run_id, (unsigned long long)game->room_generation,
        game->room, atr, door.room, door.position, route->sound_case);
    return RECVX_MERC_ACCEPTED;
}

/* Only completed, controllable scans advance a hold. The initiating press
 * comes through the same Pad edge as every other action. The line query
 * borrows the source wall set and restores the original collision scratch. */
static RecvxMercStatus merc_radio_step(unsigned passes, unsigned *objective)
{
    const unsigned id = merc_route.radio.id;
    const int start = id && *objective == id;
    if (start) *objective = 0;
    if (!start && !merc_route.radio.ticks) return RECVX_MERC_ACCEPTED;
    if (*objective || !(passes & PLAYER_PASS_BASIC) || (passes & (PLAYER_PASS_SCRIPT | PLAYER_PASS_DEATH)) ||
        (sys->pad_on & 0x210u) != 0x200u || !merc_radio_near() || merc_title_candidate() != id ||
        (merc_route.radio.ticks && player_hp < merc_route.radio.hp)) {
        merc_route.radio.ticks = 0;
        return RECVX_MERC_ACCEPTED;
    }
    if (!room_actor_graph_active || room_actor_graph_active != room_runtime.actor_graph_owner ||
        room_actor_graph_active->source.room_generation != room_resource_generation) return RECVX_MERC_STALE;
    const float *pos = room_runtime.player_state.position;
    const float from[3] = {pos[0], pos[1] + 12.5f, pos[2]};
    const float delta[3] = {merc_route.radio.x - pos[0], merc_route.radio.y - pos[1], merc_route.radio.z - pos[2]};
    if (delta[0]*delta[0] + delta[1]*delta[1] + delta[2]*delta[2] > 0.000001f) {
        float fraction = 0.0f;
        const int rc = recvx_actor_shoulder_wall(&room_actor_graph_active->source, from, delta, &fraction);
        if (rc) return rc == RECVX_ACTOR_SOURCE_INVALID ? RECVX_MERC_INVALID : RECVX_MERC_REQUIRED;
        if (fraction < 1.0f) {
            merc_route.radio.ticks = 0;
            return RECVX_MERC_ACCEPTED;
        }
    }
    merc_route.radio.hp = player_hp;
    if (++merc_route.radio.ticks == RECVX_MERC_RESCUE_TICKS) *objective = id;
    return RECVX_MERC_ACCEPTED;
}

static int merc_wave_due(void)
{
    if (!merc_route.wave.mask || merc_route.wave.age < 3u * RECVX_MERC_TICKS_PER_SECOND) return 0;
    const RecvxMercGame *game = &merc_route.game;
    const RecvxMercArena *arena = merc_arena();
    unsigned active = 0;
    for (unsigned i = 0; i < arena->enemies; ++i)
        if (!(merc_route.wave.mask & (1u << i)) && !game->objects[arena->first + i].consumed) ++active;
    return active <= 1u;
}

static void merc_wave_step(void)
{
    if (merc_route.wave.age < 3u * RECVX_MERC_TICKS_PER_SECOND) ++merc_route.wave.age;
    if (!merc_wave_due()) return;
    const RecvxMercArena *arena = merc_arena();
    const int clear = merc_wave_clear(arena);
    if (clear < 0) { merc_practice_fail(RECVX_MERC_STALE); return; }
    if (!clear) merc_route.wave.warning = 0;
    else if (merc_route.wave.warning < RECVX_MERC_TICKS_PER_SECOND) ++merc_route.wave.warning;
}

static void merc_practice_complete(unsigned passes)
{
    RecvxMercGame *game = &merc_route.game;
    if (merc_route.failure || (game->phase != RECVX_MERC_ACTIVE && game->phase != RECVX_MERC_LOADING))
        return;
    /* A damage wait is a single uncommitted press. Drop it on any
     * interruption, and renew it only from a live scan at the same door. */
    const unsigned waiting = merc_route.pending_link;
    merc_route.pending_link = 0;
    if ((!merc_title_session && !monitor_travel_practice) || !merc_player_matches() ||
        sys->gm_mode == 3 || title_return_owner.active || retry_loading ||
        (!merc_title_session && (sys->gm_flg & 0x40u))) {
        merc_practice_fail(RECVX_MERC_UNSUPPORTED);
        return;
    }
    /* Scripted eye cameras still pause third-person runs. */
    if (merc_title_session && !merc_eye() && (sys->gm_flg & 0x40u) && !(passes & PLAYER_PASS_DEATH)) return;
    if (game->phase == RECVX_MERC_LOADING) {
        merc_pending = 0;
        if (room_resource_generation == game->room_generation || monitor_phase != 9u) return;
        /* Wait for playable control on every entry, including an immediate return. */
        if (merc_title_session && !(passes & PLAYER_PASS_DEATH) &&
            (!merc_practice_control() || (sys->cb_flg & 1u))) return;
        const RecvxMercStatus arrival = merc_practice_arrive();
        if (arrival) { merc_practice_fail(arrival); return; }
        if (merc_title_session) {
            fprintf(stderr,"merc.arena.ready run=%llu generation=%llu pos=%u floor=%d weapon=%u ticks=%u "
                "map=%u room=%u fighter=%u view=%u targets=%u T=%u R=%u\n",
                (unsigned long long)game->run.run_id,(unsigned long long)game->room_generation,
                (unsigned)event_runtime.position_number,(int)player_actor.floor,(unsigned)player_weapon,
                game->score.remaining,(unsigned)game->run.map,game->room,
                (unsigned)game->run.seats[0].fighter,(unsigned)game->run.seats[0].view,merc_arena()->enemies,
                recvx_merc_pillar_layout(&game->run) + 1u, recvx_merc_rescue_layout(&game->run) + 1u);
            for (unsigned i = 0; i < merc_arena()->enemies; ++i) {
                const unsigned id = merc_arena()->first + i;
                if (game->objects[id].consumed) continue;
                const float *xyz = room_runtime.enemy_state[merc_route.slots[i]].position;
                fprintf(stderr,"merc.arena.enemy record=%u slot=%u generation=%llu xyz=%.2f/%.2f/%.2f\n",
                    merc_arena()->record + i,merc_route.slots[i],(unsigned long long)game->objects[id].generation,xyz[0],xyz[1],xyz[2]);
            }
        }
    }
    if (game->room_generation != room_resource_generation ||
        game->room_generation != room_runtime.actor_graph_generation) {
        merc_practice_fail(RECVX_MERC_STALE);
        return;
    }
    const int died = (passes & PLAYER_PASS_DEATH) != 0;
    if (!(sys->cb_flg & 1u)) merc_door_index = UINT32_MAX;
    const int door = merc_door_index != UINT32_MAX;
    if (merc_title_session && (died || door || !(passes & PLAYER_PASS_BASIC) ||
        (sys->pad_on & 0x210u) != 0x200u || (merc_route.radio.ticks && player_hp < merc_route.radio.hp)))
        merc_route.radio.ticks = 0;
    if (merc_title_session && door && !died) return;
    if (!died && (shoulder_item_transition() || item_box_resume.active ||
        room_runtime.event_camera_active || !(passes & (PLAYER_PASS_BASIC | PLAYER_PASS_STAIR |
        PLAYER_PASS_NON_ACTION)))) return;
    unsigned objective = merc_pending;
    merc_pending = 0;
    if (objective && (door || died || objective != merc_practice_near())) objective = 0;
    if (waiting && !objective && !died && !door && (passes & PLAYER_PASS_BASIC) &&
        !(passes & PLAYER_PASS_SCRIPT) && !(sys->pad_on & 0x10u) && merc_title_candidate() == waiting)
        objective = waiting;
    if (merc_title_session) {
        const unsigned player = (unsigned char)sys->ply_id;
        if (player >= 4u || inventory_work.pip != sys->itm + 16u * player) {
            merc_practice_fail(RECVX_MERC_STALE);
            return;
        }
        const RecvxMercStatus radio_status = merc_radio_step(passes, &objective);
        if (radio_status) { merc_practice_fail(radio_status); return; }
    }
    const unsigned previous_kills = game->score.kills;
    const int link = merc_title_session && merc_direction(objective);
    RecvxMercStatus status = recvx_merc_route_observe(&merc_route, &room_runtime,
        link ? 0 : objective, died, inventory_work.pip, player_hp);
    if (status) { merc_practice_fail(status); return; }
    if (merc_title_session && objective && objective == merc_route.radio.id) {
        merc_route.radio.ticks = 0;
        fprintf(stderr,"merc.rescue run=%llu serial=%llu room=%u id=%u contact=%u rescues=%u ticks=%u\n",
            (unsigned long long)game->run.run_id, (unsigned long long)game->serial, game->room, objective,
            (unsigned)recvx_merc_contact(&game->run, objective - RECVX_MERC_FIRST_RESCUE),
            game->score.rescues, game->score.remaining);
    }
    if (game->phase == RECVX_MERC_DECIDING && !merc_title_session) merc_decide(1);
    /* The player polls after Game has retired the old draw view. Check
     * publication and the sound owner only here, after a completed scan.
     * Neither HUD reads nor the Pad pass may advance a bank receipt. */
    if (link && game->phase == RECVX_MERC_ACTIVE && merc_practice_control() &&
        !monitor_travel_blocked()) {
        status = merc_request_link(objective, waiting == objective);
        if (status) { merc_practice_fail(status); return; }
    }
    if (merc_title_session && game->phase == RECVX_MERC_ACTIVE &&
        merc_route.wave.mask && merc_door_index == UINT32_MAX) merc_wave_step();
    if (merc_title_session && (objective || previous_kills != game->score.kills ||
        game->phase != RECVX_MERC_ACTIVE || game->serial == 31u))
        fprintf(stderr,"merc.arena.score run=%llu serial=%llu ticks=%u kills=%u objective=%u total=%llu phase=%d\n",
            (unsigned long long)game->run.run_id,(unsigned long long)game->serial,game->score.remaining,
            game->score.kills,objective,(unsigned long long)game->score.total,(int)game->phase);
}

/* An ATR press can still hit a locked door. Commit only after the
 * source case-0 publication, while the departing graph is still live. */
static void merc_practice_depart(void)
{
    if (merc_route.game.phase != RECVX_MERC_ACTIVE || merc_route.failure) return;
    merc_pending = 0;
    if (merc_door_index == UINT32_MAX) {
        merc_practice_fail(RECVX_MERC_UNSUPPORTED);
        return;
    }
    {
        RecvxMercStatus status;
        RecvxMercDoor target = {0};
        status = recvx_merc_route_door(&merc_route, &room_runtime, merc_door_index, &target);
        if (!status && (1000u * (unsigned)sys->door_stage + 10u * (unsigned)sys->door_room != target.room ||
            (unsigned)sys->door_position != target.position || (unsigned)(uint8_t)sys->door_type != target.type ||
            (unsigned)sys->door_attributes != target.attributes)) status = RECVX_MERC_STALE;
        if (!status) status = recvx_merc_route_depart(&merc_route, &room_runtime, merc_door_index);
        if (status) merc_practice_fail(status);
    }
    merc_door_index = UINT32_MAX;
}

static RecvxMercHint merc_practice_hint(void)
{
    if (merc_route.failure) return RECVX_MERC_HINT_STOPPED;
    switch (merc_route.game.phase) {
    case RECVX_MERC_IDLE: return RECVX_MERC_HINT_UNKNOWN;
    case RECVX_MERC_LOADING: return merc_route.game.room_generation ? RECVX_MERC_HINT_DOOR : RECVX_MERC_HINT_READY;
    case RECVX_MERC_ACTIVE: return RECVX_MERC_HINT_ACTIVE;
    case RECVX_MERC_DECIDING: return RECVX_MERC_HINT_EXIT;
    case RECVX_MERC_EXTRACTED: return RECVX_MERC_HINT_EXTRACTED;
    case RECVX_MERC_TIMEOUT: return RECVX_MERC_HINT_TIMEOUT;
    case RECVX_MERC_DEAD: return RECVX_MERC_HINT_DEAD;
    }
    return RECVX_MERC_HINT_UNKNOWN;
}

/* Preserve the command line's ASCII status protocol. */
static const char *merc_practice_phase(void)
{
    if (!merc_route.failure && merc_route.game.phase == RECVX_MERC_IDLE) return "idle";
    switch (merc_practice_hint()) {
    case RECVX_MERC_HINT_STOPPED: return "stopped";
    case RECVX_MERC_HINT_DOOR: return "door";
    case RECVX_MERC_HINT_READY: return "ready";
    case RECVX_MERC_HINT_ACTIVE: return "active";
    case RECVX_MERC_HINT_EXIT: return "exit";
    case RECVX_MERC_HINT_EXTRACTED: return "extracted";
    case RECVX_MERC_HINT_TIMEOUT: return "timeout";
    case RECVX_MERC_HINT_DEAD: return "dead";
    default: return "unknown";
    }
}

static unsigned merc_room_left(const RecvxMercGame *game)
{
    unsigned left = 0;
    const RecvxMercArena *arena = merc_arena();
    for (unsigned i = 0; i < arena->enemies; ++i)
        if (!game->objects[arena->first + i].consumed) ++left;
    return left;
}

/* Snapshot only published, same-generation actors. No borrowed addresses
 * cross the simulation / final-backbuffer boundary. */
static void merc_arena_markers(RecvxMercHud *out)
{
    const RecvxMercGame *game = &merc_route.game;
    if (!merc_title_session || merc_route.failure || game->phase != RECVX_MERC_ACTIVE ||
        !recvx_monitor_room_ready() || !game->room_generation || game->room_generation != room_resource_generation ||
        room_runtime.actor_graph_generation != game->room_generation || title_return_owner.active) return;
    const float *pos = room_runtime.player_state.position;
    out->player = (RecvxMercMarker){pos[0], pos[2], 1};
    out->yaw = room_runtime.player_state.angles[1];
    if (recvx_merc_rescue_available(game, merc_route.radio.id)) {
        out->rescue = (RecvxMercMarker){merc_route.radio.x, merc_route.radio.z, 1};
        out->contact = recvx_merc_contact(&game->run, merc_route.radio.id - RECVX_MERC_FIRST_RESCUE);
        out->rescue_ticks = merc_route.radio.ticks;
    }
    const RecvxMercArena *arena = merc_arena();
    for (unsigned i = 0; i < arena->enemies; ++i) {
        const unsigned id = arena->first + i, record = arena->record + i;
        const RecvxMercDrop *drop = &game->drops[id - 1];
        if (drop->ticks > 1u && merc_route.ground[id - 1].floor == player_actor.floor)
            out->drops[i] = (RecvxMercMarker){merc_route.ground[id - 1].x,
                merc_route.ground[id - 1].z, drop->kind == RECVX_MERC_GREEN_HERB ? 2 : 1};
        const unsigned slot = merc_route.slots[i];
        if (game->objects[id].consumed || slot >= room_runtime.enemy_pool_count ||
            slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES || !room_runtime.actor_source_valid[record] ||
            room_runtime.actor_source_identity[record].room_generation != game->room_generation ||
            room_runtime.actor_source_identity[record].slot != slot ||
            room_runtime.actor_source_identity[record].slot_generation != game->objects[id].generation) continue;
        const float *enemy = room_runtime.enemy_state[slot].position;
        const int reserve = (merc_route.wave.mask & (1u << i)) != 0;
        if (reserve && !merc_wave_due()) continue;
        out->enemies[i] = (RecvxMercMarker){enemy[0], enemy[2], reserve ? 2 : 1};
    }
    for (unsigned i = 0; i < RECVX_MERC_ZONE_COUNT; ++i) {
        const RecvxMercZone *zone = &merc_route.zones[i];
        const RecvxRoomCollisionRecord *area = merc_arena_area(zone);
        if (!area) continue;
        RecvxMercMarker *marker;
        if (zone->objective == RECVX_MERC_FORWARD) marker = &out->forward;
        else if (zone->objective == RECVX_MERC_BACK) marker = &out->back;
        else {
            if (zone->objective > RECVX_MERC_EXIT || game->objects[zone->objective].consumed) continue;
            marker = zone->objective == RECVX_MERC_EXIT ? &out->exit_point :
                zone->objective >= RECVX_MERC_FIRST_CHEST ? &out->chest : &out->pillar;
        }
        *marker = (RecvxMercMarker){area->position[0] + area->extent[0] * 0.5f,
            area->position[2] + area->extent[2] * 0.5f, 1};
    }
}

int recvx_monitor_merc_snapshot(RecvxMercHud *out)
{
    const RecvxMercGame *game = &merc_route.game;
    if (!out || game->phase == RECVX_MERC_IDLE) return 0;
    const RecvxMercScore *score = &game->score;
    const unsigned seconds = (score->remaining + 29u) / 30u;
    RecvxMercHint hint = merc_practice_hint();
    unsigned candidate = 0;
    const unsigned left = merc_title_session && !merc_route.failure && game->phase == RECVX_MERC_ACTIVE ?
        merc_room_left(game) : 0;
    if (merc_title_session && room_resource_generation && recvx_monitor_gameover_draw())
        hint = RECVX_MERC_HINT_DEAD;
    else if (merc_title_session && !merc_route.failure && game->phase == RECVX_MERC_ACTIVE) {
        const unsigned id = merc_title_candidate();
        candidate = id;
        if (id && id == merc_route.pending_link) hint = RECVX_MERC_HINT_DAMAGE_WAIT;
        else if (id == RECVX_MERC_FORWARD) hint = RECVX_MERC_HINT_FORWARD;
        else if (id == RECVX_MERC_BACK) hint = RECVX_MERC_HINT_BACK;
        else if (id >= RECVX_MERC_FIRST_DROP)
            hint = merc_available(id) ? RECVX_MERC_HINT_PICKUP : RECVX_MERC_HINT_FULL;
        else if (id == RECVX_MERC_EXIT) hint = RECVX_MERC_HINT_EXAMINE_EXIT;
        else if (id >= RECVX_MERC_FIRST_RESCUE) hint = RECVX_MERC_HINT_RESCUE;
        else if (id >= RECVX_MERC_FIRST_CHEST) hint = RECVX_MERC_HINT_EXAMINE_BONUS;
        else if (id) hint = RECVX_MERC_HINT_EXAMINE_TIME;
        else if (merc_route.wave.warning) hint = RECVX_MERC_HINT_WAVE;
        else if (merc_wave_due()) hint = RECVX_MERC_HINT_DISTANCE;
        else if (!left)
            hint = recvx_merc_link(game->run.map, game->room, RECVX_MERC_FORWARD) ?
                RECVX_MERC_HINT_FORWARD : RECVX_MERC_HINT_EXIT;
    } else if (!merc_route.failure && game->phase == RECVX_MERC_ACTIVE && merc_practice_control()) {
        const unsigned id = merc_practice_near();
        if (id == RECVX_MERC_EXIT) hint = RECVX_MERC_HINT_HOME_EXIT;
        else if (merc_available(id)) hint = RECVX_MERC_HINT_HOME_USE;
    }
    memset(out, 0, sizeof(*out));
    merc_arena_markers(out);
    if (merc_title_session) {
        const RecvxMercArena *arena = merc_arena();
        if (!arena) return 0;
        if (candidate >= RECVX_MERC_FIRST_DROP && candidate < RECVX_MERC_FIRST_DROP + RECVX_MERC_KILL_LIMIT)
            out->pickup = game->drops[candidate - RECVX_MERC_FIRST_DROP];
        out->target = recvx_merc_targets(game->run.map);
        out->room_left = left;
        const unsigned next = (score->kills / RECVX_MERC_TIER_KILLS + 1u) * RECVX_MERC_TIER_KILLS;
        out->next_tier = next <= out->target ? next : 0;
        out->rescue_layout = recvx_merc_rescue_layout(&game->run) + 1u;
        out->room = arena->stage * 1000u + arena->room * 10u;
        out->leg = (unsigned)(arena - recvx_merc_arena(game->run.map)) + 1u;
        out->legs = recvx_merc_room_count(game->run.map);
        if (hint == RECVX_MERC_HINT_BACK || hint == RECVX_MERC_HINT_FORWARD) {
            const RecvxMercArena *to = recvx_merc_link(game->run.map, out->room,
                hint == RECVX_MERC_HINT_BACK ? RECVX_MERC_BACK : RECVX_MERC_FORWARD);
            if (to) out->destination = to->stage * 1000u + to->room * 10u;
        }
        out->radar_x = arena->radar_x;
        out->radar_z = arena->radar_z;
        out->radar_scale = arena->scale;
    }
    out->base_points = score->base;
    out->combo_bonus = score->combo;
    out->rescue_bonus = score->rescue;
    out->chain_ticks = score->chain_ticks;
    out->chest_ticks = score->chest_ticks;
    out->chest_bonus = (unsigned)score->chest;
    out->rescues = score->rescues;
    out->seed = game->run.seed;
    out->run_id = game->run.run_id;
    out->remaining_ticks = score->remaining;
    out->elapsed_ticks = score->elapsed;
    const char *grade = recvx_merc_grade(game);
    if (grade && !merc_route.failure) snprintf(out->grade, sizeof(out->grade), "%s", grade);
    out->best_chain = score->best_chain;
    out->elapsed = score->elapsed / RECVX_MERC_TICKS_PER_SECOND;
    out->extraction = score->extraction;
    out->time_bonus = score->time;
    out->total = score->total;
    out->seconds = seconds;
    out->kills = score->kills;
    out->chain = score->chain;
    out->chest_seconds = (score->chest_ticks + 29u) / 30u;
    out->solo = merc_title_session != 0;
    out->hint = hint;
    return 1;
}

void recvx_monitor_merc_command(const char *action, char *out, size_t capacity)
{
    if (!out || !capacity || !action) return;
    RecvxMercGame *game = &merc_route.game;
    const char *message = NULL;
    if (merc_title_session && (!strcmp(action,"stop") || !strcmp(action,"start"))) {
        message = "Return to Title to end this session.";
    } else if (!strcmp(action,"stop")) {
        merc_practice_retire();
        message = "Practice stopped. Story state unchanged by scoring.";
    } else if (!strcmp(action,"start")) {
        if (game->phase != RECVX_MERC_IDLE) message = "Use merc stop before starting another run.";
        else if (!merc_practice_control() || room_view.text_archive_entry != 113u ||
                 event_runtime.position_number || event_runtime.room_case)
            message = "Use Claire, classic camera, goto 6 0 0 and wait for control.";
        else {
            uint32_t plan[12];
            RecvxMercStatus result = merc_solo_start(plan);
            if (!result) result = merc_practice_arrive();
            if (result) {
                merc_practice_retire();
                snprintf(out,capacity,"Practice entry unavailable (%d)",(int)result);
                return;
            }
            message = "Practice 180s | existing gear | merc use at pillar 6,83 | merc status";
        }
    } else if (!strcmp(action,"status")) {
        const RecvxMercScore *score = &game->score;
        const RecvxMercScore preview = recvx_merc_preview(game);
        const char *grade = recvx_merc_grade(game);
        snprintf(out,capacity,"Practice %s RM%u | %u.%us %llu pts | kills %u chain %u best %u chest %us | "
            "exit %llu grade %s | error %d",
            merc_practice_phase(), game->room, score->remaining / 30u,
            score->remaining % 30u / 3u, (unsigned long long)score->total, score->kills, score->chain,
            score->best_chain, score->chest_ticks / 30u, (unsigned long long)preview.total,
            grade ? grade : "-", (int)merc_route.failure);
        return;
    } else if (!strcmp(action,"continue")) {
        if (game->phase != RECVX_MERC_ACTIVE || merc_route.failure || merc_pending != RECVX_MERC_EXIT)
            message = "No queued extraction.";
        else {
            merc_pending = 0;
            message = "Extraction cancelled. Close console to continue.";
        }
    } else if (!strcmp(action,"use") || !strcmp(action,"extract")) {
        if (merc_route.failure || game->phase != RECVX_MERC_ACTIVE || !merc_practice_control())
            message = "Requires active practice and player control.";
        else {
            const unsigned id = merc_practice_near();
            if (!id || (id == RECVX_MERC_EXIT) != (!strcmp(action,"extract")))
                message = merc_title_session ? "Radar: blue + time | gold chest | green exit" :
                    "XZ pillar 6,83 floor 0 | chest 164,11 floor 0 | exit 21,78 floor 3";
            else if (!merc_available(id))
                message = "Already used, pending or full.";
            else {
                merc_pending = id;
                message = id == RECVX_MERC_EXIT ?
                    "Close console to extract or enter merc continue to cancel." :
                    "Queued. Close console to resume.";
            }
        }
    } else message = "merc start | status | use | extract | continue | stop";
    snprintf(out,capacity,"%s",message);
}
