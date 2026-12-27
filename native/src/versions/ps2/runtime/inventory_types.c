#include "versions/ps2/runtime/inventory_types.h"
#include "versions/ps2/runtime/item_tables.h"
#include "versions/ps2/runtime/inventory_context_use.h"
#include "versions/ps2/runtime/player_health.h"
#include <math.h>

int recvx_ps2_inventory_file_scroll(const RecvxInventoryFileScroll *input,
                                   int reading, int last_page,
                                   RecvxInventoryFileScroll *output)
{
    if (!input || !output || (reading != 0 && reading != 1) ||
        (last_page != 0 && last_page != 1) || input->scroll > 4u ||
        !isfinite(input->x) || !isfinite(input->tab_x) ||
        !isfinite(input->move))
        return 2;
    const int moves = !(input->archive_flags & 0x800u) && input->scroll &&
        (input->scroll <= 2u || !input->read_mode);
    if (moves && (input->move <= 0 || input->move > 1280))return 2;
    RecvxInventoryFileScroll next = *input;
    if (next.archive_flags & 0x800u) {
        if (reading) return 1;
        if (!next.wait) {
            next.archive_flags &= ~0x800u;
            next.input_wait = 2;
        } else --next.wait;
    } else if (next.scroll) {
        if (next.scroll <= 2u || !next.read_mode) {
            const float delta = (next.scroll & 1u) ? -next.move : next.move;
            next.x += delta; next.tab_x += delta; next.move += next.move;
        }
        if (next.scroll <= 2u && next.move > 640) {
            if (next.scroll == 1u) {
                next.x = 708; next.tab_x = 1200;
                if (last_page) {
                    next.tab_attributes |= 0x24u; next.tab_color |= 8u;
                    next.tab_brightness = 0.4f;
                }
                next.scroll = 3;
            } else {
                next.x = -572; next.tab_x = -80; next.scroll = 4;
            }
            next.archive_flags |= 0x800u;
            next.wait = 8; next.move = 10;
            next.page_attributes &= ~0x20u;
        } else if ((next.scroll == 3u && next.x < 0) ||
                   (next.scroll == 4u && next.x > 0)) {
            if (next.scroll == 3u) {
                next.archive_flags &= ~4u;
                next.status_flags &= ~0x40u;
                next.input_wait = 2;
            }
            next.x = 68; next.tab_x = 560;
            next.scroll = 0; next.move = 10;
        }
    }
    if (!isfinite(next.x) || !isfinite(next.tab_x) || !isfinite(next.move)) return 2;
    *output = next;
    return 0;
}

int recvx_ps2_inventory_file_page(unsigned file, unsigned page,
                                 const uint32_t *event_flags, size_t word_count,
                                 RecvxInventoryFilePage *output)
{
    static const uint16_t last[24] = {
        13, 4, 4, 5, 5, 7, 3, 6, 8, 4, 4, 13,
        1, 1, 6, 7, 9, 5, 4, 4, 6, 11, 7, 6
    };
    static const uint16_t header[24] = {
        0, 14, 19, 24, 30, 36, 44, 48, 55, 64, 69, 74,
        88, 90, 92, 99, 107, 117, 123, 128, 133, 140, 152, 160
    };
    static const uint16_t wallpaper[24] = {
        159, 157, 151, 148, 150, 153, 158, 151, 147, 146, 146, 146,
        155, 154, 152, 147, 147, 156, 149, 149, 148, 149, 152, 152
    };
    if (!output || file >= 24) return 2;
    unsigned reduction = 0;
    if (!file) {
        static const unsigned bits[5] = {0x199, 0x2b, 0x129, 0xe0, 0x96};
        static const unsigned reductions[5] = {0, 1, 2, 4, 6};
        if (!event_flags || word_count <= 0x199u / 32u) return 1;
        reduction = 7;
        for (unsigned index = 0; index < 5; ++index) {
            if (event_flags[bits[index] / 32u] & (0x80000000u >> (bits[index] & 31u))) {
                reduction = reductions[index];
                break;
            }
        }
    }
    const unsigned last_page = (last[file] & 15u) - reduction;
    if (page > last_page) return 2;
    const RecvxInventoryFilePage prepared = {
        wallpaper[file], (uint16_t)(280u + header[file] + page), (uint16_t)last_page
    };
    *output = prepared;
    return 0;
}

