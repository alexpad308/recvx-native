#include "game/mercenaries.h"
#include <string.h>

enum {
    SECOND = RECVX_MERC_TICKS_PER_SECOND,
    CAP = 300 * SECOND,
    FIRST_ELITE = 97,
    BOSS = RECVX_MERC_KILL_LIMIT
};

static RecvxMercStatus begin(void *context, const RecvxMercRun *run)
{
    RecvxMercGame *game = context;
    if (!game || !run || !run->run_id || !run->player_count || run->scoring_only > 1 ||
        run->player_count > RECVX_MERC_MAX_PLAYERS ||
        (unsigned)run->map >= RECVX_MERC_MAP_COUNT) return RECVX_MERC_INVALID;
    if (game->phase != RECVX_MERC_IDLE || run->run_id <= game->run.run_id)
        return RECVX_MERC_STALE;
    if (run->rules_version != RECVX_MERC_RULES_V1 || run->player_count != 1)
        return RECVX_MERC_UNSUPPORTED;
    if ((unsigned)run->seats[0].fighter > RECVX_MERC_WESKER ||
        (unsigned)run->seats[0].view > RECVX_MERC_FIRST_PERSON) return RECVX_MERC_INVALID;
    const RecvxMercRun initial = *run;
    memset(game, 0, sizeof(*game));
    game->run = initial;
    game->phase = RECVX_MERC_LOADING;
    game->score.remaining = 180 * SECOND;
    return RECVX_MERC_ACCEPTED;
}

static void retire(void *context, uint64_t run_id)
{
    RecvxMercGame *game = context;
    if (game && game->run.run_id == run_id) {
        memset(game, 0, sizeof(*game));
        game->run.run_id = run_id; /* Monotonic watermark, even on retry. */
    }
}

RecvxMercStatus recvx_merc_enter(RecvxMercGame *game, uint64_t run_id,
    uint32_t room, uint64_t generation)
{
    if (!game || !run_id || !room || !generation) return RECVX_MERC_INVALID;
    if (game->run.run_id != run_id || generation <= game->room_generation ||
        (game->phase != RECVX_MERC_LOADING && game->phase != RECVX_MERC_ACTIVE))
        return RECVX_MERC_STALE;
    for (unsigned id = 1; id <= RECVX_MERC_EXIT; ++id)
        game->objects[id].generation = 0;
    game->room = room;
    game->room_generation = generation;
    game->phase = RECVX_MERC_ACTIVE;
    return RECVX_MERC_ACCEPTED;
}

RecvxMercStatus recvx_merc_bind(RecvxMercGame *game, uint64_t run_id,
    uint64_t room_generation, unsigned id, uint64_t generation)
{
    if (!game || !id || id > RECVX_MERC_EXIT || !generation) return RECVX_MERC_INVALID;
    RecvxMercObject *object = &game->objects[id];
    if (game->phase != RECVX_MERC_ACTIVE || game->run.run_id != run_id ||
        game->room_generation != room_generation || object->consumed ||
        (object->room && object->room != game->room) ||
        (object->generation && object->generation != generation)) return RECVX_MERC_STALE;
    object->room = game->room;
    object->generation = generation;
    return RECVX_MERC_ACCEPTED;
}

static int weapon_ticks(const RecvxMercEvent *event)
{
    if (event->variant == RECVX_MERC_UPGRADED_HANDGUN) return event->weapon == 3 ? SECOND : -1;
    if (event->variant == RECVX_MERC_TRIPLE_BOLT) return event->weapon == 10 ? SECOND : -1;
    if (event->variant != RECVX_MERC_STANDARD) return -1;
    switch (event->weapon) {
    case 2: return 6 * SECOND;
    case 10: return 2 * SECOND;
    case 3: case 4: return 3 * SECOND / 2;
    case 5: case 13: return SECOND;
    case 8: case 9: case 11: case 12: return SECOND / 2;
    case 6: case 14: case 15: case 16: case 19: return 0;
    default: return -1;
    }
}

