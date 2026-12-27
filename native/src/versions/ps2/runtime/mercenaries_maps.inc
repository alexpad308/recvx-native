/* Mode links use a verified ATR at each end, not the story door's
 * destination. The same POS is used on entry and re-entry. first is the
 * run-local target ID of the first admitted ETTY record. */
#define TIME_AT(n,a,t) {RECVX_MERC_FIRST_PILLAR+(n),a,t}
#define BONUS_AT(n,a,t) {RECVX_MERC_FIRST_CHEST+(n),a,t}
#define NEXT_AT(a,t) {RECVX_MERC_FORWARD,a,t}
#define BACK_AT(a,t) {RECVX_MERC_BACK,a,t}
#define EXIT_AT(a,t) {RECVX_MERC_EXIT,a,t}

static const RecvxMercArena rockfort_first[] = {
    {1,12,2,34,0, 1,4,{6,6,3,3},0,0,
        {TIME_AT(0,0,3),BONUS_AT(0,5,3),NEXT_AT(3,0)}, 42,17,0.28f, 1,{85,86,87,88}},
    {1,7,0,29,0, 5,4,{2,3,3,2},0,0,
        {BACK_AT(0,3),TIME_AT(1,1,3),BONUS_AT(1,3,3),NEXT_AT(2,0)}, 10,23,0.70f, 1,{72,73,74,75}},
    {3,20,0,71,0, 9,3,{5,5,7},0,0,
        {BACK_AT(0,0),TIME_AT(2,1,3),BONUS_AT(2,6,3),NEXT_AT(3,3)}, 16,7,1.02f, 1,{156,157,158}},
    {1,0,2,20,0, 12,3,{0},0,0,
        {BACK_AT(1,3),EXIT_AT(2,0)}, 7,6,0.40f, 4,{58,59,60}}
};
static const RecvxMercArena rockfort_last[] = {
    {7,15,0,143,3, 1,3,{7,8,7},0,0,
        {TIME_AT(0,4,3),BONUS_AT(0,0,0),NEXT_AT(1,0)}, 12,24,0.78f, 1,{232,233,234}},
    {7,18,0,146,3, 4,3,{7,7,41},0,0,
        {BACK_AT(1,0),TIME_AT(1,4,3),BONUS_AT(1,5,3),NEXT_AT(0,0)}, -33,21,0.88f, 1,{235,236,238}},
    {7,19,0,148,3, 7,2,{41,8},0,0,
        {BACK_AT(0,0),TIME_AT(2,2,0),BONUS_AT(2,4,3),NEXT_AT(1,3)}, 41,8,0.51f, 1,{240,241}},
    {1,0,1,20,3, 9,3,{0},0,0,
        {BACK_AT(2,0),EXIT_AT(1,3)}, 7,6,0.40f, 4,{58,59,60}}
};
static const RecvxMercArena antarctica_first[] = {
    {6,5,2,118,2, 1,3,{36,38,36},0,0,
        {TIME_AT(0,5,0),BONUS_AT(0,22,3),NEXT_AT(4,0)}, 7,6,0.52f, 1,{190,191,192}},
    {6,8,0,122,2, 4,5,{2,2,2,2,2},1,0,
        {BACK_AT(0,0),TIME_AT(1,8,3),BONUS_AT(1,12,3),NEXT_AT(2,3)}, 8,14,0.60f, 1,{329,198,199,200,201},0x03u},
    {6,1,0,114,2, 9,4,{36,36,4,35},0,0,
        {BACK_AT(0,0),TIME_AT(2,9,3),BONUS_AT(2,7,3),NEXT_AT(5,3)}, 31,7,0.70f, 1,{189,187,188,186}},
    /* POS2 and the helipad interaction share the short upper landing. */
    {6,6,2,120,2, 13,0,{0},0,3,
        {BACK_AT(8,1),EXIT_AT(12,3)}, -47,-155,2.50f, 1,{0}}
};
static const RecvxMercArena antarctica_last[] = {
    {9,2,0,167,4, 1,3,{36,36,35},0,0,
        {TIME_AT(0,7,3),BONUS_AT(0,3,3),NEXT_AT(0,0)}, 12,7,1.18f, 1,{272,273,274}},
    {9,12,2,178,4, 4,7,{38,4,38,4,4,38,4},0,0,
        {BACK_AT(2,0),TIME_AT(1,1,0),BONUS_AT(1,7,3),NEXT_AT(0,3)}, 26,7,0.71f, 1,{321,322,323,324,325,326,327},0x70u},
    {9,20,0,186,4, 11,5,{4,4,4,38,38},0,0,
        {BACK_AT(0,0),TIME_AT(2,4,0),BONUS_AT(2,3,0),NEXT_AT(2,0)}, 28,6,0.45f, 1,{335,336,337,338,339},0x18u},
    {9,6,0,171,4, 16,5,{21,21,4,4,4},0,1,
        {BACK_AT(1,0),TIME_AT(3,0,0),EXIT_AT(2,4)}, 8,8,0.57f, 1,{311,312,313,314,315},0x0cu}
};
#undef TIME_AT
#undef BONUS_AT
#undef NEXT_AT
#undef BACK_AT
#undef EXIT_AT