int recvx_ps2_us_inventory_main_label(unsigned index, unsigned visual_state,
                                     RecvxInventoryCommandOptionSprite *result)
{
    static const uint16_t uv[3][4][4] = {
        {{200, 212, 228, 220}, {228, 212, 256, 220},
         {200, 220, 228, 228}, {228, 220, 256, 228}},
        {{62, 140, 90, 148}, {90, 140, 118, 148},
         {118, 140, 146, 148}, {146, 140, 174, 148}},
        {{200, 136, 228, 144}, {228, 136, 256, 144},
         {200, 144, 228, 152}, {228, 144, 256, 152}}
    };
    if (!result || index >= 4u || visual_state >= 3u) return 1;
    const RecvxInventoryCommandOptionSprite prepared = {
        (uint16_t)(16u + index * 68u), 20, 56, 16,
        uv[visual_state][index][0], uv[visual_state][index][1],
        uv[visual_state][index][2], uv[visual_state][index][3],
        (uint8_t)index, (uint8_t)(visual_state != 0), {0.7f, 0.7f, 0.7f, 1.0f}
    };
    *result = prepared;
    return 0;
}

int recvx_ps2_inventory_file_close(uint32_t mode, uint32_t *prepared)
{
    if (!prepared) return 2;
    if (mode & 0x400u) return 1;
    *prepared = mode & ~0xf80u;
    return 0;
}

int recvx_ps2_control3d_prepare(uint32_t flags, RecvxInventoryControl3D *output)
{
    if (!output) return 2;
    const RecvxInventoryControl3D prepared = {
        flags, flags & 0x4000u, flags & 0x10u, flags & 0x800u, flags & 0x100u
    };
    *output = prepared;
    return 0;
}

int recvx_ps2_us_inventory_close_flags(const RecvxInventoryCloseFlags *input,
                                      RecvxInventoryCloseFlags *output)
{
    if (!input || !output || !(input->status & 0x80000u) ||
        (input->tasks & 0x200u)) return 2;
    if (input->check & 0xau) return 1;
    RecvxInventoryCloseFlags prepared = *input;
    prepared.callback &= ~0x1e0010u;
    prepared.tasks = (prepared.tasks | 0x200u) & ~0x80u;
    prepared.state &= ~8u;
    prepared.check &= 0xf0u;
    prepared.game |= 4u;
    prepared.pad_press = 0;
    prepared.special = (prepared.callback & 4u) ? prepared.special | 0xccu : UINT32_MAX;
    prepared.status &= ~0x200u;
    *output = prepared;
    return 0;
}

int recvx_ps2_us_inventory_health(int32_t hp, uint32_t player_status,
                                 unsigned *health)
{
    if (!health)
        return 1;
    unsigned staged = hp >= 120 ? 0u : hp >= 60 ? 1u : hp >= RECVX_HP_ORANGE_MIN ? 2u : 3u;
    if (player_status & RECVX_POISON_MASK)
        staged = 4u;
    *health = staged;
    return 0;
}

int recvx_ps2_us_inventory_health_sprite(unsigned health,
                                        RecvxInventoryStatusSprite *result)
{
    static const uint16_t coordinates[5][4] = {
        {108, 164, 142, 174},
        {142, 164, 176, 174},
        {108, 174, 142, 184},
        {142, 174, 176, 184},
        {176, 174, 210, 184},
    };
    if (!result || health >= 5u)
        return 1;
    const RecvxInventoryStatusSprite staged = {
        324, 186, 68, 20,
        coordinates[health][0], coordinates[health][1],
        coordinates[health][2], coordinates[health][3], 2, 1.0f
    };
    *result = staged;
    return 0;
}

