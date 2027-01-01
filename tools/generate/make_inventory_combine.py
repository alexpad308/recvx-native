"""Generate the PS2 ItemCombination/Combi_* source family."""
from project_paths import WORKSPACE
from source_inputs import source_pin
from pathlib import Path
import hashlib
import difflib
import json
import re

from make_pad_source import ROOT, UP, PIN, source, replace_checked


def preserve_ammo_remainder(body):
    # In selector 5 the first selection is the ammo. Combi_01 returns 3
    # when that slot survives, so retirement must not shift the weapon.
    call = "ok = Combi_01(st->cmbitm, aite, moto);"
    if body.count(call) != 1:
        raise ValueError("ItemCombination reverse ammo merge drift")
    start = body.index(call) + len(call)
    end = body.index("case 6:", start)
    branch = replace_checked(body[start:end], "if (st->listcsr_1 < *st->pip)",
                             "if ((ok == 1) && (st->listcsr_1 < *st->pip))")
    return body[:start] + branch + body[end:]


def array_body(text, declaration):
    match = re.search(declaration + r"\s*=\s*(\{.*?\n\});", text, re.S)
    if not match:
        raise ValueError("missing " + declaration)
    return match.group(1)


def extract_function(text, name):
    start = re.search(r"^(?:static )?(?:unsigned char|void|int|float)\s+" +
                      re.escape(name) + r"\([^)]*\)\s*(?:(?:/\*.*?\*/)|(?://[^\n]*))*\s*\{", text, re.M | re.S)
    if not start:
        raise ValueError(name)
    depth = 0
    for match in re.finditer(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]',
                             text[start.end() - 1:], re.S):
        if match[0] == "{":
            depth += 1
        elif match[0] == "}":
            depth -= 1
            if depth == 0:
                return text[start.start():start.end() - 1 + match.end()]
    raise ValueError(name)


