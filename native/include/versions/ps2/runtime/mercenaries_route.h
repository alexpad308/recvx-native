#ifndef RECVX_PS2_MERCENARIES_ROUTE_H
#define RECVX_PS2_MERCENARIES_ROUTE_H

#include "game/mercenaries.h"
#include "versions/ps2/runtime/player_appearance.h"
#include "versions/ps2/runtime/room_resource.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Finite ammo. Item words use the original upper item / lower quantity layout.
 * Slot 1 stays with AllItemInit for the selected SYS player. */
typedef struct RecvxMercKit {
    RecvxMercFighter fighter;
    RecvxPlayerAppearance appearance;
    unsigned weapon;
    uint32_t items[8];
} RecvxMercKit;
const RecvxMercKit *recvx_merc_kit(RecvxMercFighter fighter);

typedef enum RecvxMercScenario {
    RECVX_MERC_TRAVEL, RECVX_MERC_ARENA
} RecvxMercScenario;

typedef struct RecvxMercZone {
    unsigned objective, atr, type;
} RecvxMercZone;
enum {
    RECVX_MERC_ZONE_COUNT = 4, RECVX_MERC_ARENA_CAPACITY = RECVX_MERC_ROOM_TARGETS,
    RECVX_MERC_FORWARD = 401, RECVX_MERC_BACK = 402
};
typedef struct RecvxMercArena {
    unsigned stage, room, position, text_entry, chapter;
    unsigned first, enemies, models[RECVX_MERC_ARENA_CAPACITY];
    unsigned record, floor;
    RecvxMercZone zones[RECVX_MERC_ZONE_COUNT];
    float radar_x, radar_z, scale;
    unsigned actor_id, death_bits[RECVX_MERC_ARENA_CAPACITY];
    unsigned reserves; /* Local ETTY mask. Each slot is admitted at most once. */
} RecvxMercArena;

const RecvxMercArena *recvx_merc_arena(RecvxMercMap map);
const RecvxMercArena *recvx_merc_room(RecvxMercMap map, unsigned key);
const RecvxMercArena *recvx_merc_link(RecvxMercMap map, unsigned key, unsigned direction);
unsigned recvx_merc_targets(RecvxMercMap map);
unsigned recvx_merc_room_count(RecvxMercMap map);

/* Private practice scenario. No SAVEFILE or Battle score writer. */
typedef struct RecvxMercRoute {
    RecvxMercGame game;
    RecvxMercScenario scenario;
    unsigned destination, position, pending_link;
    RecvxMercZone zones[RECVX_MERC_ZONE_COUNT]; /* Published with the room generation. */
    unsigned slots[RECVX_MERC_ARENA_CAPACITY];
    /* Fixed RDX anchor, independent of actor movement or slot reuse. */
    struct { unsigned id, ticks; float x, y, z; int hp; } radio;
    struct { float x, z; int floor; } ground[RECVX_MERC_KILL_LIMIT];
    struct { uint16_t hp; uint8_t saved, released; } survivor[RECVX_MERC_KILL_LIMIT];
    struct { unsigned mask, pc, age, warning; } wave;
    unsigned char scenario_data[1024]; /* Borrowed only by the current event runtime. */
    RecvxMercStatus failure;
    uint64_t failed_serial;
} RecvxMercRoute;

typedef struct RecvxMercDoor {
    unsigned room, position, type, attributes;
} RecvxMercDoor;

/* Before player placement, configure only this generation's mutable copy. */
RecvxMercStatus recvx_merc_arena_layout(const RecvxMercRoute *route, RecvxRoomRuntimeView *view);

/* The caller owns one zeroed route per game session. Loadout is a plan
 * for the existing player inventory owner, never a second live bag. */
RecvxMercStatus recvx_merc_route_start(RecvxMercRoute *route,
    const RecvxMercRun *run, RecvxMercScenario scenario, uint32_t standard_item, uint32_t loadout[12]);
RecvxMercStatus recvx_merc_route_arrive(RecvxMercRoute *route, uint64_t run_id,
    unsigned stage, unsigned room, unsigned room_case, unsigned position,
    const RecvxRoomRuntimeView *view);
/* Resolve on an actual door press. Commit departure only after the
 * original destination/door owner accepted this request. */
RecvxMercStatus recvx_merc_route_door(const RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned atr, RecvxMercDoor *door);
RecvxMercStatus recvx_merc_route_depart(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned atr);
/* Prepare the pickup before submitting the frame. Full bag or cancellation
 * means no pickup event. Only the step commits, along with any kills. */
RecvxMercStatus recvx_merc_route_pickup_plan(const RecvxMercRoute *route,
    unsigned drop_id, const uint32_t items[12], uint32_t prepared[12]);
RecvxMercStatus recvx_merc_route_step(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, const RecvxMercStep *step, uint32_t items[12]);
/* Game-thread observer for the unranked practice route. Objective 0
 * means no interaction. Enemy events come from actor facts in source order. */
RecvxMercStatus recvx_merc_route_observe(RecvxMercRoute *route,
    const RecvxRoomRuntimeView *view, unsigned objective, int died, uint32_t items[12], int hp);
void recvx_merc_route_retire(RecvxMercRoute *route, uint64_t run_id);

#ifdef __cplusplus
}
#endif
#endif