int recvx_ps2_us_inventory_close_center(unsigned center, float x, float y,
                                       float *target_x, float *target_y,
                                       float *delta_x, float *delta_y)
{
    if (!target_x || !target_y || !delta_x || !delta_y || center == 0 ||
        center >= 12 || !isfinite(x) || !isfinite(y) ||
        !isfinite(*target_x) || !isfinite(*target_y) ||
        (center == 3 && !isfinite(*delta_y)) ||
        target_x == target_y || target_x == delta_x || target_x == delta_y ||
        target_y == delta_x || target_y == delta_y || delta_x == delta_y)
        return 1;
    float horizontal = *target_x, vertical = *target_y;
    switch (center) {
    case 1: vertical = -80; break;
    case 2: horizontal = -448; break;
    case 3: horizontal = 640; break;
    case 4: horizontal = 808; break;
    case 5: horizontal = 644; break;
    case 6: vertical = 484; break;
    case 8: horizontal = -380; break;
    case 9: horizontal = 644; break;
    case 10: vertical = -384; break;
    case 11: horizontal = 660; break;
    default: break;
    }
    const float horizontal_delta = horizontal - (center == 3 ? 352.0f : x);
    const float vertical_delta = center == 3 ? *delta_y : vertical - y;
    if (!isfinite(horizontal_delta) || !isfinite(vertical_delta))
        return 1;
    *target_x = horizontal;
    *target_y = vertical;
    *delta_x = horizontal_delta;
    *delta_y = vertical_delta;
    return 0;
}

int recvx_ps2_us_inventory_character_sprite(unsigned index, unsigned player,
                                            RecvxInventoryStatusSprite *result)
{
    if (!result || index >= 10 || player >= 4)
        return 1;
    RecvxInventoryStatusSprite staged;
    if (recvx_ps2_us_inventory_status_sprite(index, &staged))
        return 1;
    if (index == 0) {
        staged.u0 = (uint16_t)(player * 44);
        staged.u1 = (uint16_t)(staged.u0 + 44);
    } else if (index == 1) {
        staged.v0 = (uint16_t)(player * 10);
        staged.v1 = (uint16_t)(staged.v0 + 10);
    } else if (index == 2) {
        staged.u0 = (uint16_t)((player & 1u) * 70);
        staged.u1 = (uint16_t)(staged.u0 + 70);
        staged.v0 = (uint16_t)(44 + (player / 2u) * 30);
        staged.v1 = (uint16_t)(staged.v0 + 30);
    } else if (index == 3) {
        staged.u0 = (uint16_t)(116 + (player & 1u) * 42);
        staged.u1 = (uint16_t)(staged.u0 + 42);
        staged.v0 = (uint16_t)(116 + (player / 2u) * 24);
        staged.v1 = (uint16_t)(staged.v0 + 24);
    } else if (index == 4) {
        staged.u0 = (uint16_t)(140 + (player & 1u) * 40);
        staged.u1 = (uint16_t)(staged.u0 + 40);
        staged.v0 = (uint16_t)(44 + (player / 2u) * 36);
        staged.v1 = (uint16_t)(staged.v0 + 36);
    }
    *result = staged;
    return 0;
}

int recvx_ps2_us_inventory_status_sprite(unsigned index,
                                         RecvxInventoryStatusSprite *result)
{
    static const RecvxInventoryStatusSprite sprites[10] = {
        {72, 40, 88, 88, 0, 0, 44, 44, 2, 1.0f},
        {72, 132, 88, 20, 176, 0, 220, 10, 2, 1.0f},
        {168, 52, 140, 60, 0, 44, 70, 74, 2, 0.8f},
        {74, 160, 84, 48, 116, 116, 158, 140, 2, 1.0f},
        {320, 40, 80, 72, 140, 44, 180, 80, 2, 1.0f},
        {168, 40, 36, 12, 0, 104, 18, 110, 2, 0.8f},
        {168, 120, 128, 12, 70, 104, 134, 110, 2, 0.8f},
        {296, 120, 104, 12, 18, 104, 70, 110, 2, 0.8f},
        {204, 40, 104, 12, 18, 104, 70, 110, 2, 0.8f},
        {168, 132, 232, 76, 0, 110, 116, 148, 2, 0.8f},
    };
    if (!result || index >= 10)
        return 1;
    *result = sprites[index];
    return 0;
}