/* Stateless per-spawn draws, independent of simulation RNG and kill order. */
static unsigned roll(const RecvxMercRun *run, unsigned stream, unsigned choices)
{
    uint64_t x = run->seed ^ ((uint64_t)run->map << 48) ^ ((uint64_t)run->rules_version << 32);
    x += UINT64_C(0x9e3779b97f4a7c15) * stream;
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (unsigned)((x ^ (x >> 31)) % choices);
}

unsigned recvx_merc_pillar_layout(const RecvxMercRun *run)
{
    return roll(run, 205, 3);
}

unsigned recvx_merc_rescue_layout(const RecvxMercRun *run)
{
    return roll(run, 202, 3);
}

RecvxMercFighter recvx_merc_contact(const RecvxMercRun *run, unsigned index)
{
    const RecvxMercFighter fighter = run->seats[0].fighter;
    if (fighter == RECVX_MERC_ALFRED) return RECVX_MERC_ALEXIA;
    if (fighter == RECVX_MERC_ALEXIA) return RECVX_MERC_ALFRED;
    if (fighter == RECVX_MERC_WESKER)
        return (index ^ roll(run, 203, 2)) ? RECVX_MERC_ALFRED : RECVX_MERC_ALEXIA;

    /* Both outfits occupy the same radio identity. Draw twice without replacement. */
    RecvxMercFighter team[] = {RECVX_MERC_CLAIRE, RECVX_MERC_CHRIS, RECVX_MERC_STEVE, RECVX_MERC_RODRIGO};
    const RecvxMercFighter self = fighter == RECVX_MERC_CLAIRE_RACING ? RECVX_MERC_CLAIRE : fighter;
    for (unsigned i = 0; i < 3; ++i)
        if (team[i] == self) { team[i] = team[3]; break; }
    const unsigned first = roll(run, 203, 3);
    if (!index) return team[first];
    team[first] = team[2];
    return team[roll(run, 204, 2)];
}

int recvx_merc_rescue_available(const RecvxMercGame *game, unsigned id)
{
    if (!game || id < RECVX_MERC_FIRST_RESCUE || id >= RECVX_MERC_EXIT ||
        game->objects[id].consumed) return 0;
    const RecvxMercFighter fighter = game->run.seats[0].fighter;
    return id == RECVX_MERC_FIRST_RESCUE ||
        (fighter != RECVX_MERC_ALFRED && fighter != RECVX_MERC_ALEXIA) ||
        game->objects[RECVX_MERC_FIRST_RESCUE].consumed;
}

static RecvxMercDrop reward(const RecvxMercRun *run, unsigned id, const RecvxMercSupplies *bag)
{
    static const RecvxMercDrop fixed[] = {
        {RECVX_MERC_WEAPON, 11, 7, 0}, {RECVX_MERC_WEAPON, 6, 4, 0},
        {RECVX_MERC_WEAPON, 16, 4, 0}, {RECVX_MERC_FIRST_AID, 0, 1, 0}
    };
    /* Weapon, pack count, heavy, source inventory ID for tie breaking. */
    static const uint8_t packs[][4] = {
        {3,10,0,5}, {4,10,0,9}, {5,10,0,10}, {10,8,0,7}, {8,32,0,34}, {12,24,0,2},
        {11,3,1,4}, {13,2,1,3}, {6,1,1,32}, {14,1,1,6}, {15,1,1,6}, {16,1,1,6}
    };
    static const unsigned ammo[] = {45,42,36,30}, herb[] = {0,5,15,30};
    RecvxMercDrop drop = {0};
    if (id >= FIRST_ELITE) return fixed[id - FIRST_ELITE];
    const int64_t hp = bag->hp;
    const unsigned band = hp == bag->max_hp ? 0u : hp * 2 > bag->max_hp ? 1u :
        hp * 4 > bag->max_hp ? 2u : 3u;
    const unsigned draw = roll(run, 2 * id, 100);
    if (draw < herb[band]) {
        drop.kind = RECVX_MERC_GREEN_HERB;
        drop.quantity = 1;
    } else if (draw < herb[band] + ammo[band]) {
        const uint8_t *best[2] = {NULL,NULL};
        for (unsigned i = 0; i < sizeof(packs) / sizeof(packs[0]); ++i) {
            const uint8_t *pack = packs[i], *prev = best[pack[2]];
            if (!(bag->compatible & (1u << pack[0]))) continue;
            if (!prev || bag->fire_ticks[pack[0]] < bag->fire_ticks[prev[0]] ||
                (bag->fire_ticks[pack[0]] == bag->fire_ticks[prev[0]] && pack[3] < prev[3]))
                best[pack[2]] = pack;
        }
        const uint8_t *chosen = !best[0] ? best[1] : !best[1] ? best[0] :
            best[roll(run, 2 * id + 1, 5) == 0];
        if (!chosen) return drop;
        drop.kind = RECVX_MERC_AMMO;
        drop.weapon = chosen[0];
        drop.quantity = chosen[1];
    }
    if (drop.kind) drop.ticks = 45 * SECOND;
    return drop;
}

