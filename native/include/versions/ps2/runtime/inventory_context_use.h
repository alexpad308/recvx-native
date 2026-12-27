#ifndef RECVX_INVENTORY_CONTEXT_USE_H
#define RECVX_INVENTORY_CONTEXT_USE_H
#include <stddef.h>
#include <stdint.h>
#include "versions/ps2/runtime/inventory_types.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Call-scoped scalar projection, never a disk/S_WORK overlay. The caller owns
 * inventory storage and publishes message/close requests before another tick.
 * ItemUse/Use_00 own the admitted healing and non-healing writes. */
typedef struct RecvxInventoryContextUse {
    uint32_t *items;
    size_t item_count;
    unsigned player_base, slot;
    uint16_t item_id, interaction_item;
    uint32_t callback_flags, state_flags, status_flags;
    uint16_t check_flags;
    uint8_t test_mode, stage, room;
    uint8_t floor_valid, floor_items[4];
    uint8_t close_requested, use_result;
    uint16_t message; /* Zero means no message request. */
    int32_t player_hp;
    uint32_t player_status;
    unsigned game_mode;
    int16_t spray_count;
    uint8_t health, previous_health, pulse_initialized, source_executed;
    RecvxInventoryPulse pulse;
    RecvxInventoryHealingPulse healing_pulse;
} RecvxInventoryContextUse;

/* 0: executed source; 1: required owner/family; 2: malformed input.
 * Admission errors do not mutate inputs. Accepted source writes are retained;
 * a later message/resource failure must not roll back this call. */
int recvx_inventory_context_use(RecvxInventoryContextUse *work);

/* Original GetItem calls Use_00 without consuming an inventory slot. All
 * projections are call-scoped; caller publishes original scalar/partial writes
 * even if a later host presentation request fails. */
int recvx_inventory_context_pickup(RecvxInventoryContextUse *work,
    const RecvxInventoryPickupContext *context, uint32_t game_flags,
    uint32_t pad_press, unsigned selection, RecvxInventoryPickupEffects *effects);
int recvx_inventory_context_pickup_plan(const RecvxInventoryHerbPickup *input,
    const RecvxInventoryPickupContext *context, RecvxInventoryHerbPickup *output,
    RecvxInventoryPickupEffects *effects);

/* Source njDrawTextureH vertices in inventory panel coordinates. This derived
 * snapshot has no simulation or texture ownership; reading it never ticks. */
typedef struct RecvxInventoryPulseVertex {
    float x, y, z, u, v;
    uint32_t base_color, offset_color;
} RecvxInventoryPulseVertex;
typedef struct RecvxInventoryPulseDraw {
    unsigned count;
    RecvxInventoryPulseVertex vertices[4];
} RecvxInventoryPulseDraw;
/* One original PulseMain submission: five ordinary strips or one healing
 * strip, plus its untextured backing. Coordinates are panel-local; the host
 * applies the current center at presentation without advancing source work. */
typedef struct RecvxInventoryPulseFrame {
    unsigned strip_count, backing_count, health_animation;
    RecvxInventoryPulseDraw strips[5];
    struct { float x, y; uint32_t color; } backing[4];
} RecvxInventoryPulseFrame;
/* Admission rejection retains outputs. After accepted source execution,
 * original state writes survive a later draw-service rejection (return1). */
int recvx_inventory_context_pulse_main(unsigned health, uint32_t *status_flags,
    RecvxInventoryPulse *pulse, RecvxInventoryHealingPulse *healing,
    RecvxInventoryPulseFrame *frame);
int recvx_inventory_context_pulse_tick(const RecvxInventoryHealingPulse *input,
                                      RecvxInventoryHealingPulse *output,
                                      RecvxInventoryPulseDraw *draw);

/* Original KazariAnim's three static ushort counters, owned by the menu
 * session across ordinary entry/reentry. Frame is a read-only draw result. */
typedef struct RecvxInventoryDecoration {
    uint16_t tick, frame, cycle;
} RecvxInventoryDecoration;
typedef struct RecvxInventoryDecorationFrame {
    unsigned count;
    RecvxInventoryPulseDraw strips[4];
} RecvxInventoryDecorationFrame;
int recvx_inventory_context_decoration_tick(RecvxInventoryDecoration *state,
    RecvxInventoryDecorationFrame *frame);
/* Pure original MultiWindowBack projection; does not tick any menu work.
 * Caller applies the source StatusMain branch predicate before requesting it. */
int recvx_inventory_context_window_back(uint32_t status_flags,
    RecvxInventoryPulseDraw *draw);

/* Original parts_07b[0..5].col RGB, owned by the inventory session. Source
 * fade writes are not clamped; only the renderer converts to its tint range. */
typedef struct RecvxInventoryBackground {
    float rgb[6][3];
} RecvxInventoryBackground;
int recvx_inventory_context_background_init(RecvxInventoryBackground *state);
int recvx_inventory_context_background_tick(uint32_t status_flags,
    RecvxInventoryBackground *state);

#ifdef __cplusplus
}
#endif
#endif