int recvx_ps2_us_inventory_palette_bank(unsigned color, unsigned *bank,
                                       int *change_bank)
{
    if (!bank || !change_bank || color > 0xffu)
        return 1;
    switch (color & 0xdfu) {
    case 0x01u: *bank = 6; *change_bank = 1; break;
    case 0x02u: *bank = 7; *change_bank = 1; break;
    case 0x04u: *bank = 10; *change_bank = 1; break;
    case 0x10u: *bank = 9; *change_bank = 1; break;
    case 0x08u:
    case 0x40u:
    case 0x80u: *bank = 0; *change_bank = 0; break;
    default: *bank = 0; *change_bank = 0; break;
    }
    return 0;
}

int recvx_ps2_inventory_label_tick(const RecvxInventoryLabel *input,
    RecvxInventoryLabel *output, unsigned *animation)
{
    static const unsigned frames[3][5]={{5,6,7,8,9},{14,13,12,11,10},{19,18,17,16,15}};
    if(!input || !output || !animation || input->target>2u || input->group>2u ||
        input->frame>4u || (input->direction!=0u && input->direction!=1u && input->direction!=255u) ||
        input->wait>2u || (input->direction==255u && !input->frame))return 1;
    RecvxInventoryLabel next=*input;
    if(next.wait && next.direction) {
        --next.wait;
        if(!next.wait) {
            next.frame=(uint8_t)(next.frame+next.direction);
            if(next.frame>4u) {
                next.frame=4;next.direction=255;next.group=next.target;
            }
            next.wait=1;
            if(!next.frame)next.direction=0;
        }
    }
    *animation=frames[next.group][next.frame];*output=next;
    return 0;
}

int recvx_ps2_inventory_inspection_shutter(unsigned mode, uint32_t flags,
    int horizontal, int vertical, unsigned model_ready,
    uint32_t *next_flags, int *next_horizontal, int *next_vertical, unsigned *sound)
{
    if ((mode!=1u && mode!=8u) || model_ready>1u || !next_flags || !sound ||
        !next_horizontal || !next_vertical || next_horizontal==next_vertical ||
        (flags&0x30000u)==0x30000u || horizontal<0 || horizontal>23 || vertical<0 || vertical>46)
        return 1;
    unsigned request=0;
    if(flags&0x30000u) {
        flags|=0x40u;
        if(recvx_ps2_us_inventory_shutter_step(horizontal,vertical,(flags&0x20000u)!=0,
                &horizontal,&vertical))return 1;
        if((flags&0x10000u) && !horizontal && !vertical) {
            flags=(flags|0x4000u)&~0x18000u;
            if(!(flags&0x10000000u))flags&=~0x40u;
        } else if((flags&0x20000u) && horizontal==23 && vertical==46) {
            request=9;
            flags=(flags|0x8000u)&~0x24000u;
        }
    }
    /* Model_Read_Set follows SpriteUV in StatusMain. Resource readiness alone
     * cannot expose the inspection model before the closed-shutter gate. */
    if(mode==8u && model_ready && (flags&0x8000u) && (flags&0x200000u))
        flags=(flags|0x10010u)&~0x208080u;
    *next_flags=flags;*next_horizontal=horizontal;*next_vertical=vertical;*sound=request;
    return 0;
}

int recvx_ps2_us_inventory_shutter_step(int horizontal, int vertical, int closing,
                                      int *next_horizontal, int *next_vertical)
{
    if (!next_horizontal || !next_vertical || next_horizontal == next_vertical ||
        horizontal < 0 || horizontal > 23 || vertical < 0 || vertical > 46 ||
        (closing != 0 && closing != 1))
        return 1;
    if (closing) {
        horizontal = horizontal < 19 ? horizontal + 4 : 23;
        vertical = vertical < 38 ? vertical + 8 : 46;
    } else {
        horizontal = horizontal > 4 ? horizontal - 4 : 0;
        vertical = vertical > 8 ? vertical - 8 : 0;
    }
    *next_horizontal = horizontal;
    *next_vertical = vertical;
    return 0;
}

