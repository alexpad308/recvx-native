#ifndef RECVX_GAME_MERCENARIES_H
#define RECVX_GAME_MERCENARIES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* In-process contract only. Never serialize these structs or use a fighter
 * as a PS2 player index. The first release admits one occupied seat. */
enum {
    RECVX_MERC_MAX_PLAYERS = 2,
    RECVX_MERC_NO_PLAYER = 255,
    RECVX_MERC_TICKS_PER_SECOND = 30,
    RECVX_MERC_RULES_V1 = 1,
    RECVX_MERC_KILL_LIMIT = 100,
    RECVX_MERC_FIRST_PILLAR = 101,
    RECVX_MERC_FIRST_CHEST = 107,
    RECVX_MERC_FIRST_RESCUE = 110,
    RECVX_MERC_EXIT = 112,
    RECVX_MERC_ROOM_TARGETS = 7,
    RECVX_MERC_RESCUE_TICKS = 45,
    RECVX_MERC_CHAIN_TICKS = 8 * RECVX_MERC_TICKS_PER_SECOND,
    RECVX_MERC_CHEST_TICKS = 20 * RECVX_MERC_TICKS_PER_SECOND,
    RECVX_MERC_TIER_KILLS = 20,
    RECVX_MERC_FIRST_DROP = 201
};

typedef enum RecvxMercMap {
    RECVX_MERC_ISLAND = 0,
    RECVX_MERC_ANTARCTICA = 1,
    RECVX_MERC_ISLAND_LATE = 2,
    RECVX_MERC_ANTARCTICA_LATE = 3,
    RECVX_MERC_MAP_COUNT = 4
} RecvxMercMap;

typedef enum RecvxMercFighter {
    RECVX_MERC_CLAIRE = 0,
    RECVX_MERC_CLAIRE_RACING = 1,
    RECVX_MERC_STEVE = 2,
    RECVX_MERC_CHRIS = 3,
    RECVX_MERC_RODRIGO = 4,
    RECVX_MERC_ALFRED = 5,
    RECVX_MERC_ALEXIA = 6,
    RECVX_MERC_WESKER = 7
} RecvxMercFighter;

typedef enum RecvxMercView {
    RECVX_MERC_CLASSIC = 0,
    RECVX_MERC_MODERN = 1,
    RECVX_MERC_FIRST_PERSON = 2
} RecvxMercView;

typedef struct RecvxMercSeat {
    RecvxMercFighter fighter;
    RecvxMercView view;
} RecvxMercSeat;

typedef struct RecvxMercRun {
    uint64_t run_id;
    uint64_t seed;
    uint32_t rules_version;
    RecvxMercMap map;
    uint8_t player_count; /* Active seat IDs are [0, player_count). */
    RecvxMercSeat seats[RECVX_MERC_MAX_PLAYERS];
    uint8_t scoring_only; /* Practice observes existing combat, never generates supplies. */
} RecvxMercRun;

typedef enum RecvxMercEventKind {
    RECVX_MERC_KILL,
    RECVX_MERC_TIME_PILLAR,
    RECVX_MERC_BONUS_CHEST,
    RECVX_MERC_RESCUE,
    RECVX_MERC_PICKUP_COMMITTED,
    RECVX_MERC_VOTE_EXTRACT,
    RECVX_MERC_VOTE_CONTINUE,
    RECVX_MERC_PLAYER_DIED,
    RECVX_MERC_EXAMINE_EXIT
} RecvxMercEventKind;

typedef enum RecvxMercAttackVariant {
    RECVX_MERC_STANDARD,
    RECVX_MERC_UPGRADED_HANDGUN,
    RECVX_MERC_TRIPLE_BOLT
} RecvxMercAttackVariant;

/* Facts from the authoritative simulation only. No client-supplied points,
 * time or inventory deltas. object_id is a run-local spawn, objective, drop
 * or vote ID, stable across room visits. generation identifies its live owner. */
typedef struct RecvxMercSupplies {
    int32_t hp, max_hp;
    /* Remaining fire duration in ticks per compatible weapon, including
     * reserves. A set bit with zero duration means an empty weapon. */
    uint32_t compatible;
    uint32_t fire_ticks[17];
} RecvxMercSupplies;

typedef struct RecvxMercEvent {
    uint64_t object_id;
    uint64_t generation;
    RecvxMercEventKind kind;
    RecvxMercAttackVariant variant; /* Actual fired variant, after ammo checks. */
    uint8_t player_id; /* Credited seat, or NO_PLAYER for an uncredited death. */
    uint8_t weapon;    /* Source weapon at lethal damage, only for KILL. */
    const RecvxMercSupplies *supplies; /* Borrowed on credited ordinary kill. */
} RecvxMercEvent;

