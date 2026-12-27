#ifndef RECVX_INVENTORY_TYPES_H
#define RECVX_INVENTORY_TYPES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* PS2 US itemdata[].type values from the pinned recvx-decomp snapshot. This
 * is metadata for source-compatible filtering, not a host overlay of ITEM_WORK. */
const uint16_t *recvx_ps2_us_inventory_item_types(size_t *count);
/* Legacy isolated label arithmetic contract; production executes generated
 * NameChangeSet/WindowJyoutai on the existing menu fields. No layout overlay. */
typedef struct RecvxInventoryLabel {
    uint8_t target, group, frame, direction, wait;
} RecvxInventoryLabel;
int recvx_ps2_inventory_label_tick(const RecvxInventoryLabel *input,
    RecvxInventoryLabel *output, unsigned *animation);
/* Generated original GetItem scalar plan. No live mutation/backend effects.
 * Caller must publish message/sound/cancel/equip and insertion atomically
 * before committing output. Direct Use_00 requires the context-use HP/pulse
 * caller instead. 0=prepared, 1=required, 2=malformed. */
typedef struct RecvxInventoryHerbPickup {
    uint32_t game, state, callback, status, pad_press;
    uint32_t items[12];
    unsigned testmode, selection, game_mode;
} RecvxInventoryHerbPickup;
typedef struct RecvxInventoryPickupEffects {
    unsigned message; /* Zero means no message request. */
    unsigned confirmation_sound, cancel;
    unsigned equip_slot; /* Nonzero requests source WeaponSet(slot, slot). */
} RecvxInventoryPickupEffects;
typedef struct RecvxInventoryPickupContext {
    unsigned item_id, stage, room, player, saved_quantity;
    unsigned weapon_set_available; /* Caller can stage/publish WeaponSet and mode3. */
} RecvxInventoryPickupContext;
int recvx_ps2_us_item_pickup_plan(const RecvxInventoryHerbPickup *input,
    const RecvxInventoryPickupContext *context, RecvxInventoryHerbPickup *output,
    RecvxInventoryPickupEffects *effects);
int recvx_ps2_us_herb_pickup_plan(const RecvxInventoryHerbPickup *input,
    RecvxInventoryHerbPickup *output, RecvxInventoryPickupEffects *effects);
/* GetItem item12, getbulletmax={15,30,30,15}, stack limit999. */
int recvx_ps2_us_handgun_ammo_pickup_plan(const RecvxInventoryHerbPickup *input,
    RecvxInventoryHerbPickup *output, RecvxInventoryPickupEffects *effects);
/* ItemSort over slots2..11; preserves the equipment reference and standard
 * item in slots0/1. Input/output may alias. Rejection never publishes output. */
int recvx_ps2_us_inventory_sort(const uint32_t *items, size_t count,
                               uint8_t check, uint32_t prepared[12], unsigned *boundary);
/* boundary is in/out: initialize it to the current sakai. Original EraseItem
 * preserves it when slot >= equipment; ordinary menu refresh sorts later. */
int recvx_ps2_us_inventory_erase(const uint32_t *items, size_t count,
                                unsigned slot, uint8_t check,
                                uint32_t prepared[12], unsigned *boundary);

typedef struct RecvxInventoryCloseFlags
{
    uint32_t tasks, state, callback, special, game, status;
    uint32_t pad_press;
    uint8_t check;
} RecvxInventoryCloseFlags;

typedef struct RecvxInventoryControl3D
{
    uint32_t flags, pt, constant_material, constant_attribute, model_clip;
} RecvxInventoryControl3D;

int recvx_ps2_control3d_prepare(uint32_t flags, RecvxInventoryControl3D *output);
int recvx_ps2_inventory_file_close(uint32_t mode, uint32_t *prepared);

typedef struct RecvxInventoryFilePage
{
    uint16_t wallpaper, message, last_page;
} RecvxInventoryFilePage;

typedef struct RecvxInventoryFileScroll
{
    float x, tab_x, move;
    uint32_t archive_flags, status_flags, tab_attributes, tab_color, page_attributes;
    float tab_brightness;
    unsigned scroll, read_mode, wait, input_wait;
} RecvxInventoryFileScroll;

int recvx_ps2_inventory_file_scroll(const RecvxInventoryFileScroll *input,
                                   int reading, int last_page,
                                   RecvxInventoryFileScroll *output);