int recvx_ps2_us_inventory_cursor_position(unsigned slot, uint16_t item_type,
                                          uint32_t callback_flags, float *x, float *y)
{
    if (!x || !y || x == y || slot == 0 || slot > 11)
        return 1;
    float horizontal, vertical;
    if (slot == 1) {
        horizontal = (callback_flags & 0x180000u) ? 4.0f : 88.0f;
        vertical = -76.0f;
    } else {
        const unsigned display_slot = (item_type & 0x100u) ? slot & ~1u : slot;
        horizontal = 20.0f + (float)((display_slot & 1u) * 68u);
        vertical = 4.0f + (float)(((display_slot / 2u) - 1u) * 48u);
    }
    *x = horizontal;
    *y = vertical;
    return 0;
}

int recvx_ps2_us_inventory_panel_items(const uint32_t *items, size_t count,
                                      uint32_t *standard, uint32_t *equipment)
{
    if (!items || count < 2 || !standard || !equipment || standard == equipment ||
        items[0] >= count)
        return 1;
    const uint32_t special_word = items[1];
    const uint32_t equipped_word = items[0] ? items[items[0]] : 0;
    *standard = special_word;
    *equipment = equipped_word;
    return 0;
}

int recvx_ps2_us_inventory_grid_position(unsigned slot, float *x, float *y)
{
    if (!x || !y || slot < 2u || slot > 11u)
        return 1;
    *x = 24.0f + (float)((slot - 2u) & 1u) * 68.0f;
    *y = 8.0f + (float)((slot - 2u) / 2u) * 48.0f;
    return 0;
}

/* Shared immutable tables are generated from pinned PS2 item.c. */
#define ps2_us_item_types recvx_source_inventory_item_types
#define ps2_us_item_max recvx_source_inventory_item_max

const uint16_t *recvx_ps2_us_inventory_item_types(size_t *count)
{
    if (count)
        *count = sizeof(ps2_us_item_types) / sizeof(ps2_us_item_types[0]);
    return ps2_us_item_types;
}

static int pickup_plan(const RecvxInventoryHerbPickup *input,
    RecvxInventoryHerbPickup *output, RecvxInventoryPickupEffects *effects,
    const RecvxInventoryPickupContext *context)
{
    return recvx_inventory_context_pickup_plan(input,context,output,effects);
}
int recvx_ps2_us_herb_pickup_plan(const RecvxInventoryHerbPickup *input,
    RecvxInventoryHerbPickup *output,RecvxInventoryPickupEffects *effects)
{
    const RecvxInventoryPickupContext context={21u,0,0,0,0,0};
    return pickup_plan(input,output,effects,&context);
}
int recvx_ps2_us_handgun_ammo_pickup_plan(const RecvxInventoryHerbPickup *input,
    RecvxInventoryHerbPickup *output,RecvxInventoryPickupEffects *effects)
{
    const RecvxInventoryPickupContext context={12u,0,0,0,0,0};
    return pickup_plan(input,output,effects,&context);
}
int recvx_ps2_us_item_pickup_plan(const RecvxInventoryHerbPickup *input,
    const RecvxInventoryPickupContext *context,RecvxInventoryHerbPickup *output,
    RecvxInventoryPickupEffects *effects) {
    return pickup_plan(input,output,effects,context);
}

/* The source ItemSort terminal scan requires a non-priority cell. */
static int inventory_sort_input(const uint32_t items[12])
{
    unsigned priority_count = 0;
    for (unsigned index = 2; index < 12; ++index) {
        const unsigned id = (items[index] >> 16) & 255u;
        if (id >= 156u) return 1;
        if (ps2_us_item_types[id] & 0x100u) ++priority_count;
    }
    /* Original terminal scan assumes a non-priority word among the ten cells.
     * Retain the existing malformed rejection before any source writes. */
    if (priority_count == 10u) return 2;
    return 0;
}