static void add_time(RecvxMercScore *score, unsigned ticks)
{
    score->remaining += ticks;
    if (score->remaining > CAP) score->remaining = CAP;
}

static void tick(RecvxMercGame *game)
{
    RecvxMercScore *score = &game->score;
    ++score->elapsed;
    --score->remaining;
    /* Zero after decrement is still the inclusive 240th step. */
    if (score->chain_ticks) --score->chain_ticks;
    else score->chain = 0;
    if (score->chest_ticks) --score->chest_ticks;
    for (unsigned i = 0; i < BOSS; ++i) {
        RecvxMercDrop *drop = &game->drops[i];
        if (game->objects[i + 1].room == game->room && drop->ticks && !--drop->ticks)
            memset(drop, 0, sizeof(*drop));
    }
}

unsigned recvx_merc_time_rate(unsigned kills)
{
    static const unsigned rates[] = {0,25,40,60,80,100};
    return kills <= RECVX_MERC_KILL_LIMIT ? rates[kills / RECVX_MERC_TIER_KILLS] : 0u;
}

static RecvxMercStatus kill(RecvxMercGame *game, const RecvxMercEvent *event, unsigned id, int bonus)
{
    if (event->player_id == RECVX_MERC_NO_PLAYER) return RECVX_MERC_ACCEPTED;
    const int extra = weapon_ticks(event);
    if (extra < 0) return RECVX_MERC_UNSUPPORTED;
    if (!game->run.scoring_only && id < FIRST_ELITE) {
        const RecvxMercSupplies *bag = event->supplies;
        if (!bag) return RECVX_MERC_REQUIRED;
        if (bag->max_hp <= 0 || bag->hp < 0 || bag->hp > bag->max_hp)
            return RECVX_MERC_INVALID;
    }
    RecvxMercScore *score = &game->score;
    const unsigned base = id == BOSS ? 5000u : id >= FIRST_ELITE ? 1200u : 300u;
    const unsigned seconds = id == BOSS ? 25u : id >= FIRST_ELITE ? 8u : 1u;
    ++score->kills;
    score->rate = recvx_merc_time_rate(score->kills);
    ++score->chain;
    if (score->chain > score->best_chain) score->best_chain = score->chain;
    score->chain_ticks = RECVX_MERC_CHAIN_TICKS;
    score->base += base;
    score->combo += base * (score->chain >= 20 ? 4u : score->chain >= 10 ? 2u :
        score->chain >= 5 ? 1u : 0u) / 4;
    if (bonus) score->chest += 500;
    add_time(score, seconds * SECOND + (unsigned)extra);
    if (!game->run.scoring_only) game->drops[id - 1] = reward(&game->run, id, event->supplies);
    return RECVX_MERC_ACCEPTED;
}