int recvx_ps2_inventory_file_page(unsigned file, unsigned page,
                                 const uint32_t *event_flags, size_t word_count,
                                 RecvxInventoryFilePage *output);

int recvx_ps2_us_inventory_close_flags(const RecvxInventoryCloseFlags *input,
                                      RecvxInventoryCloseFlags *output);

/* Source itemdata[].max values for the pinned US PS2 table. */
int recvx_ps2_us_inventory_item_max(uint16_t item_id, uint16_t *value);

/* Use_00 curedata lookup. The index is item_id - 20 and is valid only for
 * item IDs 20..29 in the pinned PS2 US source snapshot. */
int recvx_ps2_us_inventory_cure_value(uint16_t item_id, uint8_t *value);
typedef struct RecvxInventoryIcon
{
    uint16_t item_id;
    uint16_t atlas_u;
    uint16_t atlas_v;
    uint16_t width;
    uint16_t height;
    uint8_t texture_slot;
} RecvxInventoryIcon;

typedef struct RecvxInventoryDigit
{
    uint8_t digit;
    uint16_t atlas_u;
    uint16_t atlas_v;
    uint16_t width;
    uint16_t height;
} RecvxInventoryDigit;

typedef struct RecvxInventoryQuantity
{
    uint8_t glyphs[4];
    uint8_t count;
} RecvxInventoryQuantity;

typedef struct RecvxInventoryCommandPart
{
    float x;
    float y;
    uint16_t angle;
    uint8_t parts_num;
    uint8_t anim;
} RecvxInventoryCommandPart;

typedef struct RecvxInventoryStatusSprite
{
    float x, y;
    uint16_t width, height;
    uint16_t u0, v0, u1, v1;
    uint8_t texture_slot;
    float brightness;
} RecvxInventoryStatusSprite;

int recvx_ps2_us_inventory_health(int32_t hp, uint32_t player_status,
                                 unsigned *health);
int recvx_ps2_us_inventory_health_sprite(unsigned health,
                                        RecvxInventoryStatusSprite *result);
typedef struct RecvxInventoryPulse
{
    float left[5], right[5], target[5];
    uint32_t left_color[5], right_color[5];
    uint32_t left_offset_color[5], right_offset_color[5];
    uint16_t left_u[5], right_u[5];
    uint32_t pulse_flags, fade_flags;
} RecvxInventoryPulse;
int recvx_ps2_us_inventory_pulse_init(unsigned health, RecvxInventoryPulse *result);
int recvx_ps2_us_inventory_pulse_tick(unsigned health, RecvxInventoryPulse *state);

/* Source PulseHealAnim positions and independently owned menu/pulse flags.
 * Completion is consumed by PulseMain before its subsequent PulseInit. */
typedef struct RecvxInventoryHealingPulse
{
    float left, right;
    uint32_t pulse_flags, status_flags;
} RecvxInventoryHealingPulse;
int recvx_ps2_us_inventory_status_sprite(unsigned index,
                                         RecvxInventoryStatusSprite *result);
int recvx_ps2_us_inventory_character_sprite(unsigned index, unsigned player,
                                            RecvxInventoryStatusSprite *result);
/* Source StatusCancel updates existing center targets; untouched axes and
 * center3 vertical delta are retained. All pointer arguments are in/out. */
int recvx_ps2_us_inventory_close_center(unsigned center, float x, float y,
                                       float *target_x, float *target_y,
                                       float *delta_x, float *delta_y);

typedef struct RecvxInventoryCommandVisual
{
    RecvxInventoryCommandPart part;
    uint8_t selected;
} RecvxInventoryCommandVisual;

typedef struct RecvxInventoryCommandSprite
{
    RecvxInventoryCommandPart part;
    uint16_t width;
    uint16_t height;
    uint16_t atlas_u;
    uint16_t atlas_v;
    uint16_t atlas_u_end;
    uint16_t atlas_v_end;
    uint8_t texture_slot;
} RecvxInventoryCommandSprite;

typedef struct RecvxInventoryCommandOptionSprite
{
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
    uint16_t atlas_u;
    uint16_t atlas_v;
    uint16_t atlas_u_end;
    uint16_t atlas_v_end;
    uint8_t anim;
    uint8_t selected;
    float color[4];
} RecvxInventoryCommandOptionSprite;

