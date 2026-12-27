#include "versions/ps2/runtime/typewriter_menu.h"
#include "versions/ps2/runtime/save_format.h"
#include <string.h>

int recvx_typewriter_print_begin(RecvxTypewriterPrint *state, unsigned room, unsigned player)
{
    static const unsigned length[18] = {28,29,29,28,28,29,29,28,28,29,27,30,28,29,29,29,29,28};
    if (!state || room > 18u || player > 3u) return 0;
    /* A non-typewriter diagnostic room has no source room label. Bound that
     * row to its metadata prefix instead of indexing Type_Space[-1]. */
    *state = (RecvxTypewriterPrint){0,0,(room ? length[room-1] : 14u)-player,6,1,0};
    return 1;
}

int recvx_typewriter_print_tick(RecvxTypewriterPrint *state, unsigned player)
{
    if (!state || player > 3u || state->active > 1u || state->maximum > 30u ||
        state->count > state->maximum+1u || state->timer > 192u) return 0;
    state->sound = 0;
    if (!state->active) return 1;
    if (state->count > state->maximum) { state->active = 0; return 1; }
    state->visible = state->count;
    if (state->timer % 6u == 0u) {
        const unsigned count = state->count;
        if (count > 2u && count != (player ? 9u : 10u) && count != (player ? 13u : 14u))
            state->sound = count == (player ? 8u : 9u) || count == (player ? 12u : 13u) ?
                0x80000243u : 0x80000242u;
        ++state->count;
    } else if (state->count >= state->maximum) {
        state->sound = 0x80000244u;
        ++state->count;
    }
    ++state->timer;
    return 1;
}

unsigned recvx_typewriter_save_room(unsigned stage, unsigned room)
{
    static const unsigned rooms[18] = {1,108,311,500,604,709,722,904,914,
        4,921,600,724,404,804,304,702,207};
    for (unsigned i = 0; i < 18; ++i)
        if (stage * 100u + room == rooms[i]) return i + 1u;
    return 0;
}

int recvx_typewriter_row(const RecvxSaveSlotInfo *slot, unsigned printing,
    unsigned visible, RecvxTypewriterRow *output)
{
    if (!slot || !output || printing > 1u || slot->player > 3u ||
        slot->save_room > 18u || slot->save_count > 99u || !recvx_story_mode_valid(slot->game_mode) ||
        visible > 31u) return 0;
    RecvxTypewriterRow row = {0};
    const unsigned player = slot->player;
    const uint32_t color = slot->game_mode == 1u ? 0xff20ff20u :
        slot->game_mode == 2u ? 0xffff2020u :
        slot->game_mode == RECVX_SAVE_HARD ? 0xffb49affu : 0xffffffffu;
    RecvxTypewriterPrint state = {0};
    if (!recvx_typewriter_print_begin(&state,slot->save_room,player)) return 0;
    if (!printing || visible >= 3u) {
        const unsigned count = printing && visible <= 8u-player ? visible-2u : 0u;
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_MESSAGE,132,208u+player,count,color};
        /* The pinned function submits this full name twice after the prefix. */
        if (printing && visible >= 9u-player)
            row.commands[row.count++] = row.commands[0];
    }
    if (!printing || visible >= 9u-player)
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_MARKER,230,15,0,color};
    if (!printing || visible >= 11u-player)
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_FONT,262,16u+slot->save_count/10u,0,color};
    if (!printing || visible >= 12u-player)
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_FONT,288,16u+slot->save_count%10u,0,color};
    if (!printing || visible >= 13u-player)
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_MARKER,320,15,0,color};
    if (slot->save_room && (!printing || visible >= 15u-player)) {
        const unsigned count = printing && visible < state.maximum ? visible-(14u-player) : 0u;
        row.commands[row.count++] = (RecvxTypewriterRowCommand){RECVX_TYPEWRITER_ROW_MESSAGE,352,215u+slot->save_room,count,color};
    }
    *output = row;
    return 1;
}

int recvx_typewriter_menu_open(RecvxTypewriterMenu *menu, unsigned loading,
    unsigned selected, const RecvxSaveSlotInfo *slots)
{
    if (!menu || !slots || loading > 1u || selected >= RECVX_TYPEWRITER_SLOTS) return 0;
    RecvxTypewriterMenu staged = {0};
    staged.loading = loading;
    staged.menu_sound = -1;
    staged.selected = selected;
    staged.top = selected > 4u ? selected - 4u : 0u;
    memcpy(staged.slots, slots, sizeof(staged.slots));
    *menu = staged;
    return 1;
}