RecvxMercScore recvx_merc_preview(const RecvxMercGame *game)
{
    RecvxMercScore score = {0};
    if (!game) return score;
    score = game->score;
    if (game->phase == RECVX_MERC_ACTIVE || game->phase == RECVX_MERC_DECIDING ||
        game->phase == RECVX_MERC_EXTRACTED) {
        score.extraction = 3000;
        score.time = (score.remaining / SECOND) * score.rate;
    }
    score.total = score.base + score.combo + score.chest + score.rescue + score.extraction + score.time;
    return score;
}

const char *recvx_merc_grade(const RecvxMercGame *game)
{
    if (!game || (game->phase != RECVX_MERC_EXTRACTED && game->phase != RECVX_MERC_TIMEOUT))
        return NULL;
    const uint64_t value = game->score.total;
    return value >= 85000 ? "S+" : value >= 60000 ? "S" : value >= 40000 ? "A" :
        value >= 25000 ? "B" : value >= 15000 ? "C" : "D";
}

static RecvxMercStatus apply(RecvxMercGame *game, const RecvxMercEvent *event, int bonus)
{
    if (event->player_id != 0 &&
        !(event->kind == RECVX_MERC_KILL && event->player_id == RECVX_MERC_NO_PLAYER))
        return RECVX_MERC_INVALID;
    if (event->kind == RECVX_MERC_PLAYER_DIED) {
        if (event->object_id || event->generation != game->room_generation) return RECVX_MERC_INVALID;
        game->phase = RECVX_MERC_DEAD;
        return RECVX_MERC_ACCEPTED;
    }
    if (event->kind == RECVX_MERC_PICKUP_COMMITTED) {
        if (event->object_id < RECVX_MERC_FIRST_DROP ||
            event->object_id >= RECVX_MERC_FIRST_DROP + BOSS) return RECVX_MERC_INVALID;
        const unsigned index = (unsigned)event->object_id - RECVX_MERC_FIRST_DROP;
        if (event->generation != game->room_generation ||
            game->objects[index + 1].room != game->room || !game->drops[index].kind)
            return RECVX_MERC_STALE;
        memset(&game->drops[index], 0, sizeof(game->drops[index]));
        return RECVX_MERC_ACCEPTED;
    }
    if (!event->object_id || event->object_id > RECVX_MERC_EXIT) return RECVX_MERC_INVALID;
    const unsigned id = (unsigned)event->object_id;
    RecvxMercObject *object = &game->objects[id];
    if (object->room != game->room || !object->generation ||
        object->generation != event->generation || object->consumed) return RECVX_MERC_STALE;
    switch (event->kind) {
    case RECVX_MERC_KILL:
        if (id > BOSS) return RECVX_MERC_INVALID;
        return kill(game, event, id, bonus);
    case RECVX_MERC_TIME_PILLAR:
        if (id < RECVX_MERC_FIRST_PILLAR || id >= RECVX_MERC_FIRST_CHEST ||
            game->score.remaining == CAP) return RECVX_MERC_INVALID;
        add_time(&game->score, 20 * SECOND);
        break;
    case RECVX_MERC_BONUS_CHEST:
        if (id < RECVX_MERC_FIRST_CHEST || id >= RECVX_MERC_FIRST_RESCUE ||
            bonus || game->score.chest_ticks) return RECVX_MERC_INVALID;
        game->score.chest_ticks = RECVX_MERC_CHEST_TICKS;
        break;
    case RECVX_MERC_RESCUE:
        if (!recvx_merc_rescue_available(game, id)) return RECVX_MERC_INVALID;
        game->score.rescue += 3500;
        ++game->score.rescues;
        add_time(&game->score, 35 * SECOND);
        break;
    case RECVX_MERC_EXAMINE_EXIT:
        if (id != RECVX_MERC_EXIT) return RECVX_MERC_INVALID;
        break;
    default: return RECVX_MERC_INVALID;
    }
    return RECVX_MERC_ACCEPTED;
}