def main():
    if source_pin() != PIN:
        raise ValueError("unreviewed PS2 source revision")
    text = source("src/ps2/veronica/prog/sub1.c")
    item = source("src/ps2/veronica/prog/item.c")
    combidata = array_body(item, r"const short combidata\[410\]")
    rows = re.search(r"const ITEM_WORK itemdata\[156\]\s*=\s*(\{.*?\n\});", item, re.S)
    if not rows:
        raise ValueError("missing itemdata")
    records = re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", rows.group(1))
    if len(records) != 156:
        raise ValueError("itemdata size drift: " + str(len(records)))
    maxima = ", ".join(r[0] for r in records)
    cmb = ", ".join(r[1] for r in records)
    bodies = []
    evidence = []
    for name in ("Combi_00", "Combi_01", "Combi_02", "Combi_03", "Combi_04", "Combi_05", "Combi_99"):
        body = extract_function(text, name)
        bodies.append("static " + body)
        evidence.append({"function": name, "sha256": hashlib.sha256(body.encode()).hexdigest()})
    caller = extract_function(text, "ItemCombination")
    weapon_set = extract_function(text, "WeaponSet")
    evidence.append({"function": "WeaponSet",
                     "sha256": hashlib.sha256(weapon_set.encode()).hexdigest()})
    reload_search = extract_function(text, "bhSearchBullet")
    evidence.append({"function": "bhSearchBullet",
                     "sha256": hashlib.sha256(reload_search.encode()).hexdigest()})
    adapted_reload_search = reload_search.replace("int bhSearchBullet()",
        "static int source_reload_search(void)", 1)
    # bhCheckSubPack publishes the pack bit in gm_flg. st_flg owns unrelated UI state.
    adapted_reload_search = replace_checked(adapted_reload_search,
        "sys->st_flg & 0x8000000", "sys->gm_flg & 0x8000000")
    # Slot indices are 2..11 and pip[0] is a uint32_t. Keep the signed loop and Combi_99 argument.
    adapted_reload_search = replace_checked(adapted_reload_search, "*st->pip > (i + 2)", "*st->pip > (uint32_t)(i + 2)")
    # A type-2 item can have no recipe (cmb == -1). Match ItemCombination
    # before indexing combidata, and keep scanning subsequent ammo slots.
    adapted_reload_search = replace_checked(adapted_reload_search,
        "if ((itemdata[y].type & 0x2))",
        "if ((itemdata[y].type & 0x2) && itemdata[y].cmb >= 0)")
    evidence.append({"function": "bhSearchBullet.portable",
                     "sha256": hashlib.sha256(adapted_reload_search.encode()).hexdigest(),
                     "patch": "gm_flg pack capacity, internal name, void parameter and unsigned slot comparison; exclude absent recipes before lookup; shared native ItemSort service"})
    cursor_set = extract_function(text, "CursorSet")
    evidence.append({"function": "CursorSet",
                     "sha256": hashlib.sha256(cursor_set.encode()).hexdigest()})
    # The decompiler's type-field stride assumes ITEM_WORK's six-byte layout.
    # Use explicit indexed fields rather than pointer arithmetic across objects.
    type_overlay = "((unsigned short*)&itemdata->type)[((st->pip[st->listcsr_0] >> 16) & 0xFF) * 3]"
    if cursor_set.count(type_overlay) != 2:
        raise ValueError("CursorSet item type projection drift")
    adapted_cursor_set = cursor_set.replace(type_overlay,
        "itemdata[(st->pip[st->listcsr_0] >> 16) & 0xFF].type")
    adapted_cursor_set = adapted_cursor_set.replace("void CursorSet(S_WORK* st)",
        "static void source_cursor_set(RecvxInventoryCombineAnimation *animation, S_WORK* st, COMB_TEXANIM parts_15[4])", 1)
    evidence.append({"function": "CursorSet.portable",
                     "sha256": hashlib.sha256(adapted_cursor_set.encode()).hexdigest(),
                     "patch": "explicit indexed item type at two sites; native signature"})
    start = caller.index("        switch ((unsigned char)(&combidata[2])[st->cmbitm])")
    end = caller.index("        if ((ok != 0) && ((unsigned char)ok != 4))", start)
    raw_dispatch = caller[start:end].rstrip()
    dispatch = preserve_ammo_remainder(raw_dispatch)
    evidence.append({"function": "ItemCombination.case2.dispatch",
                     "sha256": hashlib.sha256(raw_dispatch.encode()).hexdigest(),
                     "adopted_sha256": hashlib.sha256(dispatch.encode()).hexdigest(),
                     "patch": "selector 5 shifts equipment only when the ammo slot is emptied"})
    init_start = caller.index("        mct_00 = mct = 0;")
    init_end = caller.index("    case 1:", init_start)
    cursor_init = caller[init_start:init_end].rstrip()
    cancel_start = caller.index("                    st->testmode = 1;", init_end)
    cancel_end = caller.index("                    return;", cancel_start) + len("                    return;")
    cursor_cancel = caller[cancel_start:cancel_end].rstrip()
    move_end = caller.index("        if (ok != 4)", end)
    move_init = caller[end:move_end].rstrip()
    tick_start = caller.index("        if ((mct & 0xF))", move_end)
    tick_end = caller.index("    case 4:", tick_start)
    move_tick = caller[tick_start:tick_end].rstrip()
    # case3's final break belongs to the enclosing original switch.
    move_tick = move_tick[:move_tick.rindex("        break;")].rstrip()
    for name, body in (("case0.cursor-init", cursor_init),
                       ("case1.cursor-cancel", cursor_cancel),
                       ("case2.animation-init", move_init),
                       ("case3.control-retirement", move_tick)):
        evidence.append({"function": "ItemCombination." + name,
                         "sha256": hashlib.sha256(body.encode()).hexdigest()})
    notice = "/* Generated from recvx-decomp PS2 source; do not edit.\n" + source("LICENSE") + "*/\n"
    prefix = r'''#include "versions/ps2/runtime/inventory_combine.h"
#include "versions/ps2/runtime/item_tables.h"
#include "versions/ps2/runtime/inventory_types.h"
#include <stddef.h>
#include <math.h>

typedef struct {
    uint32_t *pip;
    uint16_t listcsr_0, listcsr_1, listcsr_2, listcsr_3, cmbitm, subcsr, itemid, subscreenmode;
    uint32_t statusflg;
    uint32_t *gb;
    float color00;
    unsigned colorcount, colorflg, boxwait, keywait;
    uint8_t testmode;
} S_WORK;
typedef struct { uint32_t gm_mode, st_flg, cb_flg, mes_sel, gm_flg; } COMB_SYS;
static S_WORK swork;
static COMB_SYS comb_sys;
static uint16_t combine_message;
static RecvxInventoryCombineWork *combine_owner;
static int combine_service_failed;
static void source_set_event_flag(uint32_t *flags, unsigned bit);
static void source_clear_event_flag(uint32_t *flags, unsigned bit);
#define sys (&comb_sys)
#define getbulletmax recvx_source_getbulletmax
#define combidata source_combidata
static void bhSetMessage(int bank, int message)
{
    if (bank == 1 && message > 0 && message <= 65535)
        combine_message = (uint16_t)message;
}
static const int16_t source_combidata[410] = ''' + combidata + r''';
static const int16_t source_item_cmb[156] = {''' + cmb + r''' };
static const uint16_t source_item_max[156] = {''' + maxima + r''' };
typedef struct { int16_t cmb; uint16_t type; } COMB_ITEM;
static const COMB_ITEM source_itemdata[156] = {''' + ", ".join("{" + r[1] + ", " + r[2] + "}" for r in records) + r''' };

'''
    adapted_weapon_set = weapon_set
    adapted_weapon_set = adapted_weapon_set.replace(
        "void WeaponSet(unsigned int wpncsr, unsigned int lt_c)",
        "static void source_WeaponSet(unsigned int wpncsr, unsigned int lt_c)", 1)
    adapted_weapon_set = adapted_weapon_set.replace("plp->wpnr_no", "combine_owner->requested_weapon")
    adapted_weapon_set = adapted_weapon_set.replace("plp->mode3", "combine_owner->actor_mode")
    adapted_weapon_set = adapted_weapon_set.replace("sys->gm_flg", "combine_owner->game_flags")
    adapted_weapon_set = adapted_weapon_set.replace("sys->ev_flg", "combine_owner->event_flags")
    adapted_weapon_set = adapted_weapon_set.replace("parts_06b[17].anim", "combine_owner->lighter_anim")
    adapted_weapon_set = adapted_weapon_set.replace("bhCrFlg(combine_owner->event_flags, 74);",
        "source_clear_event_flag(combine_owner->event_flags, 74);")
    adapted_weapon_set = adapted_weapon_set.replace("bhStFlg(combine_owner->event_flags, 74);",
        "source_set_event_flag(combine_owner->event_flags, 74);")
    adapted_weapon_set = adapted_weapon_set.replace("*(int*)&sys->mn_mode0 = 3;",
        "combine_owner->menu_modes[0] = 3; combine_owner->menu_modes[1] = "
        "combine_owner->menu_modes[2] = combine_owner->menu_modes[3] = 0;")
    adapted_weapon_set = adapted_weapon_set.replace("swork.statusflg", "st->statusflg")
    adapted_weapon_set = adapted_weapon_set.replace("    S_WORK* st;        \n", "    S_WORK* st = &swork;        \n")
    adapted_weapon_set = adapted_weapon_set.replace("    st = &swork;\n", "")
    evidence.append({"function": "WeaponSet.portable",
                     "sha256": hashlib.sha256(adapted_weapon_set.encode()).hexdigest(),
                     "patch": "combination transaction fields and source event/menu/player seams"})
    bodies.append(adapted_weapon_set)
    dispatch_source = r'''
/* Original ItemCombination case2 dispatch. Services project into the one
 * caller-owned transaction; the monitor publishes it before presentation. */
static void source_set_event_flag(uint32_t *flags, unsigned bit)
{
    flags[bit / 32u] |= 0x80000000u >> (bit & 31u);
}
static void source_clear_event_flag(uint32_t *flags, unsigned bit)
{
    flags[bit / 32u] &= ~(0x80000000u >> (bit & 31u));
}
static void WeaponSet(unsigned int slot, unsigned int cursor)
{
    if (slot >= 16u || slot != cursor ||
        swork.pip[slot] == 0u) {
        combine_service_failed = 1;
        return;
    }
    source_WeaponSet(slot, cursor);
    combine_owner->equip_slot = (uint8_t)slot;
}
static void CallSystemSe(int bank, int sound)
{
    /* The monitor delivers source sounds after the transaction; no device
     * submission occurs in this projection. Dispatch only requests (0,0/3). */
    if (bank != 0 || (sound != 0 && sound != 3)) combine_service_failed = 1;
    else combine_owner->sound_request = (uint8_t)(sound + 1);
}
static unsigned char source_combination_dispatch(void)
{
    S_WORK *st = &swork;
    unsigned int csrtest1 = st->listcsr_0, csrtest2 = st->listcsr_1;
    unsigned int *moto = &st->pip[st->listcsr_0];
    unsigned int *aite = &st->pip[st->listcsr_1];
    unsigned char ok = 0;
    int movedir = 0;
''' + dispatch + r'''
    combine_owner->move_direction = (uint8_t)movedir;
    return ok;
}
'''
    animation_source = r'''
/* These aliases bind original control locals to the existing menu owner.
 * No static animation controller or duplicate inventory is retained here. */
typedef struct { float sx; } COMB_TEXANIM;
#define mct animation->steps
#define mct_00 animation->delay
#define mpt animation->delta
#define ok animation->result
#define parts_09b animation->cursor
#define itemdata source_itemdata
static void source_cursor_init(RecvxInventoryCombineAnimation *animation,
    S_WORK *st, COMB_TEXANIM parts_15[4])
{
''' + cursor_init + r'''
}
static void source_animation_begin(RecvxInventoryCombineAnimation *animation, S_WORK *st,
    unsigned movedir)
{
''' + move_init + r'''
}
static void source_animation_tick(RecvxInventoryCombineAnimation *animation, S_WORK *st)
{
''' + move_tick + r'''
}
''' + adapted_cursor_set + r'''
#undef mct
#undef mct_00
#undef mpt
#undef ok
#undef parts_09b
#undef itemdata

/* The only call in this unchanged source slice is the original cancel cue.
 * Capture it here; the monitor submits the actual sound after publication. */
#define CallSystemSe(bank, sound) (ui->sound_request = (uint8_t)((sound) + 1))
static void source_cursor_cancel(RecvxInventoryCombineAnimation *animation,
    S_WORK *st, RecvxInventoryCombineUi *ui)
{
#define parts_09b animation->cursor
''' + cursor_cancel + r'''
#undef parts_09b
}
#undef CallSystemSe

static int project_ui(const RecvxInventoryCombineUi *ui)
{
    if (!ui || !ui->items || ui->live_slot < 1u || ui->live_slot >= 12u ||
        ui->saved_slot < 1u || ui->saved_slot >= 12u ||
        ui->live_screen < 1u || ui->live_screen >= 12u ||
        ui->saved_screen < 1u || ui->saved_screen >= 12u ||
        !isfinite(ui->brightness) || ui->brightness < 0.6f || ui->brightness > 1.0f ||
        ui->color_count > 2u || ui->color_rising > 1u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    swork = (S_WORK){0};
    swork.pip = ui->items;
    swork.listcsr_0 = ui->live_slot;
    swork.listcsr_1 = ui->saved_slot;
    swork.listcsr_2 = ui->live_screen;
    swork.listcsr_3 = ui->saved_screen;
    swork.subcsr = ui->subcursor;
    swork.statusflg = ui->status_flags;
    swork.color00 = ui->brightness;
    swork.colorcount = ui->color_count;
    swork.colorflg = ui->color_rising;
    swork.testmode = ui->test_mode;
    swork.keywait = ui->keywait;
    swork.boxwait = ui->boxwait;
    swork.subscreenmode = ui->subscreen_mode;
    swork.itemid = ui->item_id;
    comb_sys.cb_flg = ui->callback_flags;
    return RECVX_INVENTORY_COMBINE_OK;
}
static void publish_ui(RecvxInventoryCombineUi *ui)
{
    ui->live_slot = swork.listcsr_0;
    ui->saved_slot = swork.listcsr_1;
    ui->live_screen = swork.listcsr_2;
    ui->saved_screen = swork.listcsr_3;
    ui->subcursor = swork.subcsr;
    ui->status_flags = swork.statusflg;
    ui->brightness = swork.color00;
    ui->color_count = swork.colorcount;
    ui->color_rising = swork.colorflg;
    ui->test_mode = swork.testmode;
    ui->keywait = (uint8_t)swork.keywait;
    ui->boxwait = (uint8_t)swork.boxwait;
    ui->item_id = swork.itemid;
}
int recvx_ps2_inventory_combine_cursor_init(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui)
{
    if (!animation || project_ui(ui)) return RECVX_INVENTORY_COMBINE_MALFORMED;
    swork.itemid = (ui->items[ui->live_slot] >> 16) & 0xffu;
    if (!swork.itemid || swork.itemid >= 156u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    COMB_TEXANIM parts_15[4] = {0};
    /* Ordinary selection already has its primary PARTS visible. */
    animation->cursor[0].atr |= 0x20u;
    source_cursor_init(animation, &swork, parts_15);
    /* Frozen anim0 retains its pre-combination outer border; live anim2 uses
     * parts15[2]'s inset. CursorSet only changes parts15[1..3] thereafter. */
    animation->cursor[1].width = parts_15[2].sx + 8.0f;
    animation->cursor[0].width = parts_15[2].sx;
    animation->active = 0;
    publish_ui(ui);
    return RECVX_INVENTORY_COMBINE_OK;
}
int recvx_ps2_inventory_combine_cursor_tick(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui)
{
    if (!animation || animation->active || project_ui(ui) ||
        ((ui->items[ui->live_slot] >> 16) & 0xffu) >= 156u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    COMB_TEXANIM parts_15[4] = {0};
    parts_15[0].sx = animation->cursor[1].width;
    source_cursor_set(animation, &swork, parts_15);
    animation->cursor[0].width = (animation->cursor[1].atr & 0x20u) ? parts_15[2].sx : parts_15[0].sx;
    publish_ui(ui);
    return RECVX_INVENTORY_COMBINE_OK;
}
int recvx_ps2_inventory_combine_animation_begin(RecvxInventoryCombineAnimation *animation,
    const RecvxInventoryCombineWork *work)
{
    if (!animation || animation->active || !work || !work->source_executed ||
        work->result < 1u || work->result > 3u || work->move_direction > 1u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    S_WORK projected = {0};
    animation->result = work->result;
    source_animation_begin(animation, &projected, work->move_direction);
    animation->active = 1;
    return RECVX_INVENTORY_COMBINE_OK;
}
int recvx_ps2_inventory_combine_cancel(RecvxInventoryCombineAnimation *animation,
    RecvxInventoryCombineUi *ui)
{
    if (!animation || animation->active || project_ui(ui))
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    ui->sound_request = 0;
    source_cursor_cancel(animation, &swork, ui);
    publish_ui(ui);
    return RECVX_INVENTORY_COMBINE_OK;
}
int recvx_ps2_inventory_combine_animation_tick(RecvxInventoryCombineAnimation *animation,
    const RecvxInventoryCombineWork *work, RecvxInventoryCombineUi *ui)
{
    if (!animation || !animation->active || !work || !work->source_executed ||
        work->result != animation->result || work->result < 1u || work->result > 3u ||
        project_ui(ui) || ui->subcursor != 3u ||
        ui->saved_slot != work->first_slot || ui->live_slot != work->second_slot ||
        ui->items[0] != work->equipped_slot ||
        ui->items[work->first_slot] != work->first ||
        ui->items[work->second_slot] != work->second)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    source_animation_tick(animation, &swork);
    if (swork.subcsr == 4u) animation->active = 0;
    publish_ui(ui);
    return RECVX_INVENTORY_COMBINE_OK;
}
'''
    reload_source = r'''
/* Preserve source reload writes when a subsequent sort service fails. The
 * native sort is the same narrow ItemSort service used by the menu owner. */
static uint8_t reload_check_flags;
static void ItemSort(void)
{
    uint32_t prepared[12];
    unsigned boundary = 2;
    if (recvx_ps2_us_inventory_sort(swork.pip, 12, reload_check_flags,
            prepared, &boundary)) {
        combine_service_failed = 1;
        return;
    }
    for (unsigned i = 0; i < 12; ++i) swork.pip[i] = prepared[i];
}
#define itemdata source_itemdata
''' + adapted_reload_search + r'''
#undef itemdata
'''
    suffix = r'''
static unsigned normalize_item(unsigned id, unsigned flags)
{
    if (id == 6u) {
        if ((flags & 0x7000u) == 0x1000u) return 152u;
        if ((flags & 0x7000u) == 0x2000u) return 153u;
        if ((flags & 0x7000u) == 0x4000u) return 154u;
    } else if (id == 7u && (flags & 0x7000u) == 0x2000u) {
        return 155u;
    }
    return id;
}

static int find_combination(unsigned first, unsigned second, short *entry)
{
    /* ItemCombination indexes the table from the second item and searches
     * for the first item.  This direction matters for asymmetric recipes. */
    const unsigned table_id = normalize_item((second >> 16) & 0xffu, second >> 16);
    const unsigned match_id = normalize_item((first >> 16) & 0xffu, first >> 16);
    const int start = source_item_cmb[table_id];
    if (start < 0 || start >= 410 || source_combidata[start] <= 0) return 0;
    const int count = source_combidata[start];
    int index = start + 1;
    for (int i = 0; i < count; ++i, index += 3)
        if (index + 2 < 410 && source_combidata[index] == (int)match_id) {
            *entry = (short)index;
            return 1;
        }
    return 0;
}

int recvx_ps2_inventory_combine(RecvxInventoryCombineWork *work)
{
    if (!work || work->first_slot == 0 || work->second_slot == 0 ||
        work->first_slot >= 16 || work->second_slot >= 16 ||
        work->first_slot == work->second_slot || work->game_mode > 3u ||
        work->equipped_slot >= 16u || work->requested_weapon >= 30u ||
        (!work->equipped_slot && work->equipped_item) ||
        (work->equipped_slot && (!work->equipped_item ||
            ((work->equipped_item >> 16) & 0xffu) >= 156u)) ||
        (work->equipped_slot == work->first_slot && work->equipped_item != work->first) ||
        (work->equipped_slot == work->second_slot && work->equipped_item != work->second) ||
        ((work->first >> 16) & 0xffu) >= 156u ||
        ((work->second >> 16) & 0xffu) >= 156u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    /* Non-stackable source items (for example the combat knife) carry a
     * zero low word in PS2 inventory. The source ItemCombination path
     * validates the item identity/table entry, not a synthetic quantity
     * requirement. Only an entirely empty slot is malformed. */
    /* ItemCombination reaches this entry after the second cursor has been
     * accepted by the source grid. An empty destination slot has item id 0;
     * the original itemdata lookup then finds no recipe and returns through
     * the ordinary unsupported/cancel sound path. It is not malformed
     * context. The first slot is different: it is the saved source item and
     * must remain a real inventory word. */
    work->source_executed = 0;
    work->result = 0;
    work->equip_slot = 0;
    work->message = 0;
    work->move_direction = 0;
    work->sound_request = 0;
    if (work->first == 0)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    if (work->second == 0)
        return RECVX_INVENTORY_COMBINE_UNSUPPORTED;
    short entry = 0;
    int reverse = 0;
    if (!find_combination(work->first, work->second, &entry)) {
        /* The source UI normally presents the authored table direction, but
         * native users can select the same recipe in the opposite order. If
         * the reciprocal source table has the recipe, execute that original
         * family with moto/aite swapped instead of reporting a spurious
         * unsupported combination. */
        if (!find_combination(work->second, work->first, &entry))
            return RECVX_INVENTORY_COMBINE_UNSUPPORTED;
        reverse = 1;
    }
    /* ItemCombination switches on an unsigned char of the table word. The
     * table intentionally contains -4095 sentinels whose low byte selects a
     * real handler. */
    const unsigned kind = (unsigned)(source_combidata[entry + 2] & 0xff);
    uint32_t slots[16] = {0};
    const uint8_t first_slot = reverse ? work->second_slot : work->first_slot;
    const uint8_t second_slot = reverse ? work->first_slot : work->second_slot;
    uint32_t first = reverse ? work->second : work->first;
    uint32_t second = reverse ? work->first : work->second;
    comb_sys.gm_mode = work->game_mode;
    comb_sys.st_flg = 0;
    combine_message = 0;
    /* Combi_00 reads the equipped item when applying handgun parts;
     * Combi_02 checks pip[0] before requesting an equipped ammo-type update. */
    slots[0] = work->equipped_slot;
    if (work->equipped_slot) slots[work->equipped_slot] = work->equipped_item;
    slots[first_slot] = first;
    slots[second_slot] = second;
    swork.pip = slots;
    swork.listcsr_0 = first_slot;
    swork.listcsr_1 = second_slot;
    swork.gb = NULL;
    if (kind > 11u) return RECVX_INVENTORY_COMBINE_REQUIRED;
    if (kind == 6u && work->message_selection != 0u &&
        work->message_selection != 100u && work->message_selection != 101u)
        return RECVX_INVENTORY_COMBINE_REQUIRED;
    swork.cmbitm = (uint16_t)entry;
    swork.subcsr = 2;
    swork.statusflg = work->status_flags;
    comb_sys.cb_flg = 0;
    comb_sys.mes_sel = work->message_selection;
    if (kind == 6u && work->message_selection) {
        /* A selection is supplied only after the real message owner finishes.
         * Project its completion flags so the source consumes the callback. */
        comb_sys.st_flg = 0x4200u;
        comb_sys.cb_flg = 0x1000u;
    }
    combine_owner = work;
    combine_service_failed = 0;
    const unsigned char result = source_combination_dispatch();
    combine_owner = NULL;
    work->first = slots[work->first_slot];
    work->second = slots[work->second_slot];
    work->equipped_slot = (uint8_t)slots[0];
    work->equipped_item = slots[0] ? slots[slots[0]] : 0;
    work->status_flags = swork.statusflg;
    work->source_executed = 1;
    work->result = result;
    /* Dispatch listcsr0 is the native saved cursor unless reciprocal lookup
     * swapped the pair. Convert movement to live(second)/saved(first) UI axes. */
    work->move_direction ^= (uint8_t)!reverse;
    work->message = combine_message;
    if (combine_service_failed) return RECVX_INVENTORY_COMBINE_REQUIRED;
    if (kind == 6u && !work->message_selection) {
        work->source_executed = 0;
        return RECVX_INVENTORY_COMBINE_PENDING;
    }
    if (kind == 6u && work->message_selection == 101u)
        return RECVX_INVENTORY_COMBINE_CANCELLED;
    (void)source_item_max;
    return RECVX_INVENTORY_COMBINE_OK;
}

int recvx_ps2_inventory_reload_search(RecvxInventoryReloadWork *work)
{
    if (!work || !work->items || work->item_count < 12u || work->item_count > 16u ||
        work->game_mode > 3u ||
        work->capacity != ((work->game_flags & 0x8000000u) ? 10u : 8u) ||
        work->items[0] < 1u || work->items[0] >= 12u)
        return RECVX_INVENTORY_COMBINE_MALFORMED;
    const unsigned weapon = (work->items[work->items[0]] >> 16) & 0xffu;
    if (!weapon || weapon >= 156u) return RECVX_INVENTORY_COMBINE_MALFORMED;
    for (unsigned slot = 1; slot < 12u; ++slot)
        if (((work->items[slot] >> 16) & 0xffu) >= 156u)
            return RECVX_INVENTORY_COMBINE_MALFORMED;
    work->source_executed = work->result = 0;
    comb_sys.gm_mode = work->game_mode;
    comb_sys.gm_flg = work->game_flags;
    comb_sys.st_flg = work->state_flags;
    swork = (S_WORK){0};
    swork.pip = work->items;
    reload_check_flags = work->check_flags;
    combine_service_failed = 0;
    work->result = (uint8_t)source_reload_search();
    work->source_executed = 1;
    return combine_service_failed ? RECVX_INVENTORY_COMBINE_REQUIRED :
        RECVX_INVENTORY_COMBINE_OK;
}
'''
    out = WORKSPACE / "source/build/generated/inventory_combine.c"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(notice + prefix + "\n\n".join(bodies) + dispatch_source + animation_source + reload_source + suffix, encoding="utf-8", newline="\n")
    (out.parent / "inventory_combine_cursor.patch").write_text("".join(difflib.unified_diff(
        cursor_set.splitlines(keepends=True), adapted_cursor_set.splitlines(keepends=True),
        fromfile="PS2/sub1.c/CursorSet", tofile="native/CursorSet")), encoding="utf-8", newline="\n")
    (out.parent / "inventory_reload.patch").write_text("".join(difflib.unified_diff(
        reload_search.splitlines(keepends=True), adapted_reload_search.splitlines(keepends=True),
        fromfile="PS2/sub1.c/bhSearchBullet", tofile="native/bhSearchBullet")), encoding="utf-8", newline="\n")
    (out.parent / "inventory_combine.json").write_text(json.dumps({
        "upstream": PIN, "source": "src/ps2/veronica/prog/sub1.c",
        "functions": evidence
    }, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