int recvx_typewriter_menu_tick(RecvxTypewriterMenu *menu, uint32_t on, uint32_t press)
{
    if (!menu || menu->selected >= RECVX_TYPEWRITER_SLOTS || menu->top > RECVX_TYPEWRITER_SLOTS-RECVX_TYPEWRITER_ROWS ||
        menu->selected < menu->top || menu->selected >= menu->top + 5u ||
        menu->choice > 1u || menu->phase > RECVX_TYPEWRITER_PRINTING) return 0;
    menu->menu_sound = -1;
    /* Consume the request's confirm edge only after physical release. */
    if (!menu->released) {
        if (!(on & 0x180fu) && !(press & 0x180fu)) menu->released = 1;
        return 1;
    }
    if (menu->phase == RECVX_TYPEWRITER_PRINTING) {
        if (!recvx_typewriter_print_tick(&menu->printing, menu->slots[menu->selected].player)) return 0;
        if (!menu->printing.active) { menu->phase = RECVX_TYPEWRITER_SUCCESS; menu->timer = 20; }
    } else if (menu->phase == RECVX_TYPEWRITER_SUCCESS) {
        if (menu->timer) --menu->timer;
        else menu->phase = RECVX_TYPEWRITER_FINISHED;
    } else if (menu->phase == RECVX_TYPEWRITER_TRANSFER) {
        if (menu->timer) --menu->timer;
    } else if (menu->phase == RECVX_TYPEWRITER_ERROR) {
        if (press & 0x1800u) { menu->phase = RECVX_TYPEWRITER_SELECT; menu->menu_sound = 3; }
    } else if (menu->phase == RECVX_TYPEWRITER_CONFIRM) {
        if (press & 3u) { menu->choice ^= 1u; menu->menu_sound = 2; }
        else if (press & 0x800u) {
            menu->phase = menu->choice ? RECVX_TYPEWRITER_SELECT : RECVX_TYPEWRITER_TRANSFER;
            menu->menu_sound = 3;
            if (menu->phase == RECVX_TYPEWRITER_TRANSFER) menu->timer = RECVX_TYPEWRITER_WAIT_TICKS;
        } else if (press & 0x1000u) { menu->phase = RECVX_TYPEWRITER_SELECT; menu->menu_sound = 0; }
    } else if (menu->phase == RECVX_TYPEWRITER_SELECT) {
        if (press & 0x800u) {
            menu->menu_sound = 3;
            const RecvxSaveSlotStatus status = menu->slots[menu->selected].status;
            if (status == RECVX_SAVE_SLOT_DAMAGED || status == RECVX_SAVE_SLOT_UNAVAILABLE ||
                (menu->loading && status != RECVX_SAVE_SLOT_READY))
                menu->phase = RECVX_TYPEWRITER_ERROR;
            else {
                menu->phase = RECVX_TYPEWRITER_CONFIRM;
                menu->choice = !menu->loading && status == RECVX_SAVE_SLOT_READY;
            }
        } else if (press & 0x1000u) { menu->phase = RECVX_TYPEWRITER_CANCELLED; menu->menu_sound = 0; }
        else {
            int step = 0;
            if (on & 15u) {
                if (menu->key_wait > 4u) ++menu->key_repeat;
                else ++menu->key_wait;
            } else menu->key_wait = menu->key_repeat = 0;
            if (menu->key_repeat >= 3u || menu->key_wait == 1u) {
                menu->key_repeat = 0;
                if (on & 1u) step = -1;
                else if (on & 2u) step = 1;
            }
            if (step < 0) {
                menu->menu_sound = 2;
                if (!menu->selected) { menu->selected = RECVX_TYPEWRITER_SLOTS-1; menu->top = RECVX_TYPEWRITER_SLOTS-RECVX_TYPEWRITER_ROWS; }
                else if (--menu->selected < menu->top) --menu->top;
            } else if (step > 0) {
                menu->menu_sound = 2;
                if (menu->selected == RECVX_TYPEWRITER_SLOTS-1u) menu->selected = menu->top = 0;
                else if (++menu->selected >= menu->top + 5u) ++menu->top;
            }
        }
    }
    return 1;
}

int recvx_typewriter_menu_complete(RecvxTypewriterMenu *menu, int success)
{
    if (!menu || menu->phase != RECVX_TYPEWRITER_TRANSFER ||
        menu->selected >= RECVX_TYPEWRITER_SLOTS || menu->loading > 1u) return 0;
    RecvxTypewriterPrint printing = {0};
    if (success && !menu->loading) {
        const RecvxSaveSlotInfo *slot = &menu->slots[menu->selected];
        if (!recvx_typewriter_print_begin(&printing,slot->save_room,slot->player) ||
            !recvx_typewriter_print_tick(&printing,slot->player)) return 0;
        menu->printing = printing;
    }
    menu->phase = success ? (menu->loading ? RECVX_TYPEWRITER_SUCCESS : RECVX_TYPEWRITER_PRINTING) :
        RECVX_TYPEWRITER_ERROR;
    menu->timer = success && menu->loading ? 20u : 0u;
    return 1;
}