int recvx_ps2_us_inventory_sort(const uint32_t *items, size_t count,
                               uint8_t check, uint32_t prepared[12], unsigned *boundary)
{
    if (!items || count < 12 || !prepared || !boundary ||
        items[0] > 11) return 2;
    uint32_t staged[12];
    for (unsigned index = 0; index < 12; ++index) staged[index] = items[index];
    const int validity = inventory_sort_input(staged);
    if (validity) return validity;
    unsigned next_boundary;
    const int result = recvx_source_inventory_sort(staged, check, &next_boundary);
    if (result) return result;
    for (unsigned index = 0; index < 12; ++index) prepared[index] = staged[index];
    *boundary = next_boundary;
    return 0;
}

int recvx_ps2_us_inventory_erase(const uint32_t *items, size_t count,
                                unsigned slot, uint8_t check,
                                uint32_t prepared[12], unsigned *boundary)
{
    if (!items || count < 12 || !prepared || !boundary || slot < 1 || slot > 11 ||
        items[0] > 11) return 2;
    uint32_t staged[12];
    for (unsigned index = 0; index < 12; ++index) staged[index] = items[index];
    unsigned next_boundary = *boundary;
    /* Validate the post-erase sort range only when source EraseItem reaches
     * ItemSort. Preserve its early-return behavior for all other slots. */
    if (slot < staged[0]) {
        const uint32_t erased = staged[slot];
        staged[slot] = 0;
        const int validity = inventory_sort_input(staged);
        if (validity) return validity;
        staged[slot] = erased;
    }
    const int result = recvx_source_inventory_erase(staged, slot, check, &next_boundary);
    if (result) return result;
    for (unsigned index = 0; index < 12; ++index) prepared[index] = staged[index];
    *boundary = next_boundary;
    return 0;
}

int recvx_ps2_us_inventory_item_max(uint16_t item_id, uint16_t *value)
{
    if (!value || item_id >= sizeof(ps2_us_item_max) / sizeof(ps2_us_item_max[0]))
        return 1;
    *value = ps2_us_item_max[item_id];
    return 0;
}

int recvx_ps2_us_inventory_cure_value(uint16_t item_id, uint8_t *value)
{
    static const uint8_t curedata[10] = {4, 1, 0, 16, 2, 4, 17, 18, 3, 20};
    if (!value || item_id < 20 || item_id >= 30)
        return 1;
    *value = curedata[item_id - 20];
    return 0;
}

int recvx_ps2_us_inventory_display_step(uint16_t item_id, unsigned current_slot,
                                        unsigned *next_slot)
{
    if (!next_slot || item_id >= 156 || current_slot < 2 || current_slot > 11)
        return 1;
    *next_slot = current_slot + ((ps2_us_item_types[item_id] & 0x100u) ? 2u : 1u);
    return 0;
}

int recvx_ps2_us_inventory_icon(uint16_t item_id, RecvxInventoryIcon *icon)
{
    uint16_t item_number, item;
    const uint16_t type = item_id < sizeof(ps2_us_item_types) / sizeof(ps2_us_item_types[0])
        ? ps2_us_item_types[item_id] : 0;
    if (!icon || item_id >= sizeof(ps2_us_item_types) / sizeof(ps2_us_item_types[0]) ||
        (item_id != 0 && type == 0))
        return 1;
    item_number = item_id;
    switch (item_id) {
    case 30: item_number = 13; break;
    case 63:
    case 128:
    case 129: item_number = 41; break;
    case 130: item_number = 35; break;
    case 136: item_number = 47; break;
    case 138: item_number = 48; break;
    case 142: item_number = 128; break;
    case 143: item_number = 49; break;
    case 144: item_number = 102; break;
    case 145: item_number = 133; break;
    default: break;
    }
    item = item_number;
    if (item > 63)
        item_number = (uint16_t)(item_number - 64);
    if (item < 64) {
        if (item_number && item_number < 4)
            item_number = (uint16_t)(item_number * 2 - 1);
        else if (item_number < 33) {
            if (item_number)
                item_number = (uint16_t)(item_number + 4);
        } else if (item_number == 33 || item_number == 34) {
            item_number = (uint16_t)(item_number + item_number - 33 + 4);
        } else {
            item_number = (uint16_t)(item_number + 6);
        }
    }
    icon->item_id = item_id;
    icon->atlas_u = (uint16_t)((item_number % 7u) * 34u);
    icon->atlas_v = (uint16_t)((item_number / 7u) * 24u);
    icon->height = 24;
    icon->width = (type & 0x100u) ? 68 : 34;
    icon->texture_slot = item < 64 ? 4 : 3;
    return 0;
}