typedef struct MercCourse {
    const RecvxMercArena *rooms;
    unsigned count;
} MercCourse;
#define COURSE(a) {a,sizeof(a)/sizeof((a)[0])}
static const MercCourse courses[RECVX_MERC_MAP_COUNT] = {
    [RECVX_MERC_ISLAND] = COURSE(rockfort_first),
    [RECVX_MERC_ISLAND_LATE] = COURSE(rockfort_last),
    [RECVX_MERC_ANTARCTICA] = COURSE(antarctica_first),
    [RECVX_MERC_ANTARCTICA_LATE] = COURSE(antarctica_last)
};
#undef COURSE

/* T1 keeps all default positions. T2 and T3 each move one time
 * pillar to a second ATR in its own room. Its one-use ID stays fixed.
 * The travel links, chests and exit never depend on this draw. */
typedef struct MercPillarSite { unsigned room, atr, type; } MercPillarSite;
static const MercPillarSite pillar_sites[RECVX_MERC_MAP_COUNT][2] = {
    [RECVX_MERC_ISLAND]          = {{1120,1,3},  {3200,5,3}},
    [RECVX_MERC_ISLAND_LATE]     = {{7150,7,3},  {7180,3,3}},
    [RECVX_MERC_ANTARCTICA]      = {{6080,11,3}, {6010,13,3}},
    [RECVX_MERC_ANTARCTICA_LATE] = {{9020,5,3},  {9120,5,4}}
};

static void merc_room_zones(const RecvxMercGame *game, const RecvxMercArena *arena,
    RecvxMercZone zones[RECVX_MERC_ZONE_COUNT])
{
    memcpy(zones, arena->zones, sizeof(arena->zones));
    const unsigned layout = recvx_merc_pillar_layout(&game->run);
    if (!layout) return;
    const MercPillarSite site = pillar_sites[game->run.map][layout - 1];
    if (site.room != game->room) return;
    for (unsigned i = 0; i < RECVX_MERC_ZONE_COUNT; ++i) {
        if (zones[i].objective < RECVX_MERC_FIRST_PILLAR || zones[i].objective >= RECVX_MERC_FIRST_CHEST)
            continue;
        zones[i].atr = site.atr;
        zones[i].type = site.type;
    }
}

/* Each course has three ground-level radio sites. ETTY indices refer to
 * the original spawn, never a moving enemy. Two rooms instead use an
 * alternate ground POS because their ETTY actors start off the playfield. */
