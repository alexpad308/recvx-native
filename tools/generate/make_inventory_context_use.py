"""Adopt pinned ItemUse/Use_00..05 over the existing inventory and UI owners."""
from project_paths import WORKSPACE
from source_inputs import source_pin
from pathlib import Path
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source, function, replace_checked
from make_title_state import extract


def main():
    if source_pin() != PIN:
        raise ValueError("Review inventory context use before changing the PS2 pin")
    path = "src/ps2/veronica/prog/sub1.c"
    original = source(path)
    bodies, evidence, patches = [], [], []
    header = source("include/ps2/veronica/prog/sub1.h")
    pulse_type = re.search(r"typedef struct PULSE_WORK\s*\{.*?\} PULSE_WORK;", header, re.S)
    if not pulse_type:
        raise ValueError("Missing source PULSE_WORK")
    for name in ("Use_00", "Use_01", "Use_02", "Use_04", "Use_05", "ItemUse", "GetItem"):
        marked = original.replace("unsigned char " + name + "(", "int " + name + "(", 1)
        body = function(marked, name)
        if name != "GetItem":
            body = body.replace("int " + name + "(", "unsigned char " + name + "(", 1)
        if body not in original:
            raise ValueError(name + " extraction changed source")
        adopted = body
        # PS2's old-style declarations permit an unused S_WORK argument.
        if name in ("Use_02", "Use_04"):
            adopted = adopted.replace(name + "()", name + "(S_WORK* unused)", 1)
            adopted = adopted.replace("{", "{\n    (void)unused;", 1)
        if name == "Use_00":
            adopted = adopted.replace("unsigned char herbuse;", "unsigned char herbuse; int return_valid = 0;")
            adopted = adopted.replace("herbuse = 1;", "herbuse = 1; return_valid = 1;")
            adopted = adopted.replace("sys->spray_ct++;", "increment_spray_count();")
            adopted = adopted.replace("return herbuse;", "if (!return_valid) { if (use_return_required) source_failure = 1; return 0; }\n    return herbuse;")
        if name == "ItemUse":
            # The source keeps a 16-bit local but returns only 0 or 2.
            adopted = replace_checked(adopted, "return useon;", "return (unsigned char)useon;")
        if name == "GetItem":
            adopted = adopted.replace("*(int*)&sys->mn_mode0 = 3;", "sys->mn_mode0 = 3; sys->mn_mode1 = sys->mn_mode2 = sys->mn_mode3 = 0;")
        adopted = "static " + adopted
        bodies.append(adopted)
        evidence.append({"function": name, "source": path,
                         "sha256": hashlib.sha256(body.encode()).hexdigest(),
                         "adopted_sha256": hashlib.sha256(adopted.encode()).hexdigest()})
        patches.extend(difflib.unified_diff(body.splitlines(True), adopted.splitlines(True),
                       fromfile=path + ":" + name, tofile="inventory_context_use.c:" + name))
    pulse_bodies = []
    for name in ("PulseInit", "PulseFadeAnim", "PulseAnim", "PulseHealAnim", "PulsePoisonHealAnim", "Pulse00", "PulseMain", "KazariAnim", "MultiWindowBack", "BgColorInit", "BGFadeIn", "BGFadeOut"):
        body = extract(original, name)
        adopted = "static " + body
        if name == "KazariAnim":
            # Project source statics from the sole menu-session owner. Their
            # original calculations and ushort wrap remain in the body.
            declaration = "    static unsigned short flg00, flg01, flg03;"
            if declaration not in adopted:
                raise ValueError("Review KazariAnim counter ownership")
            adopted = adopted.replace(declaration, "    /* Counters projected from the menu-session owner. */")
        if name == "PulseAnim":
            # Both completion paths snap to the same integral PulseInit target (0..216).
            for strip in range(4):
                target = f"pw->pos_02[{strip}].x"
                dest = f"pw->uv_01[{strip}].tex.u"
                adopted = replace_checked(adopted, f"{dest} = {target};", f"{dest} = (uint16_t){target};", 2)
        if name == "PulseMain":
            # Old-style C accepts the unused S_WORK argument; host C uses the
            # actual no-parameter PulseAnim definition.
            adopted = adopted.replace("PulseAnim(st);", "PulseAnim();")
        if name == "PulseFadeAnim":
            # Alpha is an unsigned packed byte; shifting signed int255 by24
            # is undefined in host C even though PS2 preserves these bits.
            adopted = adopted.replace("fa00[i] << 24", "(uint32_t)fa00[i] << 24")
            adopted = adopted.replace("fa01[i] << 24", "(uint32_t)fa01[i] << 24")
        pulse_bodies.append(adopted)
        evidence.append({"function": name, "source": path,
                         "sha256": hashlib.sha256(body.encode()).hexdigest(),
                         "adopted_sha256": hashlib.sha256(adopted.encode()).hexdigest()})
        patches.extend(difflib.unified_diff(body.splitlines(True), adopted.splitlines(True),
                       fromfile=path + ":" + name, tofile="inventory_context_use.c:" + name))
    prefix = r'''
#include "versions/ps2/runtime/inventory_context_use.h"
#include "versions/ps2/runtime/inventory_types.h"
#include "versions/ps2/runtime/item_tables.h"
#include <string.h>
#include <math.h>

typedef struct { float x, y; } NJS_POINT2;
typedef union { uint32_t color; struct { uint16_t u, v; } tex; } NJS_COLOR;
typedef struct { float x, y, z, u, v; uint32_t bcol, ocol; } NJS_TEXTUREH_VTX;

/* Only the fields used by this synchronous family are projected. No second
 * persistent inventory or event state exists. */
typedef struct { uint32_t *pip; uint16_t itemid, listcsr_0, flgchk;
    uint8_t testmode, abc, hp; uint32_t statusflg; const uint32_t *gb; } S_WORK;
typedef struct { uint8_t prm0, prm1, prm2, prm3; } ATR_WORK;
typedef struct { uint32_t *itm; uint32_t cb_flg, st_flg;
    unsigned sb_id, flr_idx, stg_no, rom_no, gm_mode, gm_flg, pad_ps, mes_sel, ply_id;
    uint8_t mn_mode0,mn_mode1,mn_mode2,mn_mode3; int16_t spray_ct; } USE_SYS;
typedef struct { ATR_WORK *flrp; } USE_ROOM;
static S_WORK swork;
static USE_SYS *sys;
static USE_ROOM *rom;
static struct { uint16_t type; } itemdata[156];
static RecvxInventoryContextUse *active;
static int source_failure;
static int use_return_required;
static RecvxInventoryPickupEffects *pickup_effects;
static struct { int32_t hp; uint32_t stflg; unsigned mode3,wpnr_no; } player, *plp = &player;
#define getbulletmax recvx_source_getbulletmax
static void CallSystemSe(int bank, int program)
{
    if (!pickup_effects || bank != 0 || program != 3) { source_failure=1; return; }
    pickup_effects->confirmation_sound=1;
}
static void WeaponSet(unsigned slot, unsigned same_slot)
{
    if (!pickup_effects || slot != same_slot || slot < 2u || slot > 11u) {
        source_failure=1; return;
    }
    pickup_effects->equip_slot=slot;
}
static void PulseInit(void);
static void PulseFadeAnim(void);
static void PulseAnim(void);
static void PulseHealAnim(NJS_POINT2*, NJS_COLOR*);
static void PulsePoisonHealAnim(NJS_POINT2*, NJS_COLOR*);
static void Pulse00(NJS_POINT2*, NJS_COLOR*);

static void increment_spray_count(void)
{
    const uint32_t bits = ((uint32_t)(uint16_t)sys->spray_ct + 1u) & 0xffffu;
    sys->spray_ct = (int16_t)(bits < 0x8000u ? (int32_t)bits : (int32_t)bits - 0x10000);
}
/* These are deferred host requests, consumed by the existing message and
 * StatusCancel owners immediately after original ItemUse returns. */
static void bhSetMessage(int bank, int message)
{
    if (bank != 1 || message <= 0 || message > 65535 || active->message) {
        source_failure = 2; return;
    }
    active->message = (uint16_t)message;
}
static void StatusCancel(S_WORK *st)
{
    (void)st;
    active->close_requested = 1;
    if (pickup_effects) pickup_effects->cancel=1;
}
'''
    prefix += "\n" + pulse_type[0] + "\nstatic PULSE_WORK pulsework;\n"
    prefix += r'''
_Static_assert(sizeof(PULSE_WORK) == 0x120, "PS2 pointer-free pulse layout");
static NJS_TEXTUREH_VTX pulse_vertices[5][4];
static unsigned pulse_draw_count;
static int pulse_draw_failure;
static RecvxInventoryPulseFrame pulse_frame;
static RecvxInventoryDecorationFrame decoration_frame;
static unsigned short flg00, flg01, flg03;
static short u_k, v_k;
static int decoration_capture;
static int window_capture;
static RecvxInventoryPulseDraw window_back;
/* Only PulseMain's health-label animation is accessed from PARTS. These
 * synchronous draw projections have no resource or persistent state owner. */
static struct { struct { float r, g, b; } col; } parts_07b[6];
static struct { unsigned anim; } parts_10b[11];
static const float cen_pos[3][2] = {{0}};
static void njDrawTextureH(NJS_TEXTUREH_VTX *vertices, int count, int texture, int flags)
{
    if (!vertices || count != 4 || texture != 200004 || flags != 1 || pulse_draw_count >= 5u) {
        pulse_draw_failure = 1; return;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!isfinite(vertices[i].x) || !isfinite(vertices[i].y) || !isfinite(vertices[i].z) ||
            !isfinite(vertices[i].u) || !isfinite(vertices[i].v)) {
            pulse_draw_failure = 1; return;
        }
    memcpy(pulse_vertices[pulse_draw_count++], vertices, sizeof(pulse_vertices[0]));
}
static void DrawPoly2D(NJS_POINT2 *positions, NJS_COLOR *colors,
    NJS_COLOR *uv, float priority, unsigned attributes, int texture)
{
    if (window_capture) {
        if (!positions || !colors || priority != -31.0f || attributes != 0x60u ||
            texture != 0 || window_back.count) { pulse_draw_failure = 1; return; }
        /* Original untextured DrawPoly2D does not read its UV argument. */
        for (unsigned i = 0; i < 4u; ++i) {
            if (!isfinite(positions[i].x) || !isfinite(positions[i].y)) {
                pulse_draw_failure = 1; return;
            }
            window_back.vertices[i] = (RecvxInventoryPulseVertex){positions[i].x,
                positions[i].y, 0, 0, 0, colors[i].color, 0};
        }
        window_back.count = 4;
        return;
    }
    if (decoration_capture) {
        if (!positions || !colors || !uv || priority != -21.0f ||
            attributes != 0x80000060u || texture != 2 || decoration_frame.count >= 4u) {
            pulse_draw_failure = 1; return;
        }
        RecvxInventoryPulseDraw *draw = &decoration_frame.strips[decoration_frame.count];
        for (unsigned i = 0; i < 4u; ++i) {
            if (!isfinite(positions[i].x) || !isfinite(positions[i].y)) {
                pulse_draw_failure = 1; return;
            }
            draw->vertices[i] = (RecvxInventoryPulseVertex){positions[i].x,
                positions[i].y, 0, uv[i].tex.u / 256.0f,
                uv[i].tex.v / 256.0f, colors[i].color, 0};
        }
        draw->count = 4;
        ++decoration_frame.count;
        return;
    }
    /* Source DrawPoly2D does not read UV for untextured atr0x60. PulseMain
     * deliberately passes uninitialized uv_ here; never inspect those bytes. */
    if (!positions || !colors || priority != -23.0f || attributes != 0x60u ||
        texture != 0 || pulse_frame.backing_count) { pulse_draw_failure = 1; return; }
    for (unsigned i = 0; i < 4u; ++i) {
        if (!isfinite(positions[i].x) || !isfinite(positions[i].y)) {
            pulse_draw_failure = 1; return;
        }
        pulse_frame.backing[i].x = positions[i].x;
        pulse_frame.backing[i].y = positions[i].y;
        pulse_frame.backing[i].color = colors[i].color;
    }
    pulse_frame.backing_count = 4;
}
static void capture_pulse_begin(void)
{
    window_capture = 0;
    decoration_capture = 0;
    memset(&pulse_frame, 0, sizeof(pulse_frame));
    pulse_draw_count = 0; pulse_draw_failure = 0;
}
static void publish_pulse_draw(unsigned strip, RecvxInventoryPulseDraw *draw)
{
    draw->count = 4;
    for (unsigned i = 0; i < 4u; ++i) {
        const NJS_TEXTUREH_VTX *vertex = &pulse_vertices[strip][i];
        draw->vertices[i] = (RecvxInventoryPulseVertex){vertex->x, vertex->y,
            vertex->z, vertex->u, vertex->v, vertex->bcol, vertex->ocol};
    }
}
'''
    prefix += "\n\n".join(pulse_bodies) + "\n"
    cure = re.search(r"const unsigned char curedata\[10\]\s*=\s*\{.*?\};",
                     source("src/ps2/veronica/prog/item.c"), re.S)
    if not cure:
        raise ValueError("Missing pinned curedata")
    prefix += "\nstatic " + cure[0] + "\n"
    suffix = r'''
static void publish_idle_pulse(RecvxInventoryPulse *output)
{
        output->pulse_flags = pulsework.pulseflg & 0x3fu;
        output->fade_flags = pulsework.fadeflg;
        for (unsigned i = 0; i < 5; ++i) {
            output->left[i] = pulsework.pos_00[i].x;
            output->right[i] = pulsework.pos_01[i].x;
            output->target[i] = pulsework.pos_02[i].x;
            output->left_u[i] = pulsework.uv_00[i].tex.u;
            output->right_u[i] = pulsework.uv_01[i].tex.u;
            output->left_color[i] = pulsework.col00[i].color;
            output->right_color[i] = pulsework.col01[i].color;
            output->left_offset_color[i] = pulsework.ocol00[i];
            output->right_offset_color[i] = pulsework.ocol01[i];
        }
}
static void publish_pulse(RecvxInventoryContextUse *work)
{
        work->pulse_initialized = 1;
        publish_idle_pulse(&work->pulse);
        work->healing_pulse.left = work->healing_pulse.right = 0;
        work->healing_pulse.pulse_flags = pulsework.pulseflg;
        work->healing_pulse.status_flags = swork.statusflg;
}

int recvx_ps2_us_inventory_pulse_init(unsigned health, RecvxInventoryPulse *result)
{
    if (!result || health >= 5u || active) return 1;
    memset(&swork, 0, sizeof(swork));
    memset(&pulsework, 0, sizeof(pulsework));
    swork.hp = (uint8_t)health;
    PulseInit();
    publish_idle_pulse(result);
    return 0;
}

static int project_idle_pulse(unsigned health, const RecvxInventoryPulse *state)
{
    if (!state || health >= 5u || (state->pulse_flags & ~0x3fu) ||
        (state->fade_flags & ~0x1fu) || active) return 1;
    RecvxInventoryPulse initial;
    if (recvx_ps2_us_inventory_pulse_init(health, &initial)) return 1;
    for (unsigned i = 0; i < 5; ++i) {
        if (!isfinite(state->left[i]) || !isfinite(state->right[i]) ||
            state->left[i] < 0 || state->right[i] < state->left[i] ||
            state->right[i] > 216 || state->target[i] != initial.target[i] ||
            state->left_u[i] > 216 || state->right_u[i] > 216) return 1;
    }
    pulsework.pulseflg = state->pulse_flags;
    pulsework.fadeflg = state->fade_flags;
    for (unsigned i = 0; i < 5; ++i) {
        pulsework.pos_00[i].x = state->left[i];
        pulsework.pos_01[i].x = state->right[i];
        pulsework.pos_02[i].x = state->target[i];
        pulsework.uv_00[i].tex.u = state->left_u[i];
        pulsework.uv_01[i].tex.u = state->right_u[i];
        pulsework.col00[i].color = state->left_color[i];
        pulsework.col01[i].color = state->right_color[i];
        pulsework.ocol00[i] = state->left_offset_color[i];
        pulsework.ocol01[i] = state->right_offset_color[i];
    }
    return 0;
}
int recvx_ps2_us_inventory_pulse_tick(unsigned health, RecvxInventoryPulse *state)
{
    if (project_idle_pulse(health, state)) return 1;
    PulseAnim();
    publish_idle_pulse(state);
    return 0;
}

int recvx_inventory_context_use(RecvxInventoryContextUse *work)
{
    if (!work || !work->items || work->item_count < 225u ||
        work->player_base > 48u || (work->player_base & 15u) ||
        work->slot < 1u || work->slot >= 12u || work->item_id >= 156u ||
        ((work->items[work->player_base + work->slot] >> 16) & 255u) != work->item_id)
        return 2;
    if (active) return 1;
    size_t count = 0;
    const uint16_t *types = recvx_ps2_us_inventory_item_types(&count);
    if (!types || count != 156u) return 1;
    const unsigned kind = types[work->item_id] & 0x5fu;
    if (kind == 8u && (work->item_id < 20u || work->item_id >= 30u ||
        work->game_mode > 2u || work->health > 4u || work->previous_health > 4u ||
        work->player_hp < 0)) return 2;
    if (kind == 8u) {
        const unsigned heal = curedata[work->item_id - 20u] & 15u;
        const int32_t add = heal == 1u ? (work->game_mode == 2u ? 100 : 50) :
                            heal == 2u ? (work->game_mode == 2u ? 200 : 100) : 0;
        if (work->player_hp > INT32_MAX - add) return 2;
    }
    if (kind != 8u && kind != 1u && kind != 2u && kind != 4u && kind != 0x10u &&
        kind != 0x20u && kind != 0x40u) return 1;
    if ((kind == 1u || kind == 2u || kind == 0x40u) &&
        (work->callback_flags & 0x200u) && !work->floor_valid) return 1;
    for (unsigned i = 0; i < 156u; ++i) itemdata[i].type = types[i];
    USE_SYS projected = {0};
    projected.itm=work->items; projected.cb_flg=work->callback_flags; projected.st_flg=work->state_flags;
    projected.sb_id=work->interaction_item; projected.stg_no=work->stage; projected.rom_no=work->room;
    projected.gm_mode=work->game_mode; projected.spray_ct=work->spray_count;
    ATR_WORK floor = {work->floor_items[0], work->floor_items[1],
        work->floor_items[2], work->floor_items[3]};
    USE_ROOM projected_room = {&floor};
    memset(&swork, 0, sizeof(swork));
    swork.pip = work->items + work->player_base;
    swork.itemid = work->item_id; swork.listcsr_0 = (uint16_t)work->slot;
    swork.flgchk = work->check_flags; swork.testmode = work->test_mode;
    swork.statusflg = work->status_flags;
    swork.abc = work->health; swork.hp = work->previous_health;
    player.hp = work->player_hp; player.stflg = work->player_status;
    pulsework.pulseflg = work->healing_pulse.pulse_flags;
    active = work; sys = &projected; rom = &projected_room; source_failure = 0;
    use_return_required=1;
    work->close_requested = 0; work->message = 0; work->pulse_initialized = 0;
    work->source_executed = 1;
    work->use_result = ItemUse(&swork);
    work->interaction_item = (uint16_t)sys->sb_id;
    work->callback_flags = sys->cb_flg;
    work->item_id = swork.itemid; work->check_flags = swork.flgchk;
    work->test_mode = swork.testmode; work->status_flags = swork.statusflg;
    work->player_hp = player.hp; work->player_status = player.stflg;
    work->spray_count = sys->spray_ct;
    work->health = swork.abc; work->previous_health = swork.hp;
    if (kind == 8u && (swork.statusflg & 0x20u) && !source_failure) {
        publish_pulse(work);
    }
    active = NULL; sys = NULL; rom = NULL;
    return source_failure;
}

static int pickup_execute(RecvxInventoryContextUse *work,
    const RecvxInventoryPickupContext *context, uint32_t game_flags,
    uint32_t pad_press, unsigned selection, RecvxInventoryPickupEffects *effects,
    int heal_owner)
{
    if (!work || !context || !effects || !work->items || work->item_count < 225u ||
        work->player_base > 48u || (work->player_base & 15u) ||
        !context->item_id || context->item_id >= 156u || work->test_mode > 5u ||
        work->game_mode > 3u || context->stage > 9u || context->room > 127u ||
        context->player > 1u || context->saved_quantity > 255u) return 2;
    if (active) return 1;
    const unsigned id=context->item_id==130u?35u:context->item_id;
    const uint32_t *words=work->items+work->player_base;
    if (words[0]>11u) return 2;
    size_t type_count=0;
    const uint16_t *types=recvx_ps2_us_inventory_item_types(&type_count);
    if (!types || type_count!=156u) return 1;
    for (unsigned i=0;i<156u;++i) itemdata[i].type=types[i];
    const unsigned capacity=(game_flags&0x8000000u)?10u:8u;
    unsigned available=capacity, remaining=getbulletmax[id][work->game_mode];
    for (unsigned slot=1;slot<12u;++slot) {
        const unsigned resident=(words[slot]>>16)&255u;
        if (resident>=156u) return 2;
        if (slot>=2u && slot<capacity+2u) {
            const unsigned occupied=(types[resident]&0x100u)?2u:resident!=0;
            if (occupied>available) return 2;
            available-=occupied;
        }
    }
    if (types[id]&0x200u) for(unsigned slot=2;slot<capacity+2u;++slot) {
        if (((words[slot]>>16)&255u)!=id || (words[slot]&65535u)>=999u) continue;
        const unsigned sum=(words[slot]&65535u)+remaining;
        remaining=sum>999u?sum-999u:0;
        if (!remaining) {available=capacity;break;}
    }
    const int confirm=!(work->status_flags&0x40u) && (pad_press&0x800u) &&
        (work->state_flags&0x4000u) && (work->callback_flags&0x1000u);
    const int direct_use=work->test_mode==4u && confirm && selection==100u;
    if (direct_use) {
        if (!heal_owner) return 1;
        if ((id!=20u && id!=21u && id!=23u) || work->game_mode>2u ||
            work->health>4u || work->previous_health>4u || work->player_hp<0) return 2;
        const unsigned heal=curedata[id-20u]&15u;
        const int32_t add=heal==1u?(work->game_mode==2u?100:50):
                          heal==2u?(work->game_mode==2u?200:100):0;
        if (work->player_hp>INT32_MAX-add) return 2;
    }
    /* Guard unsupported resource owners before entering source, including
     * malformed forced insertion that would overwrite a full final slot. */
    const int insertion=(work->callback_flags&0x800u) ||
        (work->test_mode==0u && (work->callback_flags&0x4000u) &&
            available>=((types[id]&0x100u)?2u:1u)) ||
        (work->test_mode==1u && confirm && selection==100u);
    if (!(work->status_flags&0x100u) && insertion && !direct_use) {
        if (work->callback_flags&0x1000000u) return 1;
        if (!heal_owner && (work->callback_flags&0x400u)) return 1;
        if (!(work->callback_flags&0x400u)) {
            if (!available || ((types[id]&0x100u) && available<2u)) return 1;
            if (id==9u && (work->callback_flags&0x8000u) && !context->weapon_set_available) return 1;
        }
    }
    if ((work->callback_flags&0x1000000u) && work->test_mode==0u) return 1;
    USE_SYS projected={0};
    projected.itm=work->items;projected.sb_id=context->item_id;
    projected.cb_flg=work->callback_flags;projected.st_flg=work->state_flags;
    projected.stg_no=context->stage;projected.rom_no=context->room;
    projected.gm_mode=work->game_mode;projected.gm_flg=game_flags;
    projected.pad_ps=pad_press;projected.mes_sel=selection;projected.ply_id=context->player;
    projected.spray_ct=work->spray_count;
    memset(&swork,0,sizeof(swork));
    swork.pip=work->items+work->player_base;swork.itemid=work->item_id;
    swork.testmode=work->test_mode;swork.statusflg=work->status_flags;
    swork.abc=work->health;swork.hp=work->previous_health;
    player.hp=work->player_hp;player.stflg=work->player_status;
    pulsework.pulseflg=work->healing_pulse.pulse_flags;
    RecvxInventoryPickupEffects requested={0};
    active=work;sys=&projected;pickup_effects=&requested;source_failure=0;
    /* GetItem discards Use_00's return. Undefined herbuse must never be read. */
    use_return_required=0;
    work->source_executed=1;work->close_requested=0;work->message=0;work->pulse_initialized=0;
    GetItem(&swork);
    work->interaction_item=(uint16_t)projected.sb_id;
    work->callback_flags=projected.cb_flg;work->state_flags=projected.st_flg;
    work->test_mode=swork.testmode;work->status_flags=swork.statusflg;
    work->player_hp=player.hp;work->player_status=player.stflg;work->spray_count=projected.spray_ct;
    work->health=swork.abc;work->previous_health=swork.hp;
    if (direct_use && (swork.statusflg&0x20u)) {
        publish_pulse(work);
    }
    requested.message=work->message;*effects=requested;
    active=NULL;sys=NULL;pickup_effects=NULL;
    return source_failure;
}

int recvx_inventory_context_pickup(RecvxInventoryContextUse *work,
    const RecvxInventoryPickupContext *context, uint32_t game_flags,
    uint32_t pad_press, unsigned selection, RecvxInventoryPickupEffects *effects)
{
    return pickup_execute(work,context,game_flags,pad_press,selection,effects,1);
}

int recvx_inventory_context_pickup_plan(const RecvxInventoryHerbPickup *input,
    const RecvxInventoryPickupContext *context, RecvxInventoryHerbPickup *output,
    RecvxInventoryPickupEffects *effects)
{
    if (!input || !context || !output || !effects) return 2;
    uint32_t words[225]={0};memcpy(words,input->items,sizeof(input->items));
    words[224]=context->saved_quantity;
    RecvxInventoryContextUse work={0};
    work.items=words;work.item_count=225;work.item_id=(uint16_t)context->item_id;
    work.callback_flags=input->callback;work.state_flags=input->state;
    work.status_flags=input->status;work.test_mode=(uint8_t)input->testmode;work.game_mode=input->game_mode;
    if (input->testmode>5u) return 2;
    RecvxInventoryPickupEffects prepared={0};
    const int result=pickup_execute(&work,context,input->game,input->pad_press,input->selection,&prepared,0);
    if (result) return result;
    RecvxInventoryHerbPickup next=*input;
    memcpy(next.items,words,sizeof(next.items));next.callback=work.callback_flags;
    next.state=work.state_flags;next.status=work.status_flags;next.testmode=work.test_mode;
    *output=next;*effects=prepared;return 0;
}

int recvx_inventory_context_pulse_tick(const RecvxInventoryHealingPulse *input,
                                      RecvxInventoryHealingPulse *output,
                                      RecvxInventoryPulseDraw *draw)
{
    if (!input || !output || !draw || !isfinite(input->left) || !isfinite(input->right) ||
        input->left < 0 || input->right < input->left) return 2;
    const unsigned kind = input->pulse_flags & 0xc0u;
    if ((input->status_flags & 0x20u) && kind != 0x40u && kind != 0x80u) return 1;
    const float maximum = kind == 0x80u ? 88.0f : 232.0f;
    if (input->right > maximum) return 2;
    if (active) return 1;
    RecvxInventoryHealingPulse next = *input;
    RecvxInventoryPulseDraw prepared = {0};
    if (!(input->status_flags & 0x20u)) { *output = next; *draw = prepared; return 0; }
    memset(&pulsework, 0, sizeof(pulsework));
    memset(&swork, 0, sizeof(swork));
    swork.statusflg = input->status_flags;
    pulsework.pulseflg = input->pulse_flags;
    pulse_draw_count = 0; pulse_draw_failure = 0;
    NJS_POINT2 pos = {176, kind == 0x80u ? 206.0f : 134.0f};
    NJS_COLOR uv = {0};
    if (kind == 0x80u) {
        pulsework.heal_pos00.y = input->left; pulsework.heal_pos01.y = input->right;
        PulsePoisonHealAnim(&pos, &uv);
        next.left = pulsework.heal_pos00.y; next.right = pulsework.heal_pos01.y;
    } else {
        pulsework.heal_pos00.x = input->left; pulsework.heal_pos01.x = input->right;
        PulseHealAnim(&pos, &uv);
        next.left = pulsework.heal_pos00.x; next.right = pulsework.heal_pos01.x;
    }
    next.pulse_flags = pulsework.pulseflg; next.status_flags = swork.statusflg;
    if (pulse_draw_failure || pulse_draw_count != 1) return 1;
    prepared.count = 4;
    publish_pulse_draw(0, &prepared);
    *output = next; *draw = prepared;
    return 0;
}

int recvx_inventory_context_pulse_main(unsigned health, uint32_t *status_flags,
    RecvxInventoryPulse *pulse, RecvxInventoryHealingPulse *healing,
    RecvxInventoryPulseFrame *frame)
{
    if (!status_flags || !pulse || !healing || !frame || health >= 5u) return 2;
    if (active) return 1;
    const int was_healing = (*status_flags & 0x20u) != 0;
    const unsigned kind = healing->pulse_flags & 0xc0u;
    if (was_healing) {
        if (kind != 0x40u && kind != 0x80u) return 1;
        if (!isfinite(healing->left) || !isfinite(healing->right) ||
            healing->left < 0 || healing->right < healing->left ||
            healing->right > (kind == 0x80u ? 88.0f : 232.0f)) return 2;
    }
    if (project_idle_pulse(health, pulse)) return 2;
    swork.statusflg = *status_flags;
    if (was_healing) {
        pulsework.pulseflg = healing->pulse_flags;
        if (kind == 0x80u) {
            pulsework.heal_pos00.y = healing->left;
            pulsework.heal_pos01.y = healing->right;
        } else {
            pulsework.heal_pos00.x = healing->left;
            pulsework.heal_pos01.x = healing->right;
        }
    }
    capture_pulse_begin();
    parts_10b[10].anim = health;
    PulseMain();
    /* Publish accepted source writes before rejecting an unexpected draw.
     * PulseMain itself owns the post-heal PulseInit and all cleared flags. */
    *status_flags = swork.statusflg;
    publish_idle_pulse(pulse);
    healing->status_flags = swork.statusflg;
    healing->pulse_flags = pulsework.pulseflg;
    healing->left = kind == 0x80u ? pulsework.heal_pos00.y : pulsework.heal_pos00.x;
    healing->right = kind == 0x80u ? pulsework.heal_pos01.y : pulsework.heal_pos01.x;
    if (pulse_draw_failure || pulse_draw_count != (was_healing ? 1u : 5u) ||
        pulse_frame.backing_count != 4u) return 1;
    pulse_frame.strip_count = pulse_draw_count;
    pulse_frame.health_animation = parts_10b[10].anim;
    for (unsigned strip = 0; strip < pulse_draw_count; ++strip)
        publish_pulse_draw(strip, &pulse_frame.strips[strip]);
    *frame = pulse_frame;
    return 0;
}

int recvx_inventory_context_decoration_tick(RecvxInventoryDecoration *state,
    RecvxInventoryDecorationFrame *frame)
{
    if (!state || !frame || state->tick > 4u || state->frame > 10u ||
        state->cycle > 10u) return 2;
    if (active) return 1;
    flg00 = state->tick; flg01 = state->frame; flg03 = state->cycle;
    memset(&decoration_frame, 0, sizeof(decoration_frame));
    pulse_draw_failure = 0; window_capture = 0; decoration_capture = 1;
    KazariAnim();
    decoration_capture = 0;
    state->tick = flg00; state->frame = flg01; state->cycle = flg03;
    if (pulse_draw_failure || decoration_frame.count != 4u) return 1;
    *frame = decoration_frame;
    return 0;
}

int recvx_inventory_context_window_back(uint32_t status_flags,
    RecvxInventoryPulseDraw *draw)
{
    if (!draw) return 2;
    if (active) return 1;
    swork.statusflg = status_flags;
    memset(&window_back, 0, sizeof(window_back));
    pulse_draw_failure = 0; decoration_capture = 0; window_capture = 1;
    MultiWindowBack();
    window_capture = 0;
    if (pulse_draw_failure || window_back.count != 4u) return 1;
    *draw = window_back;
    return 0;
}

/* Call-scoped PARTS color projection; no persistent generated controller. */
static void publish_background(RecvxInventoryBackground *state)
{
    for (unsigned i = 0; i < 6u; ++i) {
        state->rgb[i][0] = parts_07b[i].col.r;
        state->rgb[i][1] = parts_07b[i].col.g;
        state->rgb[i][2] = parts_07b[i].col.b;
    }
}
int recvx_inventory_context_background_init(RecvxInventoryBackground *state)
{
    if (!state) return 2;
    if (active) return 1;
    BgColorInit();
    publish_background(state);
    return 0;
}
int recvx_inventory_context_background_tick(uint32_t status_flags,
    RecvxInventoryBackground *state)
{
    if (!state) return 2;
    for (unsigned i = 0; i < 6u; ++i)
        for (unsigned axis = 0; axis < 3u; ++axis)
            if (!isfinite(state->rgb[i][axis])) return 2;
    if (active) return 1;
    for (unsigned i = 0; i < 6u; ++i) {
        parts_07b[i].col.r = state->rgb[i][0];
        parts_07b[i].col.g = state->rgb[i][1];
        parts_07b[i].col.b = state->rgb[i][2];
    }
    swork.statusflg = status_flags;
    BGFadeIn();
    BGFadeOut();
    publish_background(state);
    return 0;
}
'''
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    license_path = UP / "LICENSE"
    notice = "/* Source: AshfordFamily/recvx-decomp, pinned " + PIN + ".\n"
    notice += license_path.read_text(encoding="utf-8") if license_path.exists() else "See upstream source notices.\n"
    notice += "*/\n"
    (out / "inventory_context_use.c").write_text(notice + prefix + "\n\n".join(bodies) + suffix, encoding="utf-8")
    (out / "inventory_context_use.patch").write_text("".join(patches), encoding="utf-8")
    (out / "inventory_context_use.json").write_text(json.dumps({"upstream": PIN,
        "functions": evidence, "scope": "GetItem/ItemUse/Use_00..05, full Pulse family, KazariAnim, MultiWindowBack and BgColorInit/BGFadeIn/Out; existing inventory/player/message/close owners",
        "curedata_sha256": hashlib.sha256(cure[0].encode()).hexdigest(),
        "undefined_return": "ItemUse requires a defined return after partial writes; GetItem discards it without reading herbuse"}, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