int recvx_ps2_us_inventory_digit(uint8_t digit, RecvxInventoryDigit *result)
{
    if (!result || digit > 11)
        return 1;
    result->digit = digit;
    result->atlas_u = (uint16_t)digit * 12u;
    result->atlas_v = 0;
    result->width = digit == 11 ? 20 : 12;
    result->height = 16;
    return 0;
}

int recvx_ps2_us_inventory_quantity(uint32_t packed_item, uint16_t item_type,
                                    uint16_t item_max, RecvxInventoryQuantity *result)
{
    unsigned bullet;
    unsigned first;
    unsigned second;
    unsigned third;
    unsigned fourth = 0;
    unsigned count;
    unsigned mugen;
    if (!result)
        return 1;
    bullet = packed_item & 0xffffu;
    mugen = ((packed_item >> 16) & 0x800u) != 0;
    if (mugen) {
        const RecvxInventoryQuantity infinite = {{11,0,0,0},1};
        *result = infinite;
        return 0;
    }
    switch (item_type & 0x1800u) {
    case 0x0800u:
        if (bullet > 999u)
            return 1;
        first = bullet / 100u;
        second = (bullet % 100u) / 10u;
        third = bullet % 10u;
        count = 3;
        break;
    case 0x1000u:
        if (item_max < 100u)
            return 1;
        first = bullet / (item_max / 100u);
        if (first > 999u)
            return 1;
        if (!bullet)
            first = 0;
        else if (!first)
            first = 1;
        second = (first % 100u) / 10u;
        third = first % 10u;
        fourth = 10;
        first /= 100u;
        count = 4;
        break;
    default:
        return 1;
    }
    /* BulletSet num4 latches after the first emitted digit. Percent forces
       the units digit; infinity above emits only its final special glyph. */
    const unsigned digits[4] = {first,second,third,fourth};
    RecvxInventoryQuantity next = {{0},0};
    unsigned started = 0;
    for (unsigned index = 0; index < count; ++index) {
        if (count == 4u && index == count - 2u)
            started = 1;
        if (digits[index] || started || index == count - 1u) {
            next.glyphs[next.count++] = (uint8_t)digits[index];
            started = 1;
        }
    }
    *result = next;
    return 0;
}

int recvx_ps2_us_inventory_quantity_for_item(uint32_t packed_item,
                                             RecvxInventoryQuantity *result)
{
    const uint16_t item_id = (uint16_t)((packed_item >> 16) & 0xffu);
    uint16_t item_type;
    uint16_t item_max;
    if (item_id >= sizeof(ps2_us_item_types) / sizeof(ps2_us_item_types[0]) ||
        recvx_ps2_us_inventory_item_max(item_id, &item_max))
        return 1;
    item_type = ps2_us_item_types[item_id];
    return recvx_ps2_us_inventory_quantity(packed_item, item_type, item_max, result);
}

int recvx_ps2_us_inventory_quantity_anchor(uint32_t packed_item,unsigned slot,
    float *x,float *y)
{
    const unsigned item_id=(packed_item>>16)&0xffu;
    if(!x || !y || x==y || !item_id || item_id>=156u || slot<1u || slot>11u)
        return 1;
    float left,top;
    if(slot==1u) {
        left=(ps2_us_item_types[item_id]&0x100u)?24.0f:58.0f;
        top=8.0f;
    } else if(recvx_ps2_us_inventory_grid_position(slot,&left,&top))return 1;
    *x=left;*y=top+32.0f;
    return 0;
}