typedef struct MercRadioSite { unsigned index, use_pos; } MercRadioSite;
static const MercRadioSite radio_sites[RECVX_MERC_MAP_COUNT][3] = {
    [RECVX_MERC_ISLAND]          = {{0,0}, {1,0}, {2,0}},
    [RECVX_MERC_ISLAND_LATE]     = {{2,0}, {0,0}, {1,0}},
    [RECVX_MERC_ANTARCTICA]      = {{0,1}, {3,0}, {2,0}},
    [RECVX_MERC_ANTARCTICA_LATE] = {{0,0}, {0,0}, {4,1}}
};

static RecvxMercStatus merc_radio_bind(RecvxMercGame *game, const RecvxMercArena *arena,
    const RecvxRoomRuntimeView *view, unsigned *id, float point[3])
{
    static const unsigned legs[3][2] = {{0,1}, {0,2}, {1,2}};
    const unsigned layout = recvx_merc_rescue_layout(&game->run);
    const unsigned leg = (unsigned)(arena - courses[game->run.map].rooms);
    if (leg != legs[layout][0] && leg != legs[layout][1]) return RECVX_MERC_ACCEPTED;
    const unsigned objective = RECVX_MERC_FIRST_RESCUE + (leg == legs[layout][1] ? 1u : 0u);
    if (game->objects[objective].consumed) return RECVX_MERC_ACCEPTED;
    const MercRadioSite site = radio_sites[game->run.map][leg];
    if (site.use_pos) {
        RecvxRoomPlayerPlacement placement = {0};
        if (recvx_room_place_player(&view->state, site.index, &placement, NULL, 0) ||
            placement.floor != (int)arena->floor) return RECVX_MERC_REQUIRED;
        memcpy(point, placement.position, sizeof(placement.position));
    } else {
        if (site.index < arena->record || site.index >= arena->record + arena->enemies ||
            site.index >= view->enemy_count) return RECVX_MERC_INVALID;
        const RecvxRoomEntityView *source = &view->enemies[site.index];
        if (source->id != arena->actor_id || source->work_number != site.index ||
            source->floor != (int)arena->floor || source->model_version != arena->models[site.index - arena->record])
            return RECVX_MERC_REQUIRED;
        point[0] = source->x;
        point[1] = source->y;
        point[2] = source->z;
    }
    *id = objective;
    return recvx_merc_bind(game, game->run.run_id, game->room_generation, objective, game->room_generation);
}

static unsigned room_key(const RecvxMercArena *arena)
{
    return arena->stage * 1000u + arena->room * 10u;
}

const RecvxMercArena *recvx_merc_arena(RecvxMercMap map)
{
    return (unsigned)map < RECVX_MERC_MAP_COUNT ? courses[map].rooms : NULL;
}

const RecvxMercArena *recvx_merc_room(RecvxMercMap map, unsigned key)
{
    if ((unsigned)map >= RECVX_MERC_MAP_COUNT) return NULL;
    const MercCourse *course = &courses[map];
    for (unsigned i = 0; i < course->count; ++i)
        if (room_key(&course->rooms[i]) == key) return &course->rooms[i];
    return NULL;
}

const RecvxMercArena *recvx_merc_link(RecvxMercMap map, unsigned key, unsigned direction)
{
    const RecvxMercArena *room = recvx_merc_room(map, key);
    if (!room) return NULL;
    if (direction == RECVX_MERC_BACK && room != courses[map].rooms) return room - 1;
    if (direction == RECVX_MERC_FORWARD && room + 1 != courses[map].rooms + courses[map].count)
        return room + 1;
    return NULL;
}

unsigned recvx_merc_room_count(RecvxMercMap map)
{
    return (unsigned)map < RECVX_MERC_MAP_COUNT ? courses[map].count : 0;
}

unsigned recvx_merc_targets(RecvxMercMap map)
{
    const RecvxMercArena *first = recvx_merc_arena(map);
    if (!first) return 0;
    const RecvxMercArena *last = first + courses[map].count - 1;
    return last->first - 1u + last->enemies;
}