/* One ordered batch per simulation step or frozen modal decision, including
 * empty active steps. Serial is per run. events is borrowed for this call.
 * A menu decision advances the serial but consumes no active tick. */
typedef struct RecvxMercStep {
    uint64_t run_id;
    uint64_t serial;
    uint64_t room_generation;
    const RecvxMercEvent *events;
    uint32_t event_count;
    uint8_t active_tick; /* Exactly 0 or 1, independent of seat count. */
} RecvxMercStep;

typedef enum RecvxMercStatus {
    RECVX_MERC_ACCEPTED,
    RECVX_MERC_STALE,
    RECVX_MERC_INVALID,
    RECVX_MERC_UNSUPPORTED,
    RECVX_MERC_REQUIRED,
    RECVX_MERC_BAG_FULL
} RecvxMercStatus;

/* Single game-thread consumer. No implicit replay after a partial failure.
 * A run spans room changes. Detach the sink before destroying its context. */
typedef struct RecvxMercSink {
    void *context;
    RecvxMercStatus (*begin)(void *context, const RecvxMercRun *run);
    RecvxMercStatus (*step)(void *context, const RecvxMercStep *step);
    void (*retire)(void *context, uint64_t run_id);
} RecvxMercSink;

typedef enum RecvxMercPhase {
    RECVX_MERC_IDLE, RECVX_MERC_LOADING, RECVX_MERC_ACTIVE,
    RECVX_MERC_DECIDING, RECVX_MERC_EXTRACTED, RECVX_MERC_TIMEOUT, RECVX_MERC_DEAD
} RecvxMercPhase;

typedef enum RecvxMercSupplyKind {
    RECVX_MERC_NONE, RECVX_MERC_AMMO, RECVX_MERC_GREEN_HERB,
    RECVX_MERC_WEAPON, RECVX_MERC_FIRST_AID
} RecvxMercSupplyKind;

typedef struct RecvxMercDrop {
    RecvxMercSupplyKind kind;
    uint8_t weapon, quantity;
    uint32_t ticks; /* Zero on persistent rewards. */
} RecvxMercDrop;

typedef struct RecvxMercObject {
    uint64_t generation;
    uint32_t room; /* Stable mode room key, independent of load generation. */
    uint8_t consumed;
} RecvxMercObject;

typedef struct RecvxMercScore {
    uint64_t base, combo, chest, rescue, extraction, time, total;
    unsigned kills, chain, best_chain, rescues, rate;
    unsigned remaining, elapsed, chain_ticks, chest_ticks;
} RecvxMercScore;

/* Zero-initialize once. Only the sink and room lifecycle functions write.
 * IDs 1..96 ordinary, 97..99 elite, 100 boss. IDs 201..300 are their
 * respective drops. No pointers to actors, inventories or room resources. */
typedef struct RecvxMercGame {
    RecvxMercRun run;
    RecvxMercPhase phase;
    RecvxMercScore score;
    uint64_t serial, room_generation, vote;
    uint32_t room;
    RecvxMercObject objects[RECVX_MERC_EXIT + 1];
    RecvxMercDrop drops[RECVX_MERC_KILL_LIMIT];
} RecvxMercGame;

RecvxMercSink recvx_merc_sink(RecvxMercGame *game);
/* Call after resource admission. A new room revokes all old bindings. */
RecvxMercStatus recvx_merc_enter(RecvxMercGame *game, uint64_t run_id,
    uint32_t room, uint64_t generation);
RecvxMercStatus recvx_merc_bind(RecvxMercGame *game, uint64_t run_id,
    uint64_t room_generation, unsigned id, uint64_t generation);
unsigned recvx_merc_time_rate(unsigned kills);
/* Layout streams are disjoint from the per-target supply draws. */
unsigned recvx_merc_pillar_layout(const RecvxMercRun *run);
unsigned recvx_merc_rescue_layout(const RecvxMercRun *run);
RecvxMercFighter recvx_merc_contact(const RecvxMercRun *run, unsigned index);
int recvx_merc_rescue_available(const RecvxMercGame *game, unsigned id);
/* Frozen preview and final settlement use the same calculation. */
RecvxMercScore recvx_merc_preview(const RecvxMercGame *game);
const char *recvx_merc_grade(const RecvxMercGame *game);

#ifdef __cplusplus
}
#endif
#endif