int recvx_ps2_us_inventory_quantity_bank(uint32_t packed_item,unsigned *bank)
{
    const unsigned id=(packed_item>>16)&0xffu,flags=(packed_item>>16)&0x7000u;
    if(!bank || !id || id>=156u)return 1;
    const unsigned type=ps2_us_item_types[id];
    unsigned color=0;
    if(type&1u) {
        if(id==6u)color=flags==0x1000u?0x10u:flags==0x2000u?1u:flags==0x4000u?2u:4u;
        else if(id==7u)color=flags==0x2000u?1u:4u;
        else color=4u;
    } else if(type&0x56u) {
        color=id==16u?0x10u:(id==17u || id==36u)?1u:id==37u?2u:4u;
    }
    unsigned selected=5;int change=0;unsigned next=0;
    if(recvx_ps2_us_inventory_palette_bank(color,&next,&change))return 1;
    if(change)selected=next;
    *bank=selected;return 0;
}

int recvx_ps2_us_inventory_command_part(unsigned index,
                                       RecvxInventoryCommandPart *result)
{
    static const RecvxInventoryCommandPart parts[4] = {
        {229.0f, 200.0f, 0, 9, 17},
        {229.0f, 38.0f, 0, 9, 17},
        {400.0f, 118.0f, 90, 9, 17},
        {64.0f, 130.0f, 270, 9, 17}
    };
    if (!result || index >= 4u)
        return 1;
    *result = parts[index];
    return 0;
}

int recvx_ps2_us_inventory_command_visual(unsigned index, unsigned cursor,
                                         unsigned maximum,
                                         RecvxInventoryCommandVisual *result)
{
    if (!result || index > maximum || maximum > 4u ||
        recvx_ps2_us_inventory_command_part(index, &result->part))
        return 1;
    result->selected = (uint8_t)(index == cursor);
    return 0;
}

int recvx_ps2_us_inventory_command_sprite(unsigned index,
                                          RecvxInventoryCommandSprite *result)
{
    static const RecvxInventoryCommandSprite sprites[4] = {
        {{229.0f, 200.0f, 0, 9, 17}, 12, 8, 236, 236, 242, 240, 1},
        {{229.0f, 38.0f, 0, 9, 17}, 12, 8, 236, 236, 242, 240, 1},
        {{400.0f, 118.0f, 90, 9, 17}, 12, 8, 236, 236, 242, 240, 1},
        {{64.0f, 130.0f, 270, 9, 17}, 12, 8, 236, 236, 242, 240, 1}
    };
    if (!result || index >= 4u)
        return 1;
    *result = sprites[index];
    return 0;
}

int recvx_ps2_us_inventory_command_option_sprite(unsigned item_type,
                                                 unsigned index,
                                                 unsigned cursor,
                                                 unsigned maximum,
                                                 unsigned flag74,
                                                 RecvxInventoryCommandOptionSprite *result)
{
    static const RecvxInventoryCommandOptionSprite base[5] = {
        {10, 26, 76, 28, 180, 88, 256, 116, 7, 0, {1, 1, 1, 1}},
        {10, 58, 76, 28, 180, 144, 256, 172, 9, 0, {1, 1, 1, 1}},
        {10, 90, 76, 28, 180, 172, 256, 200, 10, 0, {1, 1, 1, 1}},
        {10, 122, 76, 28, 180, 116, 256, 144, 8, 0, {1, 1, 1, 1}},
        {10, 154, 76, 28, 180, 200, 256, 228, 11, 0, {1, 1, 1, 1}}
    };
    if (!result || index >= 5u || cursor > maximum || maximum > 4u || index > maximum ||
        flag74 > 1u)
        return 1;
    *result = base[index];
    if (index == 0)
    {
        result->anim = (item_type & 1u) ? 7u : 8u;
        result->atlas_v = result->anim == 7u ? 88u : 116u;
        result->atlas_v_end = result->anim == 7u ? 116u : 144u;
    }
    else if (index == 4u)
    {
        result->anim = flag74 ? 12u : 11u;
        result->atlas_v = result->anim == 11u ? 200u : 228u;
        result->atlas_v_end = result->anim == 11u ? 228u : 256u;
    }
    result->selected = (uint8_t)(index == cursor);
    if (result->selected) {
        result->color[0] = 0.125f;
        result->color[1] = 0.5f;
        result->color[2] = 1.0f;
        result->color[3] = 1.0f;
    }
    return 0;
}