/* Only value state is staged here. No producer writes, sounds, inventory
 * changes or RNG calls are rolled back or repeated by this consumer. */
static RecvxMercStatus step(void *context, const RecvxMercStep *input)
{
    RecvxMercGame *game = context;
    if (!game || !input || input->active_tick > 1 || (input->event_count && !input->events) ||
        input->event_count > RECVX_MERC_EXIT + BOSS + 1u) return RECVX_MERC_INVALID;
    if (game->run.run_id != input->run_id || !input->room_generation ||
        game->room_generation != input->room_generation || !input->serial ||
        input->serial != game->serial + 1) return RECVX_MERC_STALE;
    if (game->phase == RECVX_MERC_DECIDING) {
        if (input->active_tick || input->event_count != 1) return RECVX_MERC_INVALID;
        const RecvxMercEvent *event = input->events;
        if (event->object_id != game->vote || event->generation != game->room_generation)
            return RECVX_MERC_STALE;
        if (event->player_id || (event->kind != RECVX_MERC_VOTE_EXTRACT &&
            event->kind != RECVX_MERC_VOTE_CONTINUE)) return RECVX_MERC_INVALID;
        game->phase = event->kind == RECVX_MERC_VOTE_EXTRACT ? RECVX_MERC_EXTRACTED : RECVX_MERC_ACTIVE;
        if (game->phase == RECVX_MERC_EXTRACTED) game->score = recvx_merc_preview(game);
        game->serial = input->serial;
        game->vote = 0;
        return RECVX_MERC_ACCEPTED;
    }
    if (game->phase != RECVX_MERC_ACTIVE || !game->score.remaining) return RECVX_MERC_STALE;
    if (!input->active_tick) return RECVX_MERC_INVALID;
    const int bonus = game->score.chest_ticks != 0;
    RecvxMercGame next = *game;
    tick(&next);
    for (unsigned i = 0; i < input->event_count; ++i) {
        const RecvxMercEvent *event = &input->events[i];
        if ((event->kind == RECVX_MERC_PLAYER_DIED && next.phase == RECVX_MERC_DEAD) ||
            (event->kind == RECVX_MERC_EXAMINE_EXIT && next.vote)) return RECVX_MERC_STALE;
        /* A kill earlier in this same scan may already have filled the clock.
         * Leave a valid pillar available without losing the confirmed kill. */
        if (event->kind == RECVX_MERC_TIME_PILLAR && next.score.remaining == CAP &&
            event->object_id >= RECVX_MERC_FIRST_PILLAR && event->object_id < RECVX_MERC_FIRST_CHEST) {
            const RecvxMercObject *pillar = &next.objects[event->object_id];
            if (pillar->room == next.room && pillar->generation && pillar->generation == event->generation &&
                !pillar->consumed && !event->player_id) continue;
        }
        const RecvxMercStatus status = apply(&next, event, bonus);
        if (status != RECVX_MERC_ACCEPTED) return status;
        if (event->kind == RECVX_MERC_EXAMINE_EXIT) next.vote = input->serial;
        else if (event->kind != RECVX_MERC_PLAYER_DIED && event->kind != RECVX_MERC_PICKUP_COMMITTED)
            next.objects[event->object_id].consumed = 1;
    }
    next.serial = input->serial;
    next.score.total = next.score.base + next.score.combo + next.score.chest + next.score.rescue;
    if (next.phase != RECVX_MERC_DEAD) {
        if (!next.score.remaining) next.phase = RECVX_MERC_TIMEOUT;
        else if (next.vote) next.phase = RECVX_MERC_DECIDING;
    }
    if (next.phase != RECVX_MERC_DECIDING) next.vote = 0;
    *game = next;
    return RECVX_MERC_ACCEPTED;
}

RecvxMercSink recvx_merc_sink(RecvxMercGame *game)
{
    const RecvxMercSink sink = {game, begin, step, retire};
    return sink;
}