int recvx_ps2_us_inventory_main_label(unsigned index, unsigned visual_state,
                                     RecvxInventoryCommandOptionSprite *result);

/* Source ItemSet atlas mapping. Returns non-zero for an invalid or empty
 * item; the result is independent of PS2 PARTS/TEXANIM pointer layout. */
int recvx_ps2_us_inventory_icon(uint16_t item_id, RecvxInventoryIcon *icon);
int recvx_ps2_us_inventory_grid_position(unsigned slot, float *x, float *y);
/* Bounded SpriteUV -> Model_Read_Set projection for ordinary CHECK. */
int recvx_ps2_inventory_inspection_shutter(unsigned mode, uint32_t flags,
    int horizontal, int vertical, unsigned model_ready,
    uint32_t *next_flags, int *next_horizontal, int *next_vertical, unsigned *sound);
int recvx_ps2_us_inventory_shutter_step(int horizontal, int vertical, int closing,
                                      int *next_horizontal, int *next_vertical);
int recvx_ps2_us_inventory_cursor_position(unsigned slot, uint16_t item_type,
                                          uint32_t callback_flags, float *x, float *y);
int recvx_ps2_us_inventory_palette_bank(unsigned color, unsigned *bank,
                                       int *change_bank);
int recvx_ps2_us_inventory_panel_items(const uint32_t *items, size_t count,
                                      uint32_t *standard, uint32_t *equipment);
int recvx_ps2_us_inventory_display_step(uint16_t item_id, unsigned current_slot,
                                        unsigned *next_slot);

/* Source parts_20 quantity strip. Entries 0..9 are digits; 10 and 11 are
 * source-defined special glyphs. The atlas is consumed only by the quantity
 * renderer; it is not interchangeable with the item-icon atlas. */
int recvx_ps2_us_inventory_digit(uint8_t digit, RecvxInventoryDigit *result);

/* Source BulletSet quantity expansion. packed_item keeps the source item and
 * flag bits in its upper half and the current bullet/count in its lower half.
 * item_type and item_max are explicit metadata inputs, never host overlays.
 * Only emitted glyphs are returned, with leading zero suppression. Invalid
 * divisors or out-of-atlas values fail without modifying the output. */
int recvx_ps2_us_inventory_quantity(uint32_t packed_item, uint16_t item_type,
                                    uint16_t item_max, RecvxInventoryQuantity *result);

/* Resolve source metadata and expand one inventory word without exposing the
 * backing itemdata table to a caller. */
int recvx_ps2_us_inventory_quantity_for_item(uint32_t packed_item,
                                             RecvxInventoryQuantity *result);
/* ArmsSet/ItemSet anchor followed by BulletSet mode0 offset. Slot1 denotes
 * equipped item, slots2..11 inventory cells. Output remains untouched on error. */
int recvx_ps2_us_inventory_quantity_anchor(uint32_t packed_item, unsigned slot,
    float *x, float *y);
/* BulletSet color flags resolved through StatusMain palette selection. */
int recvx_ps2_us_inventory_quantity_bank(uint32_t packed_item, unsigned *bank);

/* Source parts_10b command-part projection. The angle is consumed by the
 * host rotated-sprite renderer; dynamic ItemCommand option state is separate. */
int recvx_ps2_us_inventory_command_part(unsigned index,
                                       RecvxInventoryCommandPart *result);
int recvx_ps2_us_inventory_command_visual(unsigned index, unsigned cursor,
                                         unsigned maximum,
                                         RecvxInventoryCommandVisual *result);
/* Source parts_10b[11..14] position/angle plus parts_09 TEXANIM frame. */
int recvx_ps2_us_inventory_command_sprite(unsigned index,
                                          RecvxInventoryCommandSprite *result);
/* Source parts_06b[13..17] plus parts_10 TEXANIM. flag74 selects the two
 * event-dependent final option frames. */
int recvx_ps2_us_inventory_command_option_sprite(unsigned item_type,
                                                 unsigned index,
                                                 unsigned cursor,
                                                 unsigned maximum,
                                                 unsigned flag74,
                                                 RecvxInventoryCommandOptionSprite *result);

#ifdef __cplusplus
}
#endif

#endif
