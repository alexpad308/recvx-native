"""Generate the pinned original actor family for production callers."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
from actor_diff import actor_opcodes
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source, function
from make_title_state import extract


def same_modulo_types(a: str, b: str) -> bool:
    """Structural equality ignoring the PS2 typedef spelling (Float/Int/Bool).

    Used only to decide whether a body that differs by a recorded type
    substitution may claim completeness; it never mutates code.
    """
    types = {"Float", "Int", "Bool", "float", "int", "char", "short", "long"}

    def tokens(text: str) -> list[str]:
        out = []
        for m in re.finditer(r"[A-Za-z_]\w*|\d+|[^\s]", text):
            token = m.group(0)
            out.append("<T>" if token in types else token)
        return out

    return tokens(a) == tokens(b)


def block(text, selector):
    match = re.search(rf"^        case {selector}:\s*\{{", text, re.M)
    if not match:
        raise ValueError(f"Common_controll case {selector} moved")
    start = text.index("{", match.start())
    depth, end = 1, start + 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[match.start():end] + "\n        break;\n"


def player_test_policy(name, base):
    """Final reversible pass over the adapted source, before hashing and emission."""
    body = base
    protected = "recvx_actor_player_protected()"
    invincible = "recvx_actor_player_invincible()"

    def once(old, new):
        nonlocal body
        if body.count(old) != 1:
            raise ValueError("Player test operand drift in " + name + ": " + old)
        body = body.replace(old, new, 1)

    # These controllers have a distinct lethal entry, independent of the
    # normal post-damage HP check. Keep the original miss/recovery paths.
    if name in ("bhCheckBullet", "bhCountBullet"):
        once("((plp->at_flg & 0x40000000))",
             "((plp->at_flg & 0x40000000) || recvx_actor_infinite_ammo())")
    elif name == "en15/Throw":
        # The frame-22 grab bypasses CC/BC. Take the authored miss branch
        # before the boss lends its motions and claims player control.
        once("if ((((plp->mode0 != 3)", f"if (!{invincible} && (((plp->mode0 != 3)")
    elif name == "bhEne17_PlayerDGCheck":
        once("    i = 0;", f"    if ({protected} && epw->mtn_no == 2) return 0;\n    i = 0;")
        # Ordinary axe hits preselect death before the 120 HP subtraction.
        # Motion 2 above is a separate, unconditional execution.
        once("if (pl->hp < 120)", f"if (!{protected} && pl->hp < 120 && (!sys->hard_story || pl->hp <= 1))")
    elif name == "bhEne12_BR00":
        once("if (dist < 7.0f &&", f"if (!{protected} && dist < 7.0f &&")
    elif name == "bhEne25_MV01":
        once("(EXP0_UC(0x8) == 0)", f"(EXP0_UC(0x8) == 0) && !{protected}")
    elif name == "bhEne04_PlyDamageCheck":
        # The dog's normal 12 HP hit has the same early death selection.
        once("(plp->hp < 12)", f"(!{protected} && plp->hp < 12 && (!sys->hard_story || plp->hp <= 1))")
    elif name == "bhEne02_MV02":
        once("(plp->hp < 60)", f"(!{protected} && plp->hp < 60)")
    elif name == "bhEne05_MV06":
        once("if (!(plp->flg & 4))", f"if (!{protected} && !(plp->flg & 4))")
    elif name == "bhEne09_AttackCheck":
        once("(plp->hp < 0x50)", f"(!{protected} && plp->hp < 0x50)")
    elif name == "bhEne09_MV13":
        once("if (bhEne09_PlyNageCheck(epw, pl, 15.0f) == 1)",
             f"if (!{protected} && bhEne09_PlyNageCheck(epw, pl, 15.0f) == 1)")
    elif name == "bhEne19_PlyMoveMain":
        # ID19 type 1 drives the player after body contact. Keep the cargo
        # lip solid during fast throws, including the first displacement.
        # A committed fall owns its motion and must not be pulled back.
        anchor = "    stsP = &fwP->ply_act.p_status;"
        once(anchor, """    const int guard_cargo = recvx_actor_player_protected() && fwP->ewP->type == 1 &&
        plP->hp >= 0 && !(plP->flg & 0x2u) &&
        (plP->mode0 == 1 || (plP->mode0 == 5 && (fwP->ply_act.p_status & 1)));

""" + anchor)
        once("if (fwP->trw_spd > 0.8f) ", "if (!guard_cargo && fwP->trw_spd > 0.8f)")
        action = "        tyrant_raw_bhEne_PlyActionMain(plP, &fwP->ply_act);\n    }"
        once(action, action + """

    /* The low wall and the fall floor share the inboard X edge. Use the
     * live wall radius before publishing contact or throw displacement,
     * even if an earlier protected hit left the player on the far side. */
    if (guard_cargo && isfinite(plP->px) && isfinite(plP->pz) &&
        isfinite(plP->pxb) && isfinite(plP->ar) && plP->ar > 0.0f)
    {
        for (int i = 0; i < rom->wal_n; ++i)
        {
            const ATR_WORK* wall = &rom->walp[i];
            if (!(wall->flg & 1u) || wall->type != 1 || !(wall->attr & 2u) ||
                wall->flr_no != plP->flr_no || plP->pz < wall->pz || plP->pz > wall->pz + wall->d)
                continue;

            const float limit = wall->px - plP->ar;
            if (!isfinite(limit) || plP->px <= limit)
                continue;
            const ATR_WORK* edge = bhCheckFloorEnemy(plP->flr_no, wall->px, wall->pz + wall->d * 0.5f);
            if (!edge || edge->prm0 != 19 || edge->prm1 != 6 || edge->px != wall->px)
                continue;

            plP->px = limit;
            if (plP->pxb > limit) plP->pxb = limit;
            PEXP0_F(72) = limit;
            break;
        }
    }""")
        for prm in (1, 6):
            once(f"else if (htP->prm1 == {prm})", f"else if (!{protected} && htP->prm1 == {prm})")
    elif name == "bhEne01Worm_MV01":
        test = "njDistanceP2P((NJS_POINT3*)&plp->px, &pos) < 5.0f"
        once(test, f"!{invincible} && " + test)
    elif name == "bhEne01Worm_MV02":
        # Only the second test starts a new bite. Leave the original motion
        # and input guards on the first test intact for a mid-attachment toggle.
        once("(epw->ct1 >= 4)", f"({invincible} || epw->ct1 >= 4)")
        once("(--epw->ct0 < 0)", f"(!{invincible} && --epw->ct0 < 0)")
    elif name == "bhEne16_MV02":
        test = "(recvx_actor_alfred_effect(epw)->ct0 > 0) && !(plp->stflg & 0x30)"
        once(test, f"!{invincible} && " + test)
    elif name == "bhCheckBombAtari":
        once("if ((((plp->flg & 0x1))", f"if (!{invincible} && (((plp->flg & 0x1))")
    elif name in ("bhEne_AttackHitCheck", "bhEne19_AttackHitCheck", "bhEne19_PlySetDamage",
                  "en15/bhEne15_AttackPlayerCC", "en15/bhEne15_AttackPlayerBC",
                  "en15/bhEne15_AttackPlayerSS", "en15/AbleToFall"):
        guard = {"bhEne_AttackHitCheck": "pl == plp && " + invincible,
                 "en15/AbleToFall": "pp == plp && " + protected}.get(name, invincible)
        body = body.replace("{", "{\n    if (" + guard + ") return 0;", 1)

    # Only project the original untargetable bit at damage reads. Never set
    # it on the shared player, where it also controls motion and input.
    if re.search(r"\b(?:bhEne|bhEff|bhCheckWall)", name) and name not in ("bhEne05_MV06", "bhEne12_BR00", "bhEne01Worm_MV02"):
        body = re.sub(r"\b(?:plp|plP|pl)->(?:flg & (?:0x4|4|0x6)|stflg & 0x80000000)\b",
                      lambda m: f"(({m[0]}) | ({invincible} ? " +
                      ("0x80000000u" if "stflg" in m[0] else "4u") + " : 0u))", body)

    if name == "bhEne01_MV02":
        once("((recvx_actor_source_rand() % 10) == 1)", "recvx_actor_zombie_fast_walk(epw)")
    elif name == "bhEne01_Brain00":
        # A missing route endpoint returns 0xff without writing pos. The
        # adjacent Brain02 already follows the player on a missed route.
        once("NJS_POINT3 pos;", "NJS_POINT3 pos = { plp->px, plp->py, plp->pz };")
    elif name == "bhEne01_DmgCheckType00":
        # Gate both parts before either the leg reaction or forced HP write.
        once("if ((epw->mdlver != 31)", "if (!recvx_actor_zombie_strong(epw) && (epw->mdlver != 31)")
    elif name == "bhCheckGunAtari":
        # bhEff013 tests only the last six units. Its own launch point is
        # borrowed synchronously, never staged in the actor or effect pool.
        once("int bhCheckGunAtari(GA_WORK* gap)",
             "static int recvx_gun_contact(GA_WORK* gap, const O_WRK *bolt)")
        once("\n        if (nr < 15.0f)", """
        if (bolt && wno == 10 && sys->hard_story && pp->id == 1)
        {
            recvx_actor_normal_bolt_damage(pp, kno, bolt);
        }
        else if (nr < 15.0f)""")

    # Hard runs the Normal PS2 tables. Adjust only initial rolls, before any
    # HP copies into linked actors or phase bookkeeping. Never rescale saves.
    if name == "bhEne01_Init":
        personal = "epw->hp += (epw->hp * en01_PersonalType[EXP0_I(0x4C)].add_hp) / 100;"
        once(personal, personal + "\n    if (sys->hard_story) epw->hp = (epw->hp * 17 + 5) / 10;")
    elif name in ("bhEne01_NG00", "bhEne01_NG02"):
        standing = name == "bhEne01_NG00"
        original = "en01_PersonalType[EXP0_I(0x4C)].add_atk + " + ("10" if standing else "5")
        # Keep the original 25/60 damage events, escape counter and leg clamp.
        # Match the attacking zombie, even in mixed rooms or with a borrowed player model.
        graveyard = "(frm == 25 ? 55 : 60)" if standing else "25"
        regular = ("(sys->ply_id == 2 ? 161 : sys->ply_id == 0 ? (frm == 25 ? 85 : 90) : (frm == 25 ? 55 : 65))"
                   if standing else "(sys->ply_id == 2 ? 80 : sys->ply_id == 0 ? 40 : 30)")
        hard = f"((epw->mdlver == 9 || epw->mdlver == 10) ? {graveyard} : {regular})"
        once("pl->hp -= " + original + ";", "pl->hp -= sys->hard_story ? " + hard + " : " + original + ";")
    elif name in ("bhEne05_Init", "bhEne09_Init"):
        table = "recvx_en05_ENE05_HITPOINT" if name == "bhEne05_Init" else "recvx_en09_en09_hp_tbl"
        roll = re.findall(r"epw->hp = " + table + r"\[0\][^;]+;", body)
        if len(roll) != 1:
            raise ValueError("Normal HP roll drift " + name)
        ratio = 14 if name == "bhEne05_Init" else 15
        once(roll[0], roll[0] + f"\n        if (sys->hard_story) epw->hp = (epw->hp * {ratio} + 5) / 10;")
    elif name == "bhEne19_Init":
        # The cargo launcher uses hp<0 and the phase change uses hp_bak.
        entry = "tyrant_En19HpTbl[sys->gm_mode][ewP->type]"
        once(entry, f"(sys->hard_story ? ({entry} * 6) / 5 : {entry})")
    elif name == "bhEne23_Init":
        once("epw->hp = ((sys->gm_mode != 2) ? 250 : 160) - ((sys->gm_mode != 2) ? 100 : 50);",
             "epw->hp = sys->hard_story ? 225 : ((sys->gm_mode != 2) ? 250 : 160) - ((sys->gm_mode != 2) ? 100 : 50);")
        once("epw->hp     = (sys->gm_mode != 2) ? 250 : 160;",
             "epw->hp     = sys->hard_story ? 375 : (sys->gm_mode != 2) ? 250 : 160;")
        once("EXP0_I(276) = (sys->gm_mode != 2) ? 100 : 50;",
             "EXP0_I(276) = sys->hard_story ? 150 : (sys->gm_mode != 2) ? 100 : 50;")
    else:
        initial = {
            "bhEne26_Init": ("200", 300), "bhEne22_Init": ("250", 400),
            "bhEne02_Init": ("(sys->gm_mode != 2) ? 300 : 200", 450),
            "en15/Init": ("600", 720), "bhEne12_Init": ("300", 360),
            "bhEne13_Init": ("(sys->gm_mode != 2) ? 700 : 400", 840),
        }.get(name)
        if initial:
            original, hard_hp = initial
            once(f"epw->hp = {original};", f"epw->hp = sys->hard_story ? {hard_hp} : {original};")

    # Only bounded original contact damage. Do not touch scripted kills,
    # percent attacks, poison, weak points or the linear launcher's final hit.
    if name in ("bhEne02_MV02", "bhEne02_MV03", "bhEne02_MV04", "bhEne02_DD00",
                "bhEne05_MV03", "bhEne05_MV05", "bhEne05_MV15", "bhEne05_MV17",
                "bhEne09_MV07", "bhEne09_MV12", "bhEne09_PlyNageCheck", "bhEne09_CollChkArm2",
                "en15/bhEne15_AttackPlayerCC", "en15/bhEne15_AttackPlayerBC",
                "en15/bhEne15_AttackPlayerSS", "bhEne19_PlySetDamage",
                "bhEne22_PlyerHitCheck", "bhEne22_MV04", "bhEne23_MV10", "bhEne26_NG00"):
        body, hits = re.subn(r"((?:plp|plP|pl)->hp -= )(0x[\dA-F]+|\d+|damage|PlyDmgTbl\[dmg_mod\]);",
            r"\1sys->hard_story ? ((\2) * 6 + 2) / 5 : (\2);", body)
        if not hits:
            raise ValueError("Hard contact damage drift " + name)

    # Clamp inside the hit, before original lethal branches read HP. Direct
    # trap kills and the original nonlethal fixups keep their existing guards.
    if name == "en15/PoisonAttack":
        call = "if (recvx_en15_bhEne15_AttackPlayerSS(&col, &attack_v, 3) == 0)"
        once(call, "const int hp_before_cloud = plp->hp;\n    " + call)
        # Refund at most the amount actually charged (Hard may charge 4).
        once("plp->hp += 3;", "plp->hp += (recvx_actor_player_protected() && hp_before_cloud - plp->hp < 3 ? hp_before_cloud - plp->hp : 3);")

    # Tie later bites to the same grab only. The source's next case 0
    # starts a fresh attack, including when the attacker slot is unchanged.
    grab = name in ("bhEne01_NG00", "bhEne26_NG00", "bhEne03_NG00", "bhEne03_NG01")
    if grab:
        start = ("plp" if name.startswith("bhEne03") else "pl") + "->mode0 = 4;"
        once(start, "recvx_actor_begin_player_grab();\n        " + start)

    # Only direct attacks with lethal HP semantics. Excludes PS2 nonlethal
    # clamps (leg bites, parasites, etc.), the poison cloud debit/refund,
    # scripted deaths and executions. The worm and Steve mix both kinds.
    contact = grab or name in (
        "bhEff_Sub350", "bhEff_E03_Acid", "bhEff_E12_FrameLiquid", "bhEff_E14_Fire",
        "bhCheckBombAtari", "bhEne04_MV07", "bhEne04_MV09", "bhEne23_MV10",
        "bhEne05_MV03", "bhEne05_MV05", "bhEne05_MV15", "bhEne05_MV17",
        "en15/bhEne15_AttackPlayerCC", "en15/bhEne15_AttackPlayerBC", "en15/DrivePlayer",
        "bhEne09_MV07", "bhEne09_MV12", "bhEne09_PlyNageCheck", "bhEne09_CollChkArm2",
        "bhEne19_PlySetDamage", "bhEne13B_MV01", "bhEne16_MV02", "bhEne21_NG00",
        "bhEne22_PlyerHitCheck", "bhEne22_MV04", "bhEne29_PlySetDamage")
    mixed_hit = {"bhEne02_MV02": "((30) * 6", "bhEne02_MV04": "((30) * 6",
                 "bhEne17_PlayerDGCheck": "pl->hp -= 120;"}.get(name)

    def damage(m):
        indent, statement, player = m.groups()
        player = player or "plp"
        if re.search(r"hp\s*=(?!=)", statement) and name != "bhEne16_MV02":
            return indent + "{ if (!" + protected + ") { " + statement + " } }"
        hp = player + "->hp"
        if contact or (mixed_hit and mixed_hit in statement):
            source = "epw" if grab else "NULL"
            result = f"recvx_actor_contact_hp(hp_before_hit, {hp}, {source})"
        else:
            result = f"recvx_actor_player_damage_hp(hp_before_hit, {hp}, sys->gm_mode)"
        return (indent + "{ if (!" + invincible + " && !recvx_actor_player_full_hp()) { "
                "const int hp_before_hit = " + hp + "; " + statement + " " + hp +
                " = " + result + "; } }")

    if re.search(r"(?:bhEne|bhEff|bhCheckBombAtari|en15/)", name):
        body = re.sub(r"(?m)^([ \t]*)((plp|plP|pl)->hp\s*(?:-=|\+=|--|=(?!=))[^;\n]*;"
                      r"|recvx_actor_bomb_delta\(&plp->hp, -d(?:min|max)\);)", damage, body)
        body = re.sub(r"plp->stflg \|= 0x(?:80000|200000);",
                      lambda m: "{ if (!recvx_actor_player_full_hp()) " + m[0] + " }", body)
    if contact or mixed_hit:
        expected = {"bhEne04_MV07": 3, "bhEne03_NG01": 2, "bhCheckBombAtari": 2,
                    "bhEne13B_MV01": 2, "bhEne16_MV02": 3, "bhEne22_PlyerHitCheck": 2}.get(name, 1)
        if body.count("recvx_actor_contact_hp(") != expected:
            raise ValueError("Hard player contact drift " + name)
    if body == base:
        return body, None
    a, b = base.splitlines(True), body.splitlines(True)
    spans = [(k, l, a[i:j], b[k:l]) for tag, i, j, k, l in
             actor_opcodes(a, b) if tag != "equal"]
    for k, l, before, after in reversed(spans):
        if b[k:l] != after:
            raise ValueError("Player test inverse span drift: " + name)
        b[k:l] = before
    if "".join(b) != base:
        raise ValueError("Player test inverse failed: " + name)
    return body, {"inverse_first_to_adapted_sha256": hashlib.sha256(base.encode()).hexdigest(),
                  "line_spans": spans}


def main():
    if source_pin() != PIN:
        raise ValueError("Review actor family before changing the PS2 pin")
    types = source("include/ps2/veronica/prog/types.h")
    layouts = []
    for name in ("O_WORK", "ML_WORK", "NJS_MDATA2_MOD", "MN_WORK", "CPCL", "ATR_WORK", "BH_PWORK", "O_WRK", "ETTY_WORK", "BH_SCEWORK", "STG_WORK", "EF_WORK", "BP_WORK", "POINT", "UV_WORK", "EFF_ANIM", "WPNDAMAGE_WORK", "GA_WORK", "LGT_WORK"):
        layout = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", types, re.S)
        if not layout:
            raise ValueError(name)
        layouts.append(re.sub(r"//[^\n]*", "", layout[0]))
    license_text = (UP / "LICENSE").read_text(encoding="utf-8")
    pouch_header = source("include/ps2/veronica/prog/playpch.h")
    for name in ("_search", "PP_WORK"):
        layout = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*\w+;", pouch_header, re.S)
        if not layout:
            raise ValueError("Pouch layout drift: " + name)
        layouts.append(re.sub(r"//[^\n]*", "", layout[0]))
    # Pointer-free original Clpn scratch layout, shared by the complete ordinary
    # controller and its complete hair arithmetic helper.
    object_header = source("include/ps2/veronica/prog/objitm.h")
    hair_layout = re.search(r"typedef struct HAIR_WORK\s*\{.*?\}\s*HAIR_WORK;", object_header, re.S)
    if not hair_layout:
        raise ValueError("Clpn HAIR_WORK layout drift")
    layouts.append(re.sub(r"//[^\n]*", "", hair_layout[0]))
    notice = f"/* Generated from AshfordFamily/recvx-decomp {PIN}.\n{license_text}*/\n"
    types_prefix = '''#pragma once
#include <stdint.h>
#include <stddef.h>
/* Native-only field view consumed by Motion/njplus, not a Ninja/disk object ABI.
 * Original work structures below retain all fields and native pointers. */
/* Reuse the canonical Ninja geometry declarations used by opening/title.
 * This header is included by multiple source families in one translation
 * unit; keeping one guarded owner avoids incompatible duplicate typedefs. */
#include "versions/ps2/runtime/opening_geometry.h"
typedef struct NJS_CNK_MODEL { short *plist; size_t plist_size; int *vlist; size_t vlist_size; } NJS_CNK_MODEL;
typedef struct NJS_CNK_OBJECT { float pos[3]; int ang[3]; unsigned evalflags; NJS_CNK_MODEL *model;
    struct NJS_CNK_OBJECT *child, *sibling; /* Native links, never PS2 disk offsets. */
} NJS_CNK_OBJECT;
typedef struct NJS_TEXLIST NJS_TEXLIST;
typedef struct NJS_LIGHT_PTR NJS_LIGHT_PTR; /* Device-owned; never dereferenced here. */
typedef NJS_POINT3 NJS_VECTOR;
typedef union { unsigned int color; struct { unsigned char b,g,r,a; } argb; } NJS_COLOR;
typedef struct { float x,y,z,w; } RecvxActorLaserPoint4;
typedef struct { NJS_POINT3 *p; NJS_COLOR *col; void *tex; int num; } NJS_POINT3COL;
typedef float NJS_MATRIX[16];
typedef struct { float px,py,pz,vx,vy,vz; } NJS_LINE;
typedef NJS_LINE NJS_PLANE;
typedef struct { NJS_POINT3 c1,c2; float r; } NJS_CAPSULE;
typedef struct { NJS_POINT3 v[8]; } NJS_BOX;
/* Renderer-only records stay opaque in this actor/link experiment. These
 * sizes preserve O_WRK's tail extent; polygon vertex fields are not read. */
/* NJS_POLYGON_VTX and NJS_TEXTURE_VTX come from the guarded Ninja headers. */
/* Katana NJD layout (x,y,z,col,u,v = 24 bytes); bhSetEffectTb writes the
 * quad corners. The 24-byte extent matches the previous opaque stub. */
typedef struct { float key[3]; } NJS_MKEY_F_MOD;
typedef struct { short key[3]; } NJS_MKEY_A_MOD;
'''
    parts = ['#define RECVX_ACTOR_SOURCE_IMPLEMENTATION 1\n#include "versions/ps2/runtime/actor_graph.h"\n#include "versions/ps2/runtime/inventory_combine.h"\n#include "versions/ps2/runtime/inventory_navigation.h"\n#include "opening_types.h"\n#include <string.h>\n#include <math.h>\n#define TRUE 1']
    particle_header = source("include/ps2/veronica/prog/effsub3.h")
    for name in ("EFF302PRM_WORK", "PD_WORK", "PT_WORK", "E02_WORK", "E02_WRK", "E17_WORK"):
        layout = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", particle_header, re.S)
        if not layout:
            raise ValueError("Particle layout drift: " + name)
        layouts.append(re.sub(r"//[^\n]*", "", layout[0]))
    parts.append("typedef struct { float x, z; } NJS_POINT2_XZ;\n")
    steve_effects = source("include/ps2/veronica/prog/effsub4.h")
    layouts.append(steve_effects[steve_effects.index("typedef struct D_WORK"):steve_effects.index("typedef struct EFFSUB367_WORK")])
    receipts, diffs = [], []

    def record(name, old, new, *, replacements=()):
        # Preserve each source short-circuit condition. Resolve the live enemy
        # parent only where the original expression actually reads its status.
        parent_status_operands = {
            "bhControlEnemy": ("BH_PWORK", "ep", "eneset.c"),
            "bhCheckEnemies": ("O_WRK", "enep", "hitchk.c"),
            "bhSearchNearEnemyB": ("O_WRK", "epp", "pwksub.c"),
            "bhSearchNearEnemy": ("O_WRK", "epp", "pwksub.c"),
            "bhSearchNearEnemy2": ("O_WRK", "epp", "pwksub.c"),
            "bhSearchNextEnemy": ("O_WRK", "epp", "pwksub.c"),
            "bhSearchEnemy": ("O_WRK", "ewP", "playpch.c"),
            "bhCheckGunAtari": ("O_WRK", "pp", "weapon.c"),
            "bhCheckFlyAtari": ("O_WRK", "pp", "weapon.c"),
        }
        appearance_joint_replacements = []
        appearance_joint_counts = {
            "bhCPM2_act_wpn": ("9", 2, 1),
            "bhCPM2_act_atk": ("9", 2, 4),
            "bhCPM2_act_rld": ("9", 0, 9),
            "bhCPM2_act_atk_pch": ("9", 0, 1),
            "CheckGunHit": ("obj_no", 1, 0),
            "bhCPM2_act_scp": ("9", 1, 1),
        }
        if name in appearance_joint_counts:
            node, matrix_count, position_count = appearance_joint_counts[name]
            # The scope source already has its validated raw matrix operands.
            matrix = f"&plp->mlwP->owP[{node}].mtx"
            position = matrix + "[12]"
            if name == "bhCPM2_act_scp":
                matrix = "recvx_actor_model_joint_matrix(plp->mlwP, 9)"
                position = f"&(*{matrix})[12]"
            expected = new
            joint = f"recvx_actor_player_weapon_joint(plp, {node}, &weapon_joint)"
            for before, after, count in ((position, f"&(*{joint})[12]", position_count),
                                         (matrix, joint, matrix_count)):
                if new.count(before) != count:
                    raise ValueError("Player appearance joint operand drift: " + name)
                if count:
                    new = new.replace(before, after)
                    appearance_joint_replacements.append((before, after))
            start = new.index("{") + 1
            new = new[:start] + "\n    NJS_MATRIX weapon_joint;" + new[start:]
            inverse = new[:start] + new[start:].removeprefix("\n    NJS_MATRIX weapon_joint;")
            for before, after in appearance_joint_replacements:
                inverse = inverse.replace(after, before)
            if inverse != expected:
                raise ValueError("Player appearance joint inverse drift: " + name)
        hand_action_replacements = []
        if name in ("bhCPM2_act_rld", "bhCPM2_act_atk_pch", "bhCPM2_act_atk"):
            expected = {"bhCPM2_act_rld": (2, 2, 1), "bhCPM2_act_atk_pch": (2, 2, 0),
                        "bhCPM2_act_atk": (4, 5, 0)}[name]
            for before, after, count in zip(
                    ("sys->obwp->flg", "sys->obwp->mode0", "sys->obwp->mlwP->objP[2].evalflags"),
                    ("(*recvx_actor_player_hand_flags())", "(*recvx_actor_player_hand_mode())",
                     "(*recvx_actor_player_hand_node_flags(2u))"), expected):
                if old.count(before) != count or new.count(before) != count:
                    raise ValueError("Player action hand operand drift: " + name)
                if count:
                    hand_action_replacements.append((before, after))
            previous = new
            for before, after in hand_action_replacements:
                new = new.replace(before, after)
            inverse = new
            for before, after in reversed(hand_action_replacements):
                inverse = inverse.replace(after, before)
            if inverse != previous:
                raise ValueError("Player action hand inverse drift: " + name)
        parent_status_replacements = []
        if name in parent_status_operands:
            kind, actor, _ = parent_status_operands[name]
            before = "((" + kind + "*)" + actor + "->lkwkp)->stflg"
            after = "recvx_actor_parent_status(" + actor + ")"
            if old.count(before) != 1 or new.count(before) != 1:
                raise ValueError("Parent status source operand drift: " + name)
            previous = new
            new = new.replace(before, after, 1)
            if new.replace(after, before, 1) != previous:
                raise ValueError("Parent status operand inverse drift: " + name)
            parent_status_replacements.append((before, after))
        event_flag_replacements = []
        event_flag_calls = {
            "bhCPM2_act_wpn": (("bhCkFlg", 74, 1), ("bhStFlg", 75, 2)),
            "bhCPM2_act_atk": (("bhCkFlg", 74, 1),),
            "bhCPM2_act_atk_pch": (("bhCkFlg", 74, 1),),
        }
        for callee, bit, count in event_flag_calls.get(name, ()):
            before = f"{callee}(sys->ev_flg, {bit})"
            after = f"{callee}(recvx_actor_player_event_flags({bit}u), {bit})"
            if old.count(before) != count or new.count(before) != count:
                raise ValueError("Live event flag source operand drift: " + name)
            new = new.replace(before, after)
            event_flag_replacements.append((before, after))
        # These callers discard the hit pointer and then consume the position.
        # A source miss leaves it untouched; keep a checked refusal before an
        # uninitialized local can be read, rather than inventing a water height.
        water_replacements = []
        if name in ("bhEne01_DD00", "bhEne01_DD02", "bhEne01_DD02B",
                    "bhEne_SetDFireEffect2", "bhEne01_LinkFireEffect"):
            before, after = "bhCheckL2Water(", "recvx_actor_water_position_required("
            if new.count(before) != 1:
                raise ValueError("Discarded water-position caller drift: " + name)
            new = new.replace(before, after, 1)
            water_replacements.append((before, after))
        scope_entry_replacements = []
        if name in ("bhCPM2_act_suw", "bhCPM2_act_rld"):
            for field, value in (("pe_ax", 0), ("pe_pers", 11832)):
                operand = re.search(rf"cam\.{field}\s*=\s*{value};", new)
                if operand is None or new.count(operand[0]) != 1:
                    raise ValueError("Player eye entry operand drift: " + name + "/" + field)
                scope_entry_replacements.append((operand[0], f"*recvx_actor_player_eye_{field}() = {value};"))
            previous = new
            for before, after in scope_entry_replacements:
                new = new.replace(before, after, 1)
            inverse = new
            for before, after in reversed(scope_entry_replacements):
                inverse = inverse.replace(after, before, 1)
            if inverse != previous:
                raise ValueError("Player eye entry inverse drift: " + name)
        cursor_replacements = []
        if "sys->yk_ct" in new:
            before, after = "sys->yk_ct", "(*recvx_actor_casing_cursor())"
            new = new.replace(before, after)
            cursor_replacements.append((before, after))
        cpcl_row_replacements = []
        if name == "bhCheckCapCol2Capsule":
            # Admit only the actual row being consumed. The same-joint row is
            # an arbitrary signed XYZ offset, not another capsule/sentinel.
            for before in ("        jnt_a = cpcl->jnt_a;", "            ofp.x = 0.1f * cpcl->jnt_a;"):
                after = before[:len(before) - len(before.lstrip())] + "recvx_actor_cpcl_row(pp, cpcl);\n" + before
                if new.count(before) != 1:
                    raise ValueError("CPCL row source operand drift")
                cpcl_row_replacements.append((before, after))
                new = new.replace(before, after, 1)
        firearm_joint_replacements = []
        if name in ("bhCheckGunAtari", "bhCheckFlyAtari"):
            # Keep authored target filters and damage prefixes. Validate the
            # descriptor at each source loop condition, and only the actual
            # matrix node immediately before the first XYZ read.
            # 先按原分支排除休眠、关联父对象和直击槽，再校验实际参与碰撞的胶囊。
            if name == "bhCheckGunAtari":
                before = "            ap.x = 0.5f * (pp->watr.c1.x + pp->watr.c2.x);"
                after = "            recvx_actor_gun_target_capsule(pp);\n" + before
            else:
                before = "npCollisionCheckSC(&spr, &pp->watr)"
                after = "(recvx_actor_gun_target_capsule(pp), " + before + ")"
            if new.count(before) != 1: raise ValueError("Firearm target capsule operand drift")
            firearm_joint_replacements.append((before, after))
            count = 2 if name == "bhCheckGunAtari" else 1
            before = "(int)pp->mlwP->obj_num"
            after = "recvx_actor_player_gun_model_count(pp)"
            if new.count(before) != count: raise ValueError("Firearm model count operand drift")
            firearm_joint_replacements.append((before, after))
            sites = [("sca.x = px - pp->mlwP->owP[j].mtx[12];", "j"),
                     ("sca.x = px - pp->mlwP->owP[i].mtx[12];", "i"),
                     ("ps.x = pp->dpx - pp->mlwP->owP[kno].mtx[12];", "kno")] if name == "bhCheckGunAtari" else [
                     ("sca.x = gap->px - pp->mlwP->owP[j].mtx[12];", "j")]
            for before, node in sites:
                if new.count(before) != 1: raise ValueError("Firearm joint operand drift")
                indent = re.search(r"^([ \t]*)" + re.escape(before), new, re.M)[1]
                firearm_joint_replacements.append((before,
                    "(void)recvx_actor_player_gun_joint(pp, " + node + ");\n" + indent + before))
            for table in ("EneDamNear", "EneDamMid", "EneDamFar"):
                before = table + "[pp->id]"
                after = "recvx_actor_gun_damage_row(pp, " + table + ")"
                count = 4 if name == "bhCheckGunAtari" else 1
                if new.count(before) != count: raise ValueError("Firearm damage row operand drift")
                firearm_joint_replacements.append((before, after))
            previous = new
            for before, after in firearm_joint_replacements: new = new.replace(before, after)
            inverse = new
            for before, after in reversed(firearm_joint_replacements): inverse = inverse.replace(after, before)
            if inverse != previous: raise ValueError("Firearm joint operand inverse drift")
        part_tree_local_replacements = []
        local_tree_callers = {"bhEne04_CollCheckWall": 2, "bhEne09_PlayerLink": 1}
        if name in local_tree_callers:
            calls = re.findall(r"bhEne_CalcPartsPos\([^;\n]*, ply_tree, [^;\n]*\);", new)
            if len(calls) != local_tree_callers[name]:
                raise ValueError("Part-position local tree caller drift: " + name)
            previous = new
            for before in calls:
                after = before.replace("bhEne_CalcPartsPos(", "recvx_actor_parts_position_local(", 1)
                after = after[:-2] + ", sizeof(ply_tree));"
                if new.count(before) != 1:
                    raise ValueError("Part-position local tree call ambiguity")
                new = new.replace(before, after, 1)
                part_tree_local_replacements.append((before, after))
            inverse = new
            for before, after in reversed(part_tree_local_replacements):
                inverse = inverse.replace(after, before, 1)
            if inverse != previous:
                raise ValueError("Part-position local tree caller inverse drift")
        # Only an opted-in live player firearm borrows this command. Keep
        # enemy searches, scoped shots and projectile updates source-owned.
        shoulder = []
        # A geometrically confirmed shoulder bullet may be consumed on a
        # later enemy tick. The same latch covers confirmed MV04 gun hits.
        if name in ("bhEne01_DmgCheck","bhEne04_DmgChk","bhEne09_DmgCheck","bhEne26_DmgCheck"):
            level="(plp->at_flg & " + ("0x2" if name=="bhEne26_DmgCheck" else "2") + ")"
            shoulder.append((level,"("+level+" && !recvx_actor_aimed_contact(epw))",1))
        if name=="bhEne_InitDamage":
            shoulder.append(("epw->comb_flg &= ~0x70;", "epw->comb_flg &= ~0x70;\n    recvx_actor_clear_aimed_contact(epw);",1))
        if name == "bhCPM2_act_suw":
            shoulder.append(("if (bhSearchNearEnemy(plp,",
                             "if (!recvx_actor_source_active->shoulder_aim && bhSearchNearEnemy(plp,", 1))
        if name == "SetLockOnDirection":
            shoulder.append(("topP = bhSearchEnemy(pwP,",
                             "topP = recvx_actor_source_active->shoulder_aim ? NULL : bhSearchEnemy(pwP,", 1))
        if name == "bhCheckGunAtari":
            # Observe the actual wall endpoint without a second gun pass.
            shoulder.append(("    watflg = 0;",
                "#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)\n"
                "    if (walhit && recvx_actor_source_active->shoulder_aim) recvx_actor_trace_wall(&wps);\n"
                "#endif\n    watflg = 0;", 1))
        if name in ("bhCPM2_act_atk", "CheckGunHit"):
            count = 2 if name == "bhCPM2_act_atk" else 1
            indent = " " * (16 if count == 2 else 4)
            node = "obj_no" if name == "CheckGunHit" else "9"
            shoulder.append(("bhCheckGunAtari(&gap);",
                             "recvx_actor_shoulder_shot(&gap, " + node + ");\n" + indent + "bhCheckGunAtari(&gap);", count))
        before_shoulder = new
        for old_call, changed_call, count in shoulder:
            if new.count(old_call) != count:
                raise ValueError("Shoulder firearm caller drift: " + name)
            new = new.replace(old_call, changed_call)
        inverse_shoulder = new
        for old_call, changed_call, count in reversed(shoulder):
            inverse_shoulder = inverse_shoulder.replace(changed_call, old_call)
        if inverse_shoulder != before_shoulder:
            raise ValueError("Shoulder firearm inverse drift: " + name)
        # Restrict target selection, without advancing the source death flag.
        combat = []
        target = {
            "bhCheckGunAtari": "pp", "bhCheckFlyAtari": "pp", "bhCheckKnifeAtari": "pp",
            "bhCheckBombAtari": "pp", "bhSetBowDamage": "pp", "bhEff013": "ep",
            "bhSearchNearEnemy": "epp", "bhSearchNextEnemy": "epp",
            "bhSearchNearEnemyB": "epp", "bhSearchEnemy": "ewP",
        }.get(name)
        if target:
            mask = "0x8002" if name == "bhSearchNearEnemyB" else "0x2"
            gate = f"(!({target}->flg & {mask}))"
            check = "recvx_actor_aim_dead" if name in (
                "bhSearchNearEnemy", "bhSearchNextEnemy", "bhSearchEnemy") else "recvx_actor_terminal"
            reject = f"{check}(recvx_actor_source_active, {target})"
            if name == "bhSearchNearEnemy":
                reject = f"(full_circle ? {reject} : recvx_actor_terminal(recvx_actor_source_active, {target}))"
            combat.append((gate, f"({gate} && !{reject})"))
        if name == "bhSearchNearEnemy":
            # Only the player's unbounded raise bypasses the strict rear dot test.
            # Keep the original range and zero sentinel for non-player searches.
            combat.append(("ar = *r;", """ar = *r;
    const int full_circle = pp == plp && ar == 0 && recvx_actor_source_active->classic_auto_aim;
    float best_facing = 0.0f;"""))
            combat.append(("if ((njInnerProduct(&vc0, &vc1) < er) && (bhCheckC2WallN(&cap, 0x40000400) == 0) && ((ln < nr) || (nr == 0)))",
                """const float facing = njInnerProduct(&vc0, &vc1);
            if ((full_circle || facing < er) && (bhCheckC2WallN(&cap, 0x40000400) == 0) &&
                (full_circle ? (idx < 0 || ln < nr || (ln == nr && facing < best_facing))
                             : (ln < nr || nr == 0)))"""))
            combat.append(("idx = i;", "idx = i;\n                best_facing = facing;"))
        if name == "bhCalcLockEneYR":
            combat.append(("return 10430.381f * atan2f(-vec.x, -vec.z);",
                "return recvx_actor_lock_yaw(pp, ewp, (int)(10430.381f * atan2f(-vec.x, -vec.z)));"))
        if name == "bhSearchEnemy":
            combat.append(("p_cs = njCos(rng);", """p_cs = njCos(rng);
    const int full_circle = rng == 32768 && recvx_actor_source_active->classic_auto_aim;"""))
            combat.append(("if ((p_cs * dst) <= njInnerProduct(&vct0, &vct1))",
                           "if (full_circle || (p_cs * dst) <= njInnerProduct(&vct0, &vct1))"))
            combat.append(("lstP->dir = (int)(10430.381f * atan2f(vct1.x, vct1.z)) + 32768;",
                           """lstP->dir = full_circle && vct1.x == 0.0f && vct1.z == 0.0f
                        ? pwP->ay : (int)(10430.381f * atan2f(vct1.x, vct1.z)) + 32768;"""))
            combat.append(("if (scnP->dst >= dst)", """if (scnP->dst > dst || (scnP->dst == dst && (!full_circle ||
                            recvx_actor_turn_distance(lstP->dir, pwP->ay) < recvx_actor_turn_distance(scnP->dir, pwP->ay))))"""))
        if name == "SetLockOnDirection":
            # Only the split-arm branch uses a second target to compute the yaw.
            combat.append(("*ppP->endPP++ = topP->ewP;", """*ppP->endPP++ = topP->ewP;
        recvx_actor_weapon_lock(topP->ewP, (ppP->mode & 0x10) && tgtP ? tgtP->ewP : NULL);"""))
        before_combat = new
        for gate, replacement in combat:
            if new.count(gate) != 1:
                raise ValueError("Combat target drift: " + name + ": " + gate)
            new = new.replace(gate, replacement)
        inverse_combat = new
        for gate, replacement in reversed(combat):
            inverse_combat = inverse_combat.replace(replacement, gate)
        if inverse_combat != before_combat:
            raise ValueError("Combat target inverse drift: " + name)
        adapted = new
        new, policy = player_test_policy(name, adapted)
        parts.append(new)
        row = {"function": name, "original_sha256": hashlib.sha256(old.encode()).hexdigest(),
               "generated_sha256": hashlib.sha256(new.encode()).hexdigest(), "adapted": old != new}
        if shoulder:
            row["optional_shoulder_calls"] = shoulder
            row["shoulder_inverse_matches_adapted"] = True
        if combat:
            row.update(combat_targets=combat, combat_inverse_matches_adapted=True)
        if policy:
            row["player_test_policy"] = policy
        if replacements:
            inverse = inverse_combat
            for before, after in reversed(replacements):
                if inverse.count(after) != 1:
                    raise ValueError("Ambiguous body inverse: " + name + ": " + after)
                inverse = inverse.replace(after, before, 1)
            if inverse != old:
                raise ValueError("Body inverse differs from source: " + name)
            row.update(replacements=replacements, inverse_matches_source=True)
        if parent_status_replacements:
            row.update({"parent_status_replacements": parent_status_replacements,
                "parent_status_operand_inverse": True,
                "source_file": "src/ps2/veronica/prog/" + parent_status_operands[name][2],
                "parent_status_owner": "same live actor table, linked_parent room/slot credentials and actual parent status",
                "parent_status_failure": "required at actual source read; preceding short-circuit filters and writes retained"})
        if event_flag_replacements:
            row.update({"event_flag_replacements": event_flag_replacements,
                "event_flag_owner": "live Monitor SYS event_flags call-local span; no shadow array",
                "event_flag_failure": "required at original source flag read/write; preceding writes retained"})
        if scope_entry_replacements:
            row.update({"scope_entry_replacements": scope_entry_replacements,
                "scope_entry_inverse": True, "scope_entry_owner": "live CAM_WORK"})
        if cursor_replacements:
            row["shared_casing_cursor_replacements"] = cursor_replacements
            row["shared_casing_cursor_owner"] = "bound shared effect pool; source-only fixture keeps explicit local SYS"
        if water_replacements:
            row["water_position_replacements"] = water_replacements
            row["water_position_boundary"] = "source miss leaves output unchanged; discarded-result callers require a hit before consuming it"
        if cpcl_row_replacements:
            row.update({"cpcl_row_replacements": cpcl_row_replacements,
                "cpcl_row_operand_inverse": True,
                "cpcl_row_owner": "same original CPCL static array containing actor initial cpcl and current consumed row; internal starts allowed",
                "cpcl_row_failure": "required only at actual capsule/offset row read; NULL, sentinel, earlier hps and tail cpcl_no source order retained"})
        if firearm_joint_replacements:
            row.update({"firearm_joint_replacements": firearm_joint_replacements,
                "firearm_joint_operand_inverse": True,
                "firearm_joint_owner": "actual room/player ML_WORK descriptor and O_WORK node at source consumption",
                "firearm_joint_remaining": "CPCL storage, donor independent generations and natural behavior",
                "firearm_damage_table_owner": "actual enemy slot id0..30 at original table row operand; weapon0..21 checked separately; prior hit/damage prefixes retained"})
        if part_tree_local_replacements:
            row.update({"part_tree_local_replacements": part_tree_local_replacements,
                "part_tree_local_inverse": True,
                "part_tree_local_owner": "same call-scoped source ply_tree[7], sizeof forwarded synchronously; no persistent registration"})
        if appearance_joint_replacements:
            row.update({"appearance_joint_replacements": appearance_joint_replacements,
                "appearance_joint_inverse": True,
                "appearance_joint_owner": "call-local matrix projected from the original player model at the sampled operand"})
        if hand_action_replacements:
            row.update({"hand_action_replacements": hand_action_replacements,
                "hand_action_inverse": True,
                "hand_action_owner": "actual installed session hand0 flags/mode0/node evalflags; call-local field callbacks",
                "hand_action_failure": "required only at original consumed operand; prior writes retained; callbacks cleared on exit"})
        receipts.append(row)
        diffs.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                                        name + ".original", name + ".host"))
        return new

    # Keep the complete PS2 word writer at the four live effect call sites.
    # Only the link symbol changes; size/alignment admission stays in the facade.
    old = function(source("src/ps2/veronica/prog/njplus.c"), "npSetMemoryL")
    before, after = "void npSetMemoryL(", "void recvx_raw_npSetMemoryL("
    if old.count(before) != 1:
        raise ValueError("Word writer signature drift")
    new = old.replace(before, after, 1)
    if new.replace(after, before, 1) != old:
        raise ValueError("Word writer complete-body inverse drift")
    record("npSetMemoryL", old, new)
    receipts[-1].update({"generated_symbol":"recvx_raw_npSetMemoryL", "complete":True,
        "source_file":"src/ps2/veronica/prog/njplus.c",
        "replacements":[[before, after]], "classification":"complete-source-production-wired",
        "caller":"bhClearEffect, bhSetEffectTb, bhSetEffect, bhSetShadow -> npSetMemoryL facade",
        "owner":"actual actor source effect array / claimed O_WRK; no second buffer",
        "failure":"facade rejects invalid host size/alignment before entry; caller prefixes survive",
        "remaining":"standalone SP_EVT/weather clears keep their existing independent owners"})

    # The live native room view is an explicit subset, never a PS2 ROM_WORK
    # overlay. Keep the complete original clear and adapt only its byte extent.
    old = extract(source("src/ps2/veronica/prog/room.c"), "bhInitRoom")
    if old.count("sizeof(ROM_WORK)") != 1:
        raise ValueError("Room work clear extent drift")
    new = old.replace("sizeof(ROM_WORK)", "sizeof(recvx_actor_source_active->room)")
    record("bhInitRoom", old, new)
    old = extract(source("src/ps2/veronica/prog/room.c"), "bhInitReadRDT")
    replacements = [
        ("void bhInitReadRDT()", "int recvx_raw_bhInitReadRDT(RecvxActorSourceState *s, int preserve_player,\n    const RecvxActorRoomInitialization *initialization)"),
        ("sys->gm_flg", "(*initialization->game_flags)"),
        ("bhInitRoomChangeSystem();", "if (!initialization->system(initialization->context)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("bhInitCamera();", "if (!initialization->camera(initialization->context)) return RECVX_ACTOR_SOURCE_REQUIRED;\n    const int begun = recvx_actor_room_begin(s);\n    if (begun) return begun;"),
        ("bhInitEnemy();", "bhInitEnemy();\n    recvx_actor_room_enemy_project(s);"),
        ("bhInitRoom();", "bhInitRoom();\n    if (!recvx_actor_room_project(s, initialization->project_room, initialization->context)) return recvx_actor_room_end(s);"),
        ("bhClearEffect();", "bhClearEffect();\n    recvx_actor_room_effect_project(s, preserve_player);\n    return recvx_actor_room_end(s);"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("Request initializer drift: " + before)
        new = new.replace(before, after, 1)
    record("bhInitReadRDT", old, new)
    receipts[-1].update({"generated_symbol":"recvx_raw_bhInitReadRDT", "complete":True,
        "replacements":replacements, "classification":"complete-source-production-wired",
        "caller":"Monitor accepted initial/native-save/door/return -> same graph request initialization",
        "owner":"live TitleSYS gm_flg pointer, checked system/camera owners and the actual actor enemy/room/effect arrays",
        "failure":"checked callback rejection retains all accepted writes, does not enter later source phases; graph/Monitor receipts forbid replay",
        "remaining":"RoomChangeSystem internals and request-time admission policy are separate partial dependencies"})
    enemy = source("src/ps2/veronica/prog/eneset.c")
    capcol = re.search(r"^CPCL En00CapColTab\[5\]\s*=\s*\{.*?^\};", enemy, re.M | re.S)
    if not capcol:
        raise ValueError("ID0 collision table drift")
    parts.append(capcol[0])
    for name in ("bhInitEnemy", "bhSetEnemy", "bhCheckEneWorkNum", "bhControlEnemy"):
        old = extract(enemy, name)
        new = old
        if name == "bhInitEnemy":
            if "180224" not in new:
                raise ValueError("PS2 pool size drift")
            new = new.replace("180224", "sizeof(recvx_actor_source_active->actors)")
        if name == "bhSetEnemy":
            new = new.replace("bhSetEnemy(", "recvx_raw_bhSetEnemy(", 1)
            new = new.replace("*(int*)&epp->mode0 = 0;", "epp->mode0 = epp->mode1 = epp->mode2 = epp->mode3 = 0;")
        if name == "bhControlEnemy":
            new = new.replace("bhJumpEnemy[ep->id](ep);", "recvx_actor_source_dispatch(ep);")
        record(name, old, new)
    old = function(enemy, "bhEne00")
    new = old.replace("            ep->ct0 = sys->mwal_n++;",
                      "            if (sys->mwal_n < 0 || sys->mwal_n >= 64 || !sys->mwalp)\n"
                      "                recvx_actor_source_require(\"enemy.dynamic-wall-owner\");\n"
                      "            ep->ct0 = sys->mwal_n++;", 1)
    new = new.replace("bhSetExplosion(&pos);",
                      "recvx_actor_source_explosion(&pos);")
    parts.append("#pragma warning(push)\n#pragma warning(disable:4702)")
    record("bhEne00", old, new)
    parts.append("#pragma warning(pop)")
    en01 = source("src/ps2/veronica/prog/en01.c")
    old = extract(en01, "bhEne01_SetLinkEnemy")
    new = old.replace("bhEne01_SetLinkEnemy(", "recvx_raw_bhEne01_SetLinkEnemy(", 1)
    new = new.replace("epp = bhSetEnemy(&zob_lkmtab, rom->ene_n);",
                      "epp = bhSetEnemy(&zob_lkmtab, rom->ene_n);\n\tif (!epp) return NULL;")
    if new == old:
        raise ValueError("Linked allocation drift")
    if new.count("return epp;") != 1:
        raise ValueError("Reviewed upstream linked allocation return drift")
    record("bhEne01_SetLinkEnemy", old, new)
    # Use the original template, not a made-up allocation record.
    template = re.search(r"ETTY_WORK zob_lkmtab\s*=\s*\{.*?\};", en01, re.S)
    if not template:
        raise ValueError("Missing zombie link template")
    parts.insert(1, template[0])
    # Execute the actual allocation/reinitialization prefix, ending before
    # personal HP/type/shadow/motion initialization. This is not bhEne01_Init.
    init = function(en01, "bhEne01_Init")
    boundary = "    EXP0_I(0x4C) = 0;"
    if init.count(boundary) != 1:
        raise ValueError("Zombie expansion prefix boundary drift")
    old = init[:init.index(boundary)] + "}\n"
    new = old.replace("bhEne01_Init(", "recvx_raw_zombie_expansion_init(", 1)
    new = new.replace("bhEne_CallocWork(0xb0, 0x8)", "recvx_actor_zombie_allocate(epw)")
    new, count = re.subn(r"\*\(void\*\*\)\(epw->exp0 \+ (0x[0-9a-f]+)\)",
                        lambda m: f"(*recvx_actor_zombie_child_slot(epw, {m[1]} / 4))", new)
    if count != 9:
        raise ValueError("Zombie child pointer write drift")
    new = new.replace("((BH_PWORK**)epw->exp0)[i]", "(*recvx_actor_zombie_child_slot(epw, i))")
    # The original clears the entire disk-layout work after preserving seven
    # children. Its native pointer sidecar needs the same retirement here.
    anchor = "        size = 0xB0;"
    if new.count(anchor) != 1:
        raise ValueError("Zombie reinitialization clear drift")
    new = new.replace(anchor, anchor + "\n        recvx_actor_zombie_clear_children(epw);")
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EPP_EXP0_I(o) (*(int*)(epp->exp0+(o)))")
    for name in ("en01_flipTree", "en01_flipTree2"):
        table = re.search(r"const char " + name + r"\[\d+\]\s*=\s*\{.*?\};", en01, re.S)
        if not table:
            raise ValueError(name)
        parts.append(table[0])
    record("bhEne01_Init/expansion-prefix", old, new)
    # The full body shares the exact prefix adaptations. Remaining native
    # repairs are field/pointer identity and checked service entry points.
    full = new[:new.rfind("}")] + init[init.index(boundary):]
    full = full.replace("recvx_raw_zombie_expansion_init(", "recvx_raw_zombie_init(", 1)
    replacements = {
        "(BH_PWORK*)*(int*)((char*)epw + 0x2EC)": "(BH_PWORK*)epw->lkwkp",
        "(BH_PWORK*)*(int*)((char*)epw->exp0 + 0x14)": "(*recvx_actor_zombie_child_slot(epw, 5))",
        "*(unsigned int*)&epp->mode0 = *(unsigned int*)&epw->mode0;": "memcpy(&epp->mode0, &epw->mode0, 4);",
        "rand()": "recvx_actor_source_rand()",
        "bhSetMotion(epw,": "recvx_actor_source_set_motion(epw,",
    }
    for old_text, new_text in replacements.items():
        if old_text not in full:
            raise ValueError("Full zombie initializer drift: " + old_text)
        full = full.replace(old_text, new_text)
    en01_types = source("include/ps2/veronica/prog/en01.h")
    personal = re.search(r"typedef struct EN01_PERSONAL_TYPE\s*\{.*?\}\s*EN01_PERSONAL_TYPE;", en01_types, re.S)
    if not personal:
        raise ValueError("Missing zombie personal type")
    parts.append(personal[0])
    for table_name in ("Ene01CapColTabA", "Ene01CapColTabB", "en01_PersonalType", "en01_hp_tbl", "En01SdwTabW", "En01SdwTabB"):
        table = re.search(r"^(?:const )?\w+ " + table_name + r"\[[^;=]+\s*=\s*\{.*?\};", en01, re.M | re.S)
        if not table:
            raise ValueError(table_name)
        parts.append(table[0])
    init_types = ("00", "02", "06", "10", "11", "15")
    for suffix in init_types:
        parts.append(f"void bhEne01_InitType{suffix}(BH_PWORK*);")
    table = re.search(r"^void \(\*bhEne01_InitType\[16\]\)\(BH_PWORK\*\)\s*=\s*\{.*?\};", en01, re.M | re.S)
    if not table:
        raise ValueError("Zombie init type table")
    parts.append(table[0])
    weapon = source("src/ps2/veronica/prog/weapon.c")
    near = re.search(r"^const short EneDamNear\[31\]\[22\]\s*=\s*\{.*?\};", weapon, re.M | re.S)
    if not near:
        raise ValueError("knife near damage table drift")
    parts.append(near[0])
    record("bhEne01_Init", init, full)
    for suffix in init_types:
        old = function(en01, "bhEne01_InitType" + suffix)
        record("bhEne01_InitType" + suffix, old, old)
    # One original sound controller for existing main and linked-parent callers.
    # Services validate the current source enow at the original call sites;
    # the supplied actor may be a parent while a child owns the scan slot.
    old = extract(en01, "bhEne01_SePlay")
    replacements = [
        ("    int se_no;", "    int se_no;\n    (void)pos; /* Original body uses epw position, not this operand. */\n    recvx_actor_enemy_sound_actor(epw);"),
        ("se_no += add_seno[EXP0_I(0x4C)];", "se_no = recvx_actor_enemy_sound_add(se_no, add_seno[recvx_actor_zombie_sound_variant(epw)]);"),
        ("ChechPlayEnemySe(", "recvx_actor_enemy_sound_check("),
        ("rand()", "recvx_actor_source_rand()"),
        ("RequestEnemySe(", "recvx_actor_enemy_sound_request(")]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Zombie sound source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Zombie sound complete-body inverse differs")
    record("bhEne01_SePlay", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01.c",
        "replacements": replacements, "inverse_matches_source": True,
        "owner": "current source SYS enow and existing sound callbacks; live parent actor position/variant"})
    old = function(en01, "bhEne01_GetWalkMotion")
    record("bhEne01_GetWalkMotion", old, old.replace("rand()", "recvx_actor_source_rand()"))
    old = function(en01, "bhEne01_CalcEnemy")
    record("bhEne01_CalcEnemy", old, old)
    # Compile the coherent main-loop family, retaining explicit REQUIRED
    # leaf services until their native dependencies are bound. Never replace
    # mode5 with a fixture controller that merely samples a motion twice.
    for filename, names in (
        ("include/ps2/veronica/prog/en01.h", ("EN01_CHG_WORK", "EN01_CHK_WORK", "EN01_FMTN_WORK", "EN01_ATB_WORK", "EN01_MTN_WORK", "EN01_MTN2_WORK", "EN01_FLYINGCAP_WORK", "EN01_KAMI_WORK", "EN01_EFF_WORK", "EN01_WATER_WORK")),
        ("include/ps2/veronica/prog/zonzon1.h", ("COMBWEP_WORK", "COMBJOINT_WORK")),
        ("include/ps2/veronica/prog/zonzon.h", ("BT_WRK", "BT_WORK", "WORK")),
        ("include/ps2/veronica/prog/player.h", ("WPN_TAB", "EXP_WORK"))):
        definitions = source(filename)
        for name in names:
            declaration = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", definitions, re.S)
            if not declaration:
                raise ValueError(name + " type drift")
            layouts.append(declaration[0])
    for name in ("en01_tree", "en01_kamikami", "en01_kamikami2", "en01_mogmog",
                 "en01_mtn_tbl", "en01_mtn_tbl2", "en01_mtn_tbl3", "CombWepTbl", "CombJointTbl",
                 "En01_WpnDamageTbl", "en01prt_blood_tbl", "chg_mtn_tbl"):
        table = re.search(r"^(?:static )?(?:const )?\w+ " + name + r"\[[^;=]+\s*=\s*\{.*?\};", en01, re.M | re.S)
        if not table:
            raise ValueError(name + " source table drift")
        table_text = table[0]
        if name == "chg_mtn_tbl":
            # EN01_CHG_WORK.mode is unsigned32; retain the source -1 sentinel bits.
            table_text = re.sub(r"(\{\s*)-1(?=\s*,\s*0x)", r"\g<1>0xffffffffu", table_text)
        parts.append(table_text)
    player = source("src/ps2/veronica/prog/player.c")
    parts.append("#ifndef ABS\n#define ABS(v) ((v)<0?-(v):(v))\n#endif")
    table = re.search(r"^const WPN_TAB WpnTab\[23\]\s*=\s*\{.*?\};", player, re.M | re.S)
    if not table:
        raise ValueError("weapon table drift")
    parts.append(table[0])
    parts.append("float recvx_actor_knife_radius(void) { return WpnTab[2].r; }")
    parts.append("NJS_POINT3 recvx_actor_muzzle_offset(unsigned weapon) { "
                 "if (weapon >= 23u) recvx_actor_source_invalid(\"player.shoulder.weapon\"); "
                 "return WpnTab[weapon].wp_fps1; }")
    parts.append("int recvx_actor_weapon_hit_effect(unsigned weapon) { return weapon < 23 ? WpnTab[weapon].hiteff : -1; }")
    for table_name, count, args in (("bhEne01_Mode0", 6, "BH_PWORK*"),
                                    ("bhEne01_PlyDmgMode", 2, "BH_PWORK*, BH_PWORK*"),
                                    ("bhEne01_DmgCheckType", 16, "BH_PWORK*")):
        table = re.search(r"^void \(\*" + table_name + r"\[" + str(count) + r"\]\)\([^)]*\)\s*=\s*\{.*?\};", en01, re.M | re.S)
        if not table:
            raise ValueError(table_name + " drift")
        for name in sorted(set(re.findall(r"\b(bh\w+)\b", table[0])) - {table_name}):
            parts.append(f"void {name}({args});")
        parts.append(table[0])
    parts.append("#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n"
                 "#define EPP_EXP0_UC(o) (*(unsigned char*)(epp->exp0+(o)))\n"
                 "#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n"
                 "#define EXP1_I(o) (*(int*)((char*)pl->exp1+(o)))\n"
                 "#define PEXP0_F(o) (*(float*)((char*)pl->exp0+(o)))\n"
                 "#define EPW_EXP1_UC(o) (*(unsigned char*)((char*)epw->exp1+(o)))\n"
                 "#define EP_EXP0_I(o) (*(int*)(ep->exp0+(o)))\n"
                 "#define NJM_DEG_ANG(v) ((int)((v)*(65536.0f/360.0f)))\n"
                 "#include <math.h>\n#include <stdlib.h>")
    # Player damage dispatch is called from the original zombie controller
    # before the normal player frame can publish. Keep the source state
    # machine intact and admit its direct helper in the same generated family.
    ply_mtn = re.search(r"^int En01_PlyMtn_OffsetTbl\[4\]\s*=\s*\{.*?\};", en01, re.M | re.S)
    if not ply_mtn:
        raise ValueError("player damage motion offset table drift")
    parts.append(ply_mtn[0])
    parts.append("void bhEne_PlayerSePlay(BH_PWORK*, int);\n")
    for name in ("bhEne01_EnemyPushChk", "bhEne01_PlyDG00", "bhEne01_PlyDG01"):
        old = function(en01, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        if name == "bhEne01_PlyDG01":
            new = new.replace("bhSetMotion(pl,", "recvx_actor_source_set_motion(pl,")
        record(name, old, new)
    core = ("bhEne01", "bhEne01_MainLoop", "bhEne01_DmgCheck", "bhEne01_CollCheck",
            "bhEne01_PlayerControl", "bhEne01_SearchNeck", "bhEne01_SetMtn", "bhEne01_CheckMtnTbl")
    for name in core:
        old = function(en01, name)
        parts.append(old[:old.index("{")].strip() + ";")
    for name in core:
        old = function(en01, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        if name in ("bhEne01", "bhEne01_SetMtn"):
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("*(int*)&cepw->mode0 = *(int*)&epw->mode0;", "memcpy(&cepw->mode0, &epw->mode0, 4);")
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        neck_object_replacements = []
        if name == "bhEne01_SearchNeck":
            neck_object_replacements = [
                ("&epw->mlwP->objP[8]", "recvx_actor_model_object(epw->mlwP, 8)"),
                ("&epw->mlwP->objP[11]", "recvx_actor_model_object(epw->mlwP, 11)")]
            for (before, after), count in zip(neck_object_replacements, (1, 3)):
                if new.count(before) != count: raise ValueError("SearchNeck object operand drift")
                new = new.replace(before, after)
            inverse = new
            for before, after in reversed(neck_object_replacements): inverse = inverse.replace(after, before)
            if inverse != old: raise ValueError("SearchNeck complete-body inverse drift")
        record(name, old, new)
        if neck_object_replacements:
            receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01.c",
                "generated_symbol": name, "classification": "complete-source-production-wired",
                "neck_object_replacements": neck_object_replacements, "inverse_matches_source": True,
                "caller": "complete bhEne01 ID1/91 -> SearchNeck before RotNeck facade",
                "owner": "live actor ML_WORK geometry angles; actual room/player allocation via model_object",
                "remaining": "expansion parent credentials, whole-frame preflight timing, donor generation and natural-route behavior"})
    # Keep the original Move entry point intact while the deeper MoveType,
    # route and brain services are admitted one source family at a time.
    parts.append("extern void (*bhEne01_MoveTypeW[16])(BH_PWORK*);\n"
                 "extern void (*bhEne01_MoveTypeB[16])(BH_PWORK*);")
    old = function(en01, "bhEne01_Move")
    record("bhEne01_Move", old, old.replace("bhEne01_Move(", "recvx_raw_bhEne01_Move(", 1))
    # Original Move/Nage/Damage/Die dispatch spine: real dispatch tables and
    # brain/action bodies. Route/sound/effect/damage leaf services remain
    # explicit REQUIRED host boundaries; this admits control flow and state
    # transitions, not full zombie AI or its audiovisual output.
    parts.append("#define EXP0_C(o) (*(char*)(epw->exp0+(o)))\n"
                 "#define CEPW_EXP0_I(o) (*(int*)(cepw->exp0+(o)))")
    move_sources = (en01, source("src/ps2/veronica/prog/en01b.c"))
    for table_name in ("en01_walk_mtn", "kaidan_ang"):
        table = re.search(r"^(?:static )?(?:const )?\w+ " + table_name + r"\[[^;=]+\s*=\s*\{.*?\};", en01, re.M | re.S)
        if not table:
            raise ValueError(table_name + " source table drift")
        parts.append(table[0])
    for table_name in ("en01_BldTbl", "en01_BldTbl2"):
        table = re.search(r"^BP_WORK " + table_name + r"\s*=\s*\{.*?\};", en01, re.M | re.S)
        if not table:
            raise ValueError(table_name + " source table drift")
        parts.append(table[0])

    def move_function(name):
        for text in move_sources:
            sig = re.search(r"^(?:static\s+)?\w[\w\s\*]*\b" + name + r"\s*\(", text, re.M)
            if not sig:
                continue
            # Tolerant of trailing comments after the parameter list; walk the
            # parameter parens, then the body braces, skipping comments/strings.
            k = text.index("(", sig.start())
            depth = 0
            while True:
                depth += (text[k] == "(") - (text[k] == ")")
                k += 1
                if depth == 0:
                    break
            brace = text.index("{", k)
            body_depth = 0
            for tok in re.finditer(
                r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]', text[brace:], re.S
            ):
                if tok[0] == "{":
                    body_depth += 1
                elif tok[0] == "}":
                    body_depth -= 1
                    if body_depth == 0:
                        return text[sig.start():brace + tok.end()]
            raise ValueError(name + " unterminated")
        raise ValueError(name + " moved")

    move_tables = ("bhEne01_MoveTypeW", "bhEne01_MoveTypeB", "bhEne01_MoveMode2W", "bhEne01_MoveMode2B",
                   "bhEne01_NageTypeW", "bhEne01_NageTypeB", "bhEne01_NageMode2W", "bhEne01_NageMode2B",
                   "bhEne01_DamageTypeW", "bhEne01_DamageTypeB", "bhEne01_DamageMode2W", "bhEne01_DamageMode2B",
                   "bhEne01_DieTypeW", "bhEne01_DieTypeB", "bhEne01_DieMode2W", "bhEne01_DieMode2B")
    move_functions = (
        "bhEne01_Nage", "bhEne01_Damage", "bhEne01_Die",
        "bhEne01_MVType00", "bhEne01_MVType00B", "bhEne01_MVType02", "bhEne01_MVType02B",
        "bhEne01_MV00", "bhEne01_MV01", "bhEne01_MV02", "bhEne01_MV03", "bhEne01_MV04", "bhEne01_MV05",
        "bhEne01_MV06", "bhEne01_MV07", "bhEne01_MV08", "bhEne01_MV09", "bhEne01_MV10", "bhEne01_MV11",
        "bhEne01_MV12", "bhEne01_MV13B", "bhEne01_MV14", "bhEne01_MV15", "bhEne01_MV16",
        "bhEne01_NG00", "bhEne01_NG01", "bhEne01_NG02", "bhEne01_NG03B", "bhEne01_NGType00", "bhEne01_NGType00B",
        "bhEne01_DG00", "bhEne01_DG01", "bhEne01_DG02", "bhEne01_DG03", "bhEne01_DG04", "bhEne01_DG05",
        "bhEne01_DG05B", "bhEne01_DG06", "bhEne01_DG07", "bhEne01_DG08", "bhEne01_DG09", "bhEne01_DG09B",
        "bhEne01_DG10", "bhEne01_DG11", "bhEne01_DG12B", "bhEne01_DG13B", "bhEne01_DG14", "bhEne01_DG15",
        "bhEne01_DG16", "bhEne01_DGType00", "bhEne01_DGType00B", "bhEne01_DGType02", "bhEne01_DGType02B",
        "bhEne01_DD00", "bhEne01_DD01", "bhEne01_DD02", "bhEne01_DD02B", "bhEne01_DD03",
        "bhEne01_DDType00", "bhEne01_DDType00B", "bhEne01_DDType02", "bhEne01_DDType02B",
        "bhEne01_Brain00", "bhEne01_Brain02", "bhEne01_Brain02B", "bhEne01_ActionModeCheck",
        "bhEne01_EatCheck", "bhEne01_CmnFlgCheck", "bhEne01_EneSearch", "bhEne01_ChgWalkMtn",
        "bhEne01_ChgTextID", "bhEne01_FastWalkCheck", "bhEne01_GakeotiCheck", "bhEne01_KaidanCheck",
        "bhEne01_WormCheck", "bhEne01_ZulzulCheck", "bhEne01_PoisonCheck", "bhEne01_PoisonEffect",
        "bhEne01_NeckBloodEffect", "bhEne01_NeckBloodEffect2", "bhEne01_NikuhenEffect",
        "bhEne01_FlyingCap", "bhEne01_CutHead", "bhEne01_ExpHeadEffect", "bhEne01_ExpHeadEffect2",
        "bhEne01_CutLeg", "bhEne01_ExpLegEffect",
        "bhEne01_Dummy", "bhSearchPlayer2", "bhEne01_SetBlood", "bhEne01_DamageAdd",
        "bhEne01_PartsDamageCheck", "bhEne01_DmgCheckType00", "bhEne01_DmgCheckType02",
        "bhEne01_DmgCheckTypeDmmy", "bhEne01_CheckExpHead", "bhEne01_DmgModeJumpCheck",
        "bhEne01_DansaCheck")
    for name in move_functions:
        old = move_function(name)
        prototype = re.sub(r"//[^\n]*", "", old[:old.index("{")]).strip()
        if name in ("bhEne01_Dummy", "bhEne01_DmgCheckTypeDmmy"):
            # Old-style no-parameter definition stored in one-argument tables.
            prototype = prototype.replace(name + "()", name + "(BH_PWORK *unused)")
        parts.append(prototype + ";")
    for name in move_tables:
        table = None
        for text in move_sources:
            table = re.search(r"void \(\*" + name + r"\[\d+\]\)\([^)]*\)\s*=\s*\{.*?\};", text, re.S)
            if table:
                break
        if not table:
            raise ValueError(name + " dispatch table drift")
        parts.append(table[0])
    for name in move_functions:
        old = move_function(name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        if name in ("bhEne01_Dummy", "bhEne01_DmgCheckTypeDmmy"):
            new = new.replace(name + "()", name + "(BH_PWORK *unused)")
        if name in ("bhEne01_DamageAdd", "bhEne01_SetBlood", "bhEne01_DmgCheckType00", "bhEne01_DmgCheckType02",
                    "bhEne01_CutHead", "bhEne01_ExpHeadEffect2", "bhEne01_CutLeg"):
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
        if name == "bhEne01_CutLeg":
            # Original threshold, side, locked legs and -1 sentinel take priority.
            for field, joint in (("88", 6), ("8C", 3)):
                needle = f"if (EXP0_I(0x{field}) >= 50)"
                if new.count(needle) != 1:
                    raise ValueError("Leg threshold drift")
                leg_prefix = "const int bonus_leg = recvx_actor_grenade_leg(epw);\n    " if joint == 6 else ""
                threshold = f"((En01_WpnDamageTbl[epw->wpnr_no].flg & 8) && EXP0_I(0x{field}) >= 50)"
                new = new.replace(needle, leg_prefix + f"if ({threshold} || bonus_leg == {joint})")
        if name == "bhEne01_DmgCheckType00":
            leg = "(wp_tbl->flg & 8) && (bhEne01_CutLeg(epw) != 0)) "
            if new.count(leg) != 1:
                raise ValueError("Leg reaction gate drift")
            new = new.replace(leg, "((wp_tbl->flg & 8) || epw->wpnr_no == 15 || epw->wpnr_no == 17 || epw->wpnr_no == 6 || epw->wpnr_no == 11) &&\n"
                              "            ((EXP0_I(0x40) & 0x440000) || !recvx_actor_headshot_test(epw)) &&\n"
                              "            (bhEne01_CutLeg(epw) != 0))")
            needle = "(wp_tbl->flg & 0x10)"
            if new.count(needle) != 1:
                raise ValueError("Headshot weapon eligibility drift")
            new = new.replace(needle, "((wp_tbl->flg & 0x10) || (epw->wpnr_no != 15 && recvx_actor_headshot_test(epw)))")
        if name == "bhEne01_CheckExpHead":
            new = new.replace("{", "{\n    if (recvx_actor_headshot_test(epw)) return 1;", 1)
        if name == "bhEne01_ExpHeadEffect2":
            needle = "eff[eno].lkwkp = (unsigned char*)epw;"
            if new.count(needle) != 1:
                raise ValueError("Headshot effect parent drift")
            new = new.replace(needle, needle + "\n        recvx_actor_effect_link_actor(eno, epw);")
        if name == "bhEne01_DG14":
            # Initial slope searches have no source bound or termination proof.
            # Retain their former REQUIRED at the exact query, after the same
            # prefix writes/matrix evaluation; the mode1 query is independent.
            query = "y_len = bhGetGroundPosition(&pd);"
            if new.count(query) != 2:
                raise ValueError("DG14 initial ground-search call drift")
            new = new.replace(query, "y_len = recvx_actor_source_ground_search_required(&pd);")
        if name == "bhEne01_NikuhenEffect":
            # Original assigns a float expression to the angle integer.
            new = new.replace("ang1 = (NJM_DEG_ANG(45.0f) + epw->py);",
                              "ang1 = (int)(NJM_DEG_ANG(45.0f) + epw->py);")
        if name == "bhEne01_PoisonEffect":
            joint = "&epw->mlwP->owP[11]"
            link = "eff[eno].lkwkp = (unsigned char*)epw;"
            if new.count(joint) != 1 or new.count(link) != 1:
                raise ValueError("Zombie acid producer drift")
            new = new.replace(joint, "recvx_actor_model_joint_work(epw->mlwP,11)")
            new = new.replace(link, link + "\n            recvx_actor_zombie_acid_record(eno,epw);")
        if name == "bhEne01_ExpLegEffect":
            new = new.replace("njRandom()", "((float)recvx_actor_source_rand() / 2147483648.0f)")
            new = new.replace("ang1 = (NJM_DEG_ANG(45.0f) + epw->py + (i * NJM_DEG_ANG(90.0f)));",
                              "ang1 = (int)(NJM_DEG_ANG(45.0f) + epw->py + (i * NJM_DEG_ANG(90.0f)));")
            needle = "eff[eno].tex_id = bhEne01_ChgTextID(epw, 7);"
            if new.count(needle) != 1:
                raise ValueError("Leg fragment texture owner drift")
            new = new.replace(needle, needle + "\n                recvx_actor_effect_texture_actor(eno, epw);")
        new = new.replace("(BH_PWORK*)*(int*)((char*)epw->exp0 + 0x14)", "(*recvx_actor_zombie_child_slot(epw, 5))")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        # Original packed mode0..mode3 writes stay four-byte transactions.
        new = new.replace("*(int*)&cepw->mode0 = *(int*)&epw->mode0;", "memcpy(&cepw->mode0, &epw->mode0, 4);")
        new = new.replace("*(int*)&epw->mode0 = chg_tbl->mode;", "memcpy(&epw->mode0, &chg_tbl->mode, 4);")
        new = new.replace("*(int*)&pl->mode0 = 1;", "pl->mode0=1; pl->mode1=pl->mode2=pl->mode3=0;")
        new = new.replace("*(int*)&pl->mode0 = 4;", "pl->mode0=4; pl->mode1=pl->mode2=pl->mode3=0;")
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        # exp0 child pointer slots read through the native sidecar, never a
        # four-byte source slot.
        new = new.replace("*(BH_PWORK**)(epw->exp0 + 0x14)", "(*recvx_actor_zombie_child_slot(epw, 5))")
        new = new.replace("*(BH_PWORK**)(epw->exp0 + 0x18)", "(*recvx_actor_zombie_child_slot(epw, 6))")
        new = new.replace("(BH_PWORK*)(*(int*)&epw->exp0[0x18])", "(*recvx_actor_zombie_child_slot(epw, 6))")
        # Pointer slots read through EXP0_I casts in the same family.
        new = re.sub(r"\(BH_PWORK\s*\*\)\s*EXP0_I\(0x14\)", "(*recvx_actor_zombie_child_slot(epw, 5))", new)
        new = re.sub(r"\(BH_PWORK\s*\*\)\s*EXP0_I\(0x18\)", "(*recvx_actor_zombie_child_slot(epw, 6))", new)
        # Float-slot assignments: keep the source constant as a float literal.
        new = re.sub(r"(EXP0_F\(0x[0-9A-Fa-f]+\)\s*=\s*-?\d+\.\d+);", r"\1f;", new)
        if name == "bhEne01_ActionModeCheck":
            # The reviewed upstream now marks the missing int return instead
            # of returning without a value. Callers ignore it; retain the same
            # explicit native zero-return portability repair.
            tail = "    // no return \n}"
            if new.count(tail) != 1:
                raise ValueError("ActionModeCheck missing-return marker drift")
            new = new.replace(tail, "    return 0;\n}")
        # The original reads mtn_no1/mtn_no2 uninitialized when no motion
        # branch matches (stack garbage on PS2). Pin a deterministic zero and
        # keep the diff visible; no gameplay value is invented for matched
        # branches.
        new = re.sub(r"\bint (mtn_no[12]);", r"int \1 = 0;", new)
        # Preserve the original stair producer/consumer order with a native
        # sidecar, rather than writing an eight-byte pointer at PS2 EXP0+0x74.
        if name == "bhEne01_KaidanCheck":
            store = "*(ATR_WORK **)(epw->exp0 + 0x74) = hp;"
            if new.count(store) != 2:
                raise ValueError(name + " stair record producer drift")
            new = new.replace(store, "recvx_actor_zombie_set_stair_record(epw, hp);")
        if "EXP0_I(0x74)" in new:
            new = new.replace("(char*)EXP0_I(0x74)", "(char*)recvx_actor_zombie_stair_record(epw)")
            if "EXP0_I(0x74)" in new.replace("(char*)recvx_actor_zombie_stair_record(epw)", ""):
                raise ValueError(name + " stair record access drift")
        record(name, old, new)
    parts.append("#undef EXP0_C\n#undef CEPW_EXP0_I")
    parts.append("#undef EXP0_I\n#undef EPP_EXP0_I\n#undef EXP0_UC\n#undef EPP_EXP0_UC\n#undef EXP0_F\n#undef EXP1_I\n#undef PEXP0_F\n#undef EPW_EXP1_UC\n#undef EP_EXP0_I")
    subpl = source("src/ps2/veronica/prog/subpl.c")
    parts.append("void init_subpl(BH_PWORK*);\nvoid em60_init(BH_PWORK*);\n"
                 "void move_subpl(BH_PWORK*);\nvoid em_sce(BH_PWORK*);\n"
                 "void bhEne_Event2(BH_PWORK*);\nvoid mv00_subpl0Ex(BH_PWORK*);\n"
                 "void mv00_subpl0_1(BH_PWORK*);")
    sub_names = ("mv00_subpl0", "mv00_subpl0Ex", "mv00_subpl1", "mv00_subpl2", "mv00_subpl2_0",
                 "mv00_subpl3", "mv00_subpl3_0", "mv00_subpl5", "mv00_subpl6", "mv00_subpl10",
                 "bhSub_DirTarget")
    for name in sub_names:
        old = function(subpl, name)
        parts.append(old[:old.index("{")].strip() + ";")
    table = re.search(r"Mv01Subpl_proc subpl_mv01_tbl\[15\]\s*=\s*\{.*?\};", subpl, re.S)
    if not table:
        raise ValueError("source Event enemy dispatch drift")
    parts.append(table[0].replace("Mv01Subpl_proc subpl_mv01_tbl[15]", "void (*subpl_mv01_tbl[15])(BH_PWORK*)"))
    for table_name, table_type in (("Subpl_tbl", "Subpl_proc"),
                                  ("subpl_init_tbl", "InitSubpl_proc"),
                                  ("subpl_mv_tbl", "MvSubpl_proc"),
                                  ("subpl_mv00_tbl", "Mv00Subpl_proc")):
        table = re.search(table_type + r" " + table_name + r"\[\d+\]\s*=\s*\{.*?\};", subpl, re.S)
        if not table:
            raise ValueError(table_name + " source dispatch drift")
        parts.append(re.sub(table_type + r" " + table_name + r"\[(\d+)\]",
                           r"void (*" + table_name + r"[\1])(BH_PWORK*)", table[0]))
    old = function(subpl, "mv00_subpl0_1")
    parts.append(old[:old.index("{")].strip() + ";")
    for name in ("bhSubpl", "init_subpl", "em60_init", "move_subpl", "em_sce", "bhEne_Event2"):
        old = function(subpl, name)
        new = old.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        if name == "bhSubpl":
            new = new.replace("bhSubpl(", "recvx_raw_bhSubpl(", 1)
        record(name, old, new)
    for name in sub_names + ("mv00_subpl0_1", "bhEne_Event",):
        old = function(subpl, name)
        new = old.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        if name == "bhEne_Event":
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
        record(name, old, new)
    old = function(source("src/ps2/veronica/prog/pwksub.c"), "bhAddSpeed")
    # Keep every source caller on the shared bhAddSpeed name, but expose the
    # complete original body through the production actor owner facade.  The
    # facade validates the live BH_PWORK identity before entering this body;
    # its px-then-pz writes and wrapped angle arithmetic remain source-owned.
    new = old.replace("void bhAddSpeed(", "void recvx_raw_bhAddSpeed(", 1)
    if new.replace("void recvx_raw_bhAddSpeed(", "void bhAddSpeed(", 1) != old:
        raise ValueError("bhAddSpeed complete-body inverse drift")
    record("bhAddSpeed", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/pwksub.c",
        "generated_symbol": "recvx_raw_bhAddSpeed",
        "classification": "complete-source-production-wired",
        "caller": "enemy/player/event source callers retain bhAddSpeed",
        "owner": "live BH_PWORK actor graph; host facade admits player or registered actor",
        "failure": "invalid actor/finite position-speed rejected before original body; source partial writes retained",
        "remaining": "collision acceptance and continuous route evidence remain open"})
    collision = source("src/ps2/veronica/prog/hitchk.c")
    for name in ("bhCheckPlayer", "bhCheckEnemies"):
        old = extract(collision, name)
        new = old.replace(name + "(", "recvx_raw_" + name + "(", 1)
        if name == "bhCheckEnemies":
            new = new.replace("(unsigned int)", "(uintptr_t)").replace(" & ~0x80000000", "")
        if name == "bhCheckPlayer":
            record(name, old, new, replacements=(("bhCheckPlayer(", "recvx_raw_bhCheckPlayer("),))
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/hitchk.c",
                                generated_symbol="recvx_raw_bhCheckPlayer",
                                classification="complete-source-production-wired",
                                caller="Enemy movement and hit reactions via bhCheckPlayer",
                                owner="Live enemy and player BH_PWORK, including player expansion at contact")
        else:
            record(name, old, new)
    old = function(source("src/ps2/veronica/prog/MdlPut.c"), "bhCalcModel")
    record("bhCalcModel", old, old.replace("bhCalcModel(", "recvx_raw_bhCalcModel(", 1))
    # The existing SearchNeck production caller keeps its owner facade;
    # source stepping and final object-angle publication live in these bodies.
    neck_source = source("src/ps2/veronica/prog/en01b.c")
    for name in ("bhEne01_SideRotNeck", "bhEne01_RotNeck"):
        old = function(neck_source, name)
        replacements = [(name + "(", "recvx_raw_" + name + "(")]
        if name == "bhEne01_RotNeck":
            replacements += [("bhEne01_SideRotNeck(", "recvx_raw_bhEne01_SideRotNeck("),
                ("*(int *)(epw->lkwkp + 0x20)", "recvx_actor_neck_parent_yaw(epw)"),
                ("trg_owk = &ply->mlwP->owP[ply_neck_no];",
                 "(void)recvx_actor_model_joint_matrix(ply->mlwP, ply_neck_no);\n    trg_owk = &ply->mlwP->owP[ply_neck_no];"),
                ("obj = &epw->mlwP->objP[neck_no];", "obj = recvx_actor_model_object(epw->mlwP, neck_no);")]
        else:
            replacements += [("owk = &epw->mlwP->owP[neck_no];",
                "(void)recvx_actor_model_joint_matrix(epw->mlwP, neck_no);\n    owk = &epw->mlwP->owP[neck_no];")]
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("Neck source seam drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(replacements): inverse = inverse.replace(after, before)
        if inverse != old: raise ValueError("Neck complete-body inverse drift")
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01b.c",
            "generated_symbol": "recvx_raw_" + name, "classification": "complete-source-production-wired",
            "replacements": replacements, "inverse_matches_source": True,
            "caller": "original bhEne01_SearchNeck -> bhEne01_RotNeck facade -> complete original pair",
            "owner": "same actor ML_WORK objP angle and actual O_WORK allocation; source player target read-only; linked yaw generation checked",
            "remaining": "unwired en26 caller, donor generation/full model slices, whole-frame preflight timing and natural-route/visual behavior"})
    for name in ("bhCheckDansa", "bhCheckWallType"):
        old = extract(collision, name)
        record(name, old, old)
    # Complete Ex wall response is used by the current zombie/Cerberus
    # callers. The distinct bhCheckWall entry remains paused with ID0.
    # Preserve every original write and the Dansa tail retirement; helpers
    # check the native owner or the operand at its actual source read point.
    wall_family = (
        ("bhCheckDansaAtari", [
            ("    etc_n = rom->etc_n + sys->metc_n;",
             "    recvx_actor_dansa_query(flr_no, px, pz);\n    etc_n = rom->etc_n + (int)sys->metc_n;"),
            ("(exp->prm0 != 0) && (((exp->px <= px)",
             "(exp->prm0 != 0) && (recvx_actor_dansa_query_record(exp), 1) && (((exp->px <= px)")]),
        ("bhSetDansaLimitAtari", [
            ("    sys->dla_n = 0;", "    sys->dla_n = 0;\n    recvx_actor_dansa_actor(pp);"),
            ("    etc_n = rom->etc_n + sys->metc_n;", "    etc_n = rom->etc_n + (int)sys->metc_n;"),
            ("(exp->flr_no == pp->flr_no) && ((exp->px <= px0)",
             "(exp->flr_no == pp->flr_no) && (recvx_actor_dansa_query_record(exp), 1) && ((exp->px <= px0)"),
            ("pop = pp->dan_ap;", "pop = recvx_actor_dansa_previous(pp);"),
            ("pp->dan_ap = pop;", "pp->dan_ap = recvx_actor_dansa_publish(pp, pop);"),
            ("hp = &sys->mwalp[sys->mwal_n++];", "hp = recvx_actor_dansa_append();"),
            ("hp->py = pop->py;", "hp->py = recvx_actor_dansa_height(pop);"),
            ("pp->stflg &= ~0x20000;", "pp->stflg &= ~0x20000u;")]),
        ("bhCheckWallEx", [
            ("int bhCheckWallEx(", "int recvx_raw_bhCheckWallEx("),
            ("    float* psp;       \n", ""),
            ("    wal_n = rom->wal_n + sys->mwal_n;",
             "    recvx_actor_wall_owner();\n    wal_n = rom->wal_n + sys->mwal_n;"),
            ("            attr = hp->attr;", "            recvx_actor_wall_record(hp);\n            attr = hp->attr;"),
            ("ayp = (pw->ay + 8192) & ~0x3FFF;",
             "ayp = (int)(((unsigned int)pw->ay + 8192u) & ~0x3FFFu);"),
            ("pw->psh_ct++;", "pw->psh_ct = recvx_actor_wall_push_increment(pw->psh_ct);"),
            ("pw->psh_idx = i;", "pw->psh_idx = recvx_actor_wall_push_index(i);"),
            ("njSqrt(", "recvx_actor_wall_sqrt("),
            ("r = 10430.381f * atan2f(px, pz);", "r = recvx_actor_wall_angle(px, pz);"),
            ("                        switch (hp->id) \n                        { ",
             "                        switch (hp->id) \n                        { \n                        default: recvx_actor_source_invalid(\"wall.triangle-id\");"),
            ("njDistanceP2L(npos, &l, &pd);", "recvx_actor_wall_distance(npos, &l, &pd);"),
            ("bhCheckBox(", "recvx_actor_collision_box("),
            ("*(int*)&plp->mode0 = 2;", "plp->mode0=2; plp->mode1=plp->mode2=plp->mode3=0;"),
            ("*(int*)&plp->mode0 = 0x102;", "plp->mode0=2; plp->mode1=1; plp->mode2=plp->mode3=0;"),
            ("eff[j].flg &= ~0x80;", "eff[j].flg &= ~0x80u;"),
            ("hp->attr   &= ~0x40;", "hp->attr   &= ~0x40u;"),
            ("rom->grand[pw->flr_no + 2]", "recvx_actor_wall_floor(pw->flr_no)")]))
    for name, replacements in wall_family:
        old = extract(collision, name)
        new = old
        replacement_counts = []
        for before, after in replacements:
            count = new.count(before)
            if not count:
                raise ValueError("Wall/Dansa source operand drift: " + name + ": " + before)
            new = new.replace(before, after)
            replacement_counts.append(count)
        inverse = new
        for (before, after), count in reversed(list(zip(replacements, replacement_counts))):
            if after:
                if inverse.count(after) != count:
                    raise ValueError("Wall/Dansa inverse operand drift: " + name + ": " + after)
                inverse = inverse.replace(after, before)
            else:
                # The source's unused psp declaration is not an execution
                # operand; restore it at its unchanged adjacent declaration.
                anchor = "    unsigned int attr;\n"
                if name != "bhCheckWallEx" or count != 1 or inverse.count(anchor) != 1:
                    raise ValueError("Wall/Dansa inverse declaration anchor drift")
                inverse = inverse.replace(anchor, anchor + before, 1)
        if inverse != old:
            raise ValueError("Wall/Dansa complete-body inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "hitchk.c",
            "generated_symbol": "recvx_raw_bhCheckWallEx" if name == "bhCheckWallEx" else name,
            "wall_dansa_replacements": replacements,
            "wall_dansa_replacement_counts": replacement_counts,
            "inverse_matches_source": True,
            "owner": "live actor dan_ap and source SYS mwalp/dla_n; native generation receipts only",
            "boundary": "source prefix retained on checked refusal; successful Ex tail retires temporary walls"})
    # Ground-height query has 33 unique static callers in the frozen catalog.
    # Keep the PS2 wall order and `sys->htp`
    # publication intact while exposing a raw symbol for the host owner
    # wrapper.  The triangle predicate is emitted first because the source
    # query calls it for type-4 floors.
    old = function(collision, "bhCheckInnerTriangle3")
    record("bhCheckInnerTriangle3", old,
           old.replace("bhCheckInnerTriangle3(", "recvx_raw_bhCheckInnerTriangle3(", 1))
    old = function(collision, "bhGetGroundPosition")
    # Validate at the source read points, after its scratch reset and after any
    # earlier wall selection. A later malformed record must retain that prefix.
    active = "if ((hp->flg & 0x1)) \n        {"
    slope = "                    switch (hp->id)  \n                    {"
    ground_replacements = (
        ("bhGetGroundPosition(", "recvx_raw_bhGetGroundPosition("),
        ("bhCheckInnerTriangle3(", "recvx_raw_bhCheckInnerTriangle3("),
        ("sys->htp = NULL;", "sys->htp = NULL;\n    recvx_actor_source_ground_owner(pos);"),
        (active, active + "\n            recvx_actor_source_ground_wall(hp);"),
        (slope, slope + "\n                    default: recvx_actor_source_invalid(\"ground slope id invalid\");"),
    )
    new = old
    for before, after in ground_replacements:
        if new.count(before) != 1:
            raise ValueError("Ground query source operand drift: " + before)
        new = new.replace(before, after, 1)
    record("bhGetGroundPosition", old, new, replacements=ground_replacements)
    receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/hitchk.c",
        generated_symbol="recvx_raw_bhGetGroundPosition",
        caller="bhCPM0_die, bhEff000, bhEne03_CheckJumpSpace via bhGetGroundPosition",
        owner="live room/dynamic wall ATR tables and SYS.htp; checked at source read points")
    zonzon = source("src/ps2/veronica/prog/zonzon.c")
    # Pinned PS2 bhLinkBlood is itself an empty function. Keep that evidence
    # distinct from the nonempty blood/particle writers used by SetBlood.
    old = function(source("src/ps2/veronica/prog/effect.c"), "bhLinkBlood")
    new = old.replace("BH_PWORK*, int, NJS_POINT3*, float", "BH_PWORK* actor, int joint, NJS_POINT3* direction, float scale")
    record("bhLinkBlood", old, new)
    # Keep root/earlier-node matrix writes before a rejected later tree read.
    # Source callers keep the authored symbol; only this body uses the raw link.
    old = extract(zonzon, "bhEne_CalcPartsPos")
    replacements = [
        ("void bhEne_CalcPartsPos(", "void recvx_raw_bhEne_CalcPartsPos("),
        ("int clr_flg)", "int clr_flg, const char* tree_base, size_t tree_bytes)"),
        ("        obj = &epw->mlwP->objP[*tree];",
         "        recvx_actor_parts_node(epw, tree, tree_base, tree_bytes);\n        obj = &epw->mlwP->objP[*tree];")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("Part-position source operand drift: " + before)
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("Part-position complete-body inverse drift")
    matrix_replacements = []
    for before, after, count in [
        ("njUnitMatrix(mtx)", "njUnitMatrix(recvx_actor_parts_matrix(mtx))", 1),
        ("njTranslate(mtx,", "njTranslate(recvx_actor_parts_matrix(mtx),", 2),
        ("njRotateXYZ(mtx,", "njRotateXYZ(recvx_actor_parts_matrix(mtx),", 2),
        ("njGetTranslation(mtx,", "njGetTranslation(recvx_actor_parts_matrix(mtx),", 1),
    ]:
        if new.count(before) != count:
            raise ValueError("Part-position matrix operand drift: " + before)
        new = new.replace(before, after)
        matrix_replacements.append((before, after))
    inverse = new
    for before, after in reversed(matrix_replacements):
        inverse = inverse.replace(after, before)
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("Part-position matrix complete-body inverse drift")
    record("bhEne_CalcPartsPos", old, new)
    receipts[-1].update({"complete": True,
        "source_file": "src/ps2/veronica/prog/zonzon.c",
        "generated_symbol": "recvx_raw_bhEne_CalcPartsPos",
        "classification": "complete-source-production-wired",
        "caller": "original zombie/Cerberus/ID9 collision and player source callers; current generated references are authoritative",
        "owner": "live BH_PWORK ML_WORK object locals and caller/shared Ninja matrix; no second pose state",
        "part_position_replacements": replacements,
        "part_matrix_replacements": matrix_replacements,
        "part_matrix_owner": "NULL/shared current, or exact current source local_matrix/bandersnatch_matrix[0..1] at each original operand",
        "inverse_matches_source": True,
        "failure": "actor/argument admission then original matrix and per-node model/tree operands; root and earlier-node writes retained on refusal",
        "part_tree_owner": "same actual original static row (internal starts allowed), or explicit sizeof source call-local ply_tree; admitted at each loop read",
        "part_tree_failure": "unknown/out-of-row storage required at original read; no full-count preflight, root/earlier-node matrix prefix retained; zero count has no tree demand",
        "remaining": "output storage and donor generations remain separate; FixOffset termination/empty-tree semantics and en26/natural-route joint-position parity unverified"})
    old = extract(zonzon, "bhEne_CollisionCheckWall2")
    record("bhEne_CollisionCheckWall2", old, old)
    # PlayerLink consumes the authored per-character motion displacement,
    # not a zero-initialized synthetic table. Preserve all twelve source
    # definitions and the original fourth-character reuse of Chris tables.
    link_names = [f"{character}_mtn{motion}_xz" for character in ("cl", "ch", "st")
                  for motion in ("01", "02", "04", "05")]
    link_tables = []
    for name in link_names:
        match = re.search(r"^NJS_POINT2_XZ " + name + r"\[(\d+)\]\s*=\s*\{.*?^\};", en01, re.M | re.S)
        if not match:
            raise ValueError("PlayerLink displacement table drift: " + name)
        expected = 60 if name[6:8] in ("01", "02") else 50
        if int(match[1]) != expected:
            raise ValueError("PlayerLink displacement extent drift: " + name)
        table = match[0]
        parts.append(table)
        link_tables.append({"symbol":name,"count":expected,
            "original_sha256":hashlib.sha256(table.encode()).hexdigest()})
    old = function(en01, "bhEne01_PlayerLink")
    table_map = link_names + link_names[4:8]
    count_table = "    const size_t ply_pos_count[16] = {\n        " + ",\n        ".join(
        f"sizeof({name}) / sizeof({name}[0])" for name in table_map) + "\n    };\n"
    replacements = [
        ("    int mtn_no;", "    int mtn_no = -1;\n" + count_table),
        ("    njCalcPoint(ply->mtx, (NJS_POINT3*)&ps, &opos);",
         "    recvx_actor_player_link_matrix(ply);\n    njCalcPoint(ply->mtx, (NJS_POINT3*)&ps, &opos);"),
        ("    if (ply->flg & 0x1000)\n    {",
         "    if (ply->flg & 0x1000)\n    {\n        if (sys->ply_id < 0 || sys->ply_id >= 4)\n            recvx_actor_source_require(\"player.link.character\");"),
        ("        ply_pos_p = ply_pos[(sys->ply_id * 4 + mtn_no)];",
         "        if (mtn_no < 0 || mtn_no >= 4)\n            recvx_actor_source_require(\"player.link.motion\");\n"
         "        if (ply->frm_no < 0 || (size_t)(ply->frm_no / 65536) >= ply_pos_count[sys->ply_id * 4 + mtn_no])\n"
         "            recvx_actor_source_require(\"player.link.frame\");\n"
         "        ply_pos_p = ply_pos[(sys->ply_id * 4 + mtn_no)];")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("PlayerLink consumer drift: " + before)
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("PlayerLink complete-body inverse drift")
    record("bhEne01_PlayerLink", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/en01.c",
        "replacements":replacements,"inverse_matches_source":True,"source_tables":link_tables,
        "classification":"complete-source-production-wired",
        "caller":"bhEne01 continuous exp0+0x40 flag0x80000 PlayerLink; same authored grab/release player control",
        "owner":"actual player/enemy work and twelve immutable source table definitions; no native synthetic table",
        "failure":"direct matrix admission then selected character/motion/actual frame extent at consumption; preceding px/pz/ay writes retained",
        "remaining":"natural grab/release parity and outer frame/model snapshot/full-slice ownership remain open"})
    # Player/enemy contact predicate: pure scan over room and map floor
    # triggers (ATR type2). Real floor records must feed the views; an empty
    # scan would trivialize the predicate. PosCheck first: callers need it.
    for name in ("bhEne_PosCheck", "bhEne_EnemyAtariCheck"):
        old = extract(zonzon, name)
        record(name, old, old)
    # Pure steering/direction mathematics, in caller-before-callee order.
    for name in ("NitenDir_ck", "ikou3", "bhCdirCheck", "bhEne_LeverCheck", "bhDGCdirCheck"):
        old = extract(zonzon, name)
        record(name, old, old)
    # Complete translation control retains source ordering on the live actor.
    # Only checked payload access replaces PS2 typed cross-array arithmetic.
    for name in ("bhEne_GetTranslateMtn", "bhEne_GetTranslateMtn2"):
        old = extract(zonzon, name)
        replacements = [("void " + name + "(", "void recvx_raw_" + name + "("),
            ("NJS_MKEY* mkfP;", "RecvxActorTranslationFrame mkfP;"),
            ("mtnp = &epw->mnwP[epw->mtn_no];", "mtnp = recvx_actor_translation_motion(epw);"),
            ("mkfP = (void*)&((NJS_POINT3*)mtnp->md2P->p[0])[frm];",
             "mkfP = recvx_actor_translation_frame(epw, mtnp, frm);")]
        for axis, index in (("x", 0), ("y", 1), ("z", 2)):
            delta = f"key.{axis} = mkfP->key[{index}] - mkfP->key[{index - 3}];"
            checked = f"key.{axis} = recvx_actor_translation_delta(mkfP->key[{index}] - mkfP->key[{index - 3}]);"
            replacements.append((delta, checked))
        for index in (0, 1, 2, -3, -2, -1):
            replacements.append((f"mkfP->key[{index}]", f"recvx_actor_translation_read(mkfP, {index})"))
        if name == "bhEne_GetTranslateMtn":
            statement = "        epw->py = (int)(100.0f * (0.001f + epw->py)) / 100.0f;"
            replacements.append((statement, "        recvx_actor_translation_round(epw);\n" + statement))
        else:
            statement = "        epw->spd = njScalor(&key);"
            replacements.append((statement, statement + "\n        recvx_actor_translation_speed(epw);"))
        new = old
        for before, after in replacements:
            if before not in new:
                raise ValueError("Translation source replacement drift: " + name + " / " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(replacements):
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError("Translation complete-body inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/zonzon.c",
            "generated_symbol": "recvx_raw_" + name, "replacements": replacements,
            "inverse_matches_source": True,
            "owner": "actual caller BH_PWORK position/speed; immutable room motion payload borrow"})
    # Shared steering for existing zombie/auxiliary callers; native BH_PWORK
    # remains authoritative. Keep original unmasked angle writes and ordering.
    old = extract(zonzon, "ikou")
    replacements = [("void ikou(", "void recvx_raw_ikou("),
                    ("add_dir & 0x80000000", "(unsigned int)add_dir & 0x80000000u")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("ikou complete-body replacement drift")
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("ikou complete-body inverse drift")
    record("ikou", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/zonzon.c",
        "generated_symbol": "recvx_raw_ikou", "replacements": replacements,
        "inverse_matches_source": True,
        "owner": "actual caller BH_PWORK.ay; checked ikou facade retains invalid-argument boundary"})
    damage = source("src/ps2/veronica/prog/zonzon1.c")
    # High fan-in motion selector: 107 direct callers across zombie, leech,
    # Cerberus and auxiliary enemy families.  This body only mutates the
    # actor's authored motion fields, so it can replace the native duplicate
    # without inventing a resource or scheduler fallback.
    # Enemy-authored player voice requests retain the source suppression gate.
    # Only the actual CallPlayerVoice boundary is adapted to the existing owner.
    old = extract(zonzon, "bhEne_PlayerSePlay")
    replacements = [("CallPlayerVoice(no);", "recvx_actor_request_player_voice(no);")]
    new = old.replace(*replacements[0])
    if new == old or new.replace(replacements[0][1], replacements[0][0]) != old:
        raise ValueError("Enemy player voice complete-body inverse drift")
    record("bhEne_PlayerSePlay", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/zonzon.c",
        "replacements": replacements, "inverse_matches_source": True,
        "owner": "source actor suppression flag; existing player voice callback/device owner"})
    old = extract(zonzon, "bhEne_SetVibration")
    replacements = [("void bhEne_SetVibration(", "void recvx_raw_bhEne_SetVibration("),
        ("StartVibrationEx(", "recvx_actor_enemy_vibration(")]
    new = old
    for before, after in replacements:
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Enemy vibration complete-body inverse drift")
    record("bhEne_SetVibration", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/zonzon.c",
        "generated_symbol": "recvx_raw_bhEne_SetVibration", "replacements": replacements,
        "inverse_matches_source": True, "classification": "complete-source-production-wired",
        "caller": "bhEne01_CheckMtnTbl / bhEne04_CheckMtnTbl / bhEne04_PlyDamageCheck",
        "owner": "same active actor vibration_request/context; checked attribute1 patterns9..11"})
    old = function(zonzon, "bhEne_ChgMtn")
    # Native fields retain the source 32-bit bit pattern; make signedness
    # explicit for /WX instead of relying on int-to-unsigned conversions.
    casts = [
        ("epw->hokan_count = rate;", "epw->hokan_count = (unsigned int)rate;"),
        ("(int) (epw->flg & ~0x40000)", "(epw->flg & ~0x40000u)"),
        ("(int) (epw->flg & ~0x2000000)", "(epw->flg & ~0x2000000u)"),
    ]
    new = old
    for before, after in casts:
        new = new.replace(before, after)
    record("bhEne_ChgMtn", old, new)
    # Only claim completeness if the body inverts exactly through these casts.
    back = new
    for before, after in casts:
        back = back.replace(after, before)
    if back == old:
        receipts[-1].update({"complete": True, "replacements": [[b, a] for b, a in casts],
                             "classification": "complete-source-casts-only"})
    for name in ("bhEne_DirCheck", "bhEne_DGDirCheck", "bhEne_CalcDamage"):
        old = function(damage, name)
        new = old
        if name == "bhEne_CalcDamage":
            new = old.replace("bhEne_CalcDamage(", "recvx_raw_bhEne_CalcDamage(", 1)
            # Avoid shadowing en01's private tables after combining source
            # translation units; only parameter identifiers change.
            new = new.replace("CombWepTbl", "weapons").replace("CombJointTbl", "joints")
            replacements = (
                ("bhEne_CalcDamage(BH_PWORK* epw, COMBWEP_WORK* CombWepTbl, COMBJOINT_WORK* CombJointTbl)",
                 "recvx_raw_bhEne_CalcDamage(BH_PWORK* epw, COMBWEP_WORK* weapons, COMBJOINT_WORK* joints)"),
                ("cjp = CombJointTbl;", "cjp = joints;"),
                ("cwp = &CombWepTbl[epw->wpnr_no];", "cwp = &weapons[epw->wpnr_no];"),
            )
            record(name, old, new, replacements=replacements)
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/zonzon1.c",
                                generated_symbol="recvx_raw_bhEne_CalcDamage",
                                classification="complete-source-production-wired",
                                caller="Enemy damage handlers via bhEne_CalcDamage",
                                owner="Live enemy BH_PWORK and its registered weapon/joint combo tables")
        else:
            record(name, old, new)
    # Shared signed angle helper: retain the original zero-length branch,
    # asin quadrant correction and short narrowing.  Production callers keep
    # the authored bhArcTan2 name and enter the live facade below; the source
    # body itself is emitted under a raw link symbol so no second controller
    # or approximation is introduced.
    old = function(damage, "bhArcTan2")
    new = old.replace("int bhArcTan2(", "int recvx_raw_bhArcTan2(", 1)
    if new.replace("int recvx_raw_bhArcTan2(", "int bhArcTan2(", 1) != old:
        raise ValueError("bhArcTan2 complete-body inverse drift")
    record("bhArcTan2", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/zonzon1.c",
        "generated_symbol": "recvx_raw_bhArcTan2",
        "classification": "complete-source-production-wired",
        "caller": "62 direct source callers / 105 lexical sites retain bhArcTan2",
        "owner": "actor source math facade; no persistent state or duplicate controller",
        "failure": "non-finite inputs rejected before source body; zero-length source return remains 0",
        "remaining": "runtime angle parity remains unverified without route execution"})
    # Player search/facing predicates over the host NULL current-matrix
    # service (njUnitMatrix/njRotateY/njCalcVector with a NULL matrix).
    old = extract(zonzon, "bhEne_AngleCheck")
    record("bhEne_AngleCheck", old, old)
    old = extract(source("src/ps2/veronica/prog/pwksub.c"), "bhSearchPlayer")
    record("bhSearchPlayer", old, old)
    # Route family: pure scans over the room's RUT records and transition
    # table (rutchk.c), stair triggers (ETC) and wall probes, callee first.
    rut = source("src/ps2/veronica/prog/rutchk.c")
    for name in ("bhCheckRouteID", "bhCheckRoute"):
        old = extract(rut, name)
        new = old
        if name == "bhCheckRoute":
            # The source reads the unsigned transition byte before this
            # record operand. A 255 entry is not an authored early return:
            # preserve that prefix, then refuse an unowned native record.
            operand = "rp = &rom->rutp[now];"
            replacements = [(operand, "rp = recvx_actor_route_record(now, rid, nxt);")]
            # Only the borrowed arena can interpret transition bytes as EE
            # extremes. Leave every ordinary route's expression untouched.
            for axis, extent in zip("xyz", "whd"):
                expr = f"rp->p{axis} + (0.5f * rp->{extent})"
                replacements.append((expr, f"now < rom->rut_n ? {expr} : "
                                     f"recvx_actor_route_axis(rp->p{axis}, rp->{extent})"))
            for before, after in replacements:
                if new.count(before) != 1:
                    raise ValueError("route operand drift: " + before)
                new = new.replace(before, after)
            inverse = new
            for before, after in reversed(replacements):
                inverse = inverse.replace(after, before)
            if inverse != old:
                raise ValueError("route operand inverse drift")
        record(name, old, new)
        if name == "bhCheckRoute":
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/rutchk.c",
                generated_symbol=name, inverse_matches_source=True,
                adaptation_spans=[dict(source=old[a:b], adapted=new[c:d], start=c, end=d)
                    for tag,a,b,c,d in actor_opcodes(old, new)
                    if tag != "equal"],
                owner="same room route owner; checked immutable RDX transition or camera spans, finite EE centers",
                remaining="other out-of-owner or mutable/relocated arena aliases remain required")
    for name in ("bhKaidanAtrCheck", "bhEne_CheckDirWall3", "bhEne_CheckDirWall2",
                 "bhEne_CheckDirWall", "bhEne_CheckSideWall3", "bhEne_CheckSideWall2",
                 "bhEne_CheckSideWall"):
        old = extract(zonzon, name)
        record(name, old, old)
    # Blood/meat effect writers, callee before caller. Allocation services
    # below retain checked native boundaries and original pool exhaustion.
    for name in ("bhDGCdirCheck2", "bhEne_SetBlood3", "bhEne_SetNikuhenEffect",
                 "bhEne_SetBlood4", "bhEne_SetBlood2", "bhEne_SetNikuhenEffect2", "bhEne_SetBlood",
                 "bhEne_QuickSort", "bhEne_SetDFireEffect2", "bhEne_SetDFireEffect",
                 "bhEne_SetSanEffect2", "bhEne_SetSanEffect"):
        old = extract(zonzon, name)
        new = old
        if name == "bhEne_SetBlood2":
            # Original 48-bit colour constants assigned to a 32-bit field keep
            # their low word; make the narrowing explicit.
            new = new.replace("0xFFFFFFFFFF400000", "0xFF400000u")
            new = new.replace("0xFFFFFFFFFF5F0000", "0xFF5F0000u")
            if new == old:
                raise ValueError("blood colour constant drift")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        if name in ("bhEne_SetBlood3", "bhEne_SetNikuhenEffect"):
            needle = "eff[eno].tex_id = tex_id;"
            if new.count(needle) != 1:
                raise ValueError(name + " texture owner drift")
            new = new.replace(needle, needle + "\n        recvx_actor_effect_texture_actor(eno, epw);")
        if name == "bhEne_SetDFireEffect2":
            # This source test can never be true. Preserve the water-owner
            # call and its returned position; remove only the dead address test.
            dead = "        if (&gpos == NULL)\n        {\n            gpos.y = 0;\n        }"
            if new.count(dead) != 1:
                raise ValueError("damage fire dead address comparison drift")
            new = new.replace(dead, "        /* Original &gpos == NULL branch is unreachable. */")
        damage_operand_replacements = []
        if name in ("bhEne_SetDFireEffect", "bhEne_SetSanEffect"):
            damage_operand_replacements = [
                ("epw->mlwP->obj_num", "recvx_actor_damage_effect_model(epw->mlwP)->obj_num"),
                ("&epw->mlwP->owP[no].mtx", "recvx_actor_model_joint_matrix(epw->mlwP, no)"),
                ("    owk = epw->mlwP->owP;", "    /* Actual O_WORK is demanded only by the original distance branch. */"),
                ("i++, wp++, owk++", "i++, wp++"),
                ("            vec.x = pos.x - owk->mtx[12];", "            owk = recvx_actor_model_joint_work(epw->mlwP, i);\n            vec.x = pos.x - owk->mtx[12];"),
            ]
        elif name == "bhEne_SetDFireEffect2":
            damage_operand_replacements = [
                ("    ltbl = &ltbl[no];", "    /* Keep the base until the first source table-field demand. */"),
                ("    sys->ef.sy = sys->ef.sx = ltbl->size", "    ltbl = recvx_actor_damage_effect_table_row(ltbl, no);\n    sys->ef.sy = sys->ef.sx = ltbl->size"),
                ("&epw->mlwP->owP[ltbl->lnk_obj]", "recvx_actor_model_joint_work(epw->mlwP, ltbl->lnk_obj)"),
            ]
        elif name == "bhEne_SetSanEffect2":
            damage_operand_replacements = [
                ("    owk = &epw->mlwP->owP[no];", "    /* Actual O_WORK is demanded only by the original direction call. */"),
                ("    ltbl = &ltbl[no];", "    /* Keep the base until the first source table-field demand. */"),
                ("    ofp.x = ltbl->x", "    ltbl = recvx_actor_damage_effect_table_row(ltbl, no);\n    ofp.x = ltbl->x"),
                ("    if (bhDGCdirCheck2((NJS_VECTOR*)&epw->dvx, owk)", "    owk = recvx_actor_model_joint_work(epw->mlwP, no);\n    if (bhDGCdirCheck2((NJS_VECTOR*)&epw->dvx, owk)"),
            ]
        for before, after in damage_operand_replacements:
            if new.count(before) != 1:raise ValueError("Damage effect operand drift: " + name + ": " + before)
            new = new.replace(before, after, 1)
        new = record(name, old, new)
        if damage_operand_replacements:
            spans=[]
            for tag,a0,a1,b0,b1 in actor_opcodes(old, new):
                if tag!="equal":spans.append({"source_start":a0,"source_end":a1,"generated_start":b0,"generated_end":b1,"source":old[a0:a1],"generated":new[b0:b1]})
            inverse=new
            for span in reversed(spans):
                a,b=span["generated_start"],span["generated_end"]
                if inverse[a:b]!=span["generated"]:raise ValueError("Damage effect inverse span drift: " + name)
                inverse=inverse[:a]+span["source"]+inverse[b:]
            if inverse!=old:raise ValueError("Damage effect complete inverse drift: " + name)
            receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/zonzon.c",
                "classification":"complete-source-production-wired","generated_symbol":name,
                "damage_operand_replacements":damage_operand_replacements,"adaptation_spans":spans,
                "inverse_matches_source":True,"caller":"original ID1/4/9 DamageAdd source consumers",
                "owner":"same actual ML_WORK descriptor/O_WORK allocations and mutable en01/en04/en09 BT_WORK arrays",
                "operand_failure":"source SYS/RNG/water and earlier effect writes retained; actual row/joint demand only",
                "remaining":"direct outputs, donor independent generations/full slices, ID17/22/26 and natural behavior"})
    # Bite frame effect: original table scan over EN01_KAMI_WORK entries,
    # calling the real blood writers above.
    kami_table = re.search(r"^EN01_KAMI_WORK en01_keff_tbl\[\d+\]\s*=\s*\{.*?\};", en01, re.M | re.S)
    if not kami_table:
        raise ValueError("en01_keff_tbl source table drift")
    parts.append(kami_table[0])
    old = function(en01, "bhEne01_KamiEffect")
    record("bhEne01_KamiEffect", old, old)
    # Water frame effect: same table-scan shape; the effect services
    # (bhSetEffect/bhSetWaterSplash2) remain explicit REQUIRED leaves.
    # The EN01_WATER_WORK member is named `eff`, colliding with the host's
    # effects-array macro; scope the macro away for this function only.
    water_table = re.search(r"^EN01_WATER_WORK en01_weff_tbl\[\d+\]\s*=\s*\{.*?\};", en01, re.M | re.S)
    if not water_table:
        raise ValueError("en01_weff_tbl source table drift")
    parts.append(water_table[0])
    old = function(en01, "bhEne01_WaterEffect")
    record("bhEne01_WaterEffect", old,
           '#pragma push_macro("eff")\n#undef eff\n' + old + '\n#pragma pop_macro("eff")')
    # Motion fix offset over the bounded host matrix stack (njPushMatrixEx /
    # njPopMatrixEx / njSetMatrix NULL-current conventions above).
    old = function(source("src/ps2/veronica/prog/Motion.c"), "bhCalcFixOffset")
    replacements = [
        ("&((BH_PWORK*)ewP->lkwkp)->mlwP->owP[ewP->lkono].mtx",
         "recvx_actor_fix_parent_matrix(ewP)"),
        ("objP = &mlwP->objP[*datP++];",
         "objP = recvx_actor_model_object(mlwP, *datP++);"),
        ("&mlwP->owP[datP[-1]].mtx",
         "recvx_actor_model_joint_matrix(mlwP, datP[-1])"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("Fix-offset model operand drift: " + before)
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("Fix-offset complete-body inverse drift")
    tree_replacements = [
        ("void bhCalcFixOffset(", "void recvx_raw_bhCalcFixOffset("),
        ("NJS_POINT3* rtnP)", "NJS_POINT3* rtnP, const char* tree_base, size_t tree_bytes)"),
        ("while (*datP != -1)", "while (recvx_actor_fix_tree_read(datP, tree_base, tree_bytes, 0) != -1)"),
        ("recvx_actor_model_object(mlwP, *datP++)",
         "recvx_actor_model_object(mlwP, recvx_actor_fix_tree_read(datP++, tree_base, tree_bytes, 0))"),
        ("recvx_actor_model_joint_matrix(mlwP, datP[-1])",
         "recvx_actor_model_joint_matrix(mlwP, recvx_actor_fix_tree_read(datP, tree_base, tree_bytes, 1))"),
    ]
    for before, after in tree_replacements:
        if new.count(before) != 1:
            raise ValueError("Fix-offset tree operand drift: " + before)
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements + tree_replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old:
        raise ValueError("Fix-offset tree complete-body inverse drift")
    record("bhCalcFixOffset", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/Motion.c",
        "generated_symbol": "recvx_raw_bhCalcFixOffset", "classification": "complete-source-production-wired",
        "model_operand_replacements": replacements, "inverse_matches_source": True,
        "caller": "original zombie/ID9 CheckMtnTbl and player FixPosition/XYZ source callers",
        "owner": "live cached ML_WORK; independently admitted actual geometry/O_WORK node allocations; linked parent generation checked at source operand",
        "failure": "source Push/root/prior node matrix prefixes retained; no entry whole-tree preflight",
        "tree_operand_replacements": tree_replacements,
        "tree_owner": "same actual source en01/en09 row or player PlyLegRoute row; internal start allowed; immutable credentials forwarded synchronously",
        "tree_failure": "unknown/cross-row required at original condition/index/tail byte read; row-start empty tail rejects after dst calculation, never forms before-row pointer",
        "remaining": "direct matrix destinations, offset/output storage, donor independent generations and natural-route parity"})
    # Effect allocation service: bounded 512-slot O_WRK pool scan with source
    # field publication. Sprite-particle production and lifecycle follow
    # below; unsupported line primitives retain a checked REQUIRED boundary.
    # Full source reset uses sizeof(eff), resolved to the authoritative native
    # O_WRK array. Host lifecycle checks retire the matching native reservations.
    # Complete initializer runs on the actual destination actor state. Live
    # Title/pool operands remain explicit; checked reached callbacks adapt only
    # native MLD/TEXLIST/arena services and retain earlier source writes.
    old = extract(source("src/ps2/veronica/prog/effect.c"), "bhInitEffect")
    replacements = [
        ("void bhInitEffect()", "int recvx_raw_bhInitEffect(const RecvxActorEffectInitialization *initialization)"),
        ("sys->yk_ct", "(*initialization->casing_cursor)"),
        ("sys->eft_n", "(*initialization->effect_task_count)"),
        ("dp = sys->memp;", "dp = initialization->input;"),
        ("sz = *(int*)sys->memp;", "if (!initialization->model_size(initialization->context, initialization->input, &sz)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("flg != -1", "flg != UINT32_MAX"),
        ("ef_info", "source_effect_info"),
        ("bhMlbBinRealize(dp, (ML_WORK*)&sys->efm[i]);", "if (!initialization->model_publish(initialization->context, (unsigned)i, dp, sz)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("sz = *(int*)dp;", "if (!initialization->model_size(initialization->context, dp, &sz)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("sys->ef_tlist.textures = sys->ef_tex;", "if (!initialization->list_begin(initialization->context)) return RECVX_ACTOR_SOURCE_REQUIRED;\n    initialization->textures->first_slot = 0;"),
        ("sys->ef_ct = bhSetMemPvpTexture(&sys->ef_tlist, (unsigned char*)(((int)dp + 31) & ~0x1F), 0);", "if (!initialization->register_textures(initialization->context, (unsigned char*)(((uintptr_t)dp + 31u) & ~(uintptr_t)0x1Fu), &sys->ef_ct)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("sys->memp = dp;", "if (!initialization->work_begin(initialization->context, dp, poln, ef)) return RECVX_ACTOR_SOURCE_REQUIRED;\n    (*initialization->cursor) = dp;"),
        ("sys->memp = bhKeepObjWork((ML_WORK*)&sys->efm[ef[i]], sys->memp);", "if (!initialization->keep_work(initialization->context, (unsigned)ef[i])) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("njSetTexture(&sys->ef_tlist);", "if (!initialization->select_textures(initialization->context)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("njSetPaletteBankNum(0, 0);", "if (!initialization->set_bank(initialization->context, 0u, 0u)) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("sys->ef_pbkb[i] = *(unsigned char*)(sys->ef_tlist.textures[sys->ef_tn[i]].texaddr + 4);", "if (!initialization->read_bank(initialization->context, (unsigned)sys->ef_tn[i], &sys->ef_pbkb[i])) return RECVX_ACTOR_SOURCE_REQUIRED;"),
        ("sys->ss_flg", "(*initialization->system_flags)"),
        ("sys->ef_tlist.nbTexture", "initialization->textures->nbTexture"),
        ("sys->ef_ctb", "initialization->textures->ef_ctb"),
        ("sys->ef_ct", "initialization->textures->ef_ct"),
        ("sys->ef_tn", "initialization->textures->ef_tn"),
        ("sys->ef_pbkb", "initialization->textures->ef_pbkb"),
    ]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Complete effect initializer source drift: " + before)
        new = new.replace(before, after)
    if new[-1] != "}": raise ValueError("Effect initializer tail drift")
    new = new[:-1] + "    return RECVX_ACTOR_SOURCE_OK;\n}"
    inverse = new.replace("    return RECVX_ACTOR_SOURCE_OK;\n}", "}")
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Complete effect initializer exact inverse drift")
    table = re.search(r"const EFFECT_INFO ef_info\[21\] = \{.*?\};", source("src/ps2/veronica/prog/effect.c"), re.S).group()
    adapted_table = table.replace("const EFFECT_INFO ef_info[21]", "static const struct { uint32_t flg; int32_t nbAnim; } source_effect_info[21]").replace("{-1, 0}", "{UINT32_MAX, 0}")
    parts.append('#include "versions/ps2/runtime/effect_runtime.h"\n' + adapted_table)
    record("bhInitEffect", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effect.c",
        "generated_symbol": "recvx_raw_bhInitEffect", "replacements": replacements,
        "return_adaptation": "source void becomes checked result; original final flag precedes success",
        "exact_inverse": True, "classification": "complete-source-production-wired",
        "table_source_sha256": hashlib.sha256(table.encode()).hexdigest(),
        "table_generated_sha256": hashlib.sha256(adapted_table.encode()).hexdigest(),
        "caller": "shared Monitor kind0/1 case4 -> same actual actor source owner",
        "owner": "actual effects/SYS.bl_ct, borrowed live Title SYS texture owner/eft_n/flags/cursor and shared pool casing_cursor; original loop locals stay local",
        "services": "checked current MLD, shared registry list/selection, copied texture backing, original arena work; no second initializer controller",
        "failure": "reached callback refusal retains all prior source/count/registry/model/work writes; common cold startup receipt rejects replay",
        "remaining": "dependency closure/runtime evidence separate; raw32 pointer realization and device submission remain native compatibility seams"})
    old = function(source("src/ps2/veronica/prog/effect.c"), "bhClearEffect")
    record("bhClearEffect", old, old)
    old = function(source("src/ps2/veronica/prog/effect.c"), "bhDeleteYakkyou")
    record("bhDeleteYakkyou", old,
        old.replace("bhDeleteYakkyou(", "recvx_actor_raw_delete_casings(", 1))
    for name in ("bhSetEffectTb", "bhSetEffect"):
        old = function(source("src/ps2/veronica/prog/effect.c"), name)
        if old.count("!(opp->flg & 0x3)") != 1:
            raise ValueError("Effect allocation scan drift: " + name)
        symbol = "recvx_raw_" + name
        rename = (name + "(", symbol + "(")
        claim = ("!(opp->flg & 0x3)", "recvx_actor_effect_claim(opp)")
        new = old.replace(*rename, 1).replace(*claim)
        record(name, old, new, replacements=(rename, claim) if name == "bhSetEffect" else ())
        if name == "bhSetEffectTb":
            receipts[-1].update({"generated_symbol": "recvx_raw_bhSetEffectTb", "complete": True})
        else:
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/effect.c",
                generated_symbol=symbol, caller="bhCPM2_act_run and other source callers via bhSetEffect",
                owner="source O_WRK effect scan and shared slot generation via recvx_actor_effect_claim")
    for name in ("bhEff016", "bhEff017", "bhEff029"):
        old = function(source("src/ps2/veronica/prog/effsub1.c"), name)
        record(name, old, old)
    # Complete linked tank UV controller. Keep each model access at its source
    # point; int32 arithmetic and signed low16 conversions are explicit on x64.
    old = function(source("src/ps2/veronica/prog/effsub1.c"), "bhEff120")
    replacements = [
        ("az = ep->mlwP->objP[11].ang[2] - op->azp;",
         "az = recvx_actor_sensya_delta(recvx_actor_sensya_angle(ep), op->azp);"),
        ("op->azp = ep->mlwP->objP[11].ang[2];",
         "op->azp = recvx_actor_sensya_angle(ep);"),
        ("-op->ct1", "recvx_actor_sensya_negate(op->ct1)"),
        ("op->ct1 += op->ct0;", "op->ct1 = recvx_actor_sensya_add(op->ct1, op->ct0);"),
        ("op->ct1 += 1024;", "op->ct1 = recvx_actor_sensya_add(op->ct1, 1024);"),
    ]
    for node in (4, 2):
        replacements.append(("npSetOffsetUV(ep->mlwP->objP[" + str(node) + "].model, 0, ",
                             "recvx_actor_sensya_offset_uv(ep, " + str(node) + "u, "))
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Sensya source operand drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Sensya complete-body inverse drift")
    record("bhEff120", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/effsub1.c",
        "replacements":replacements,"inverse_matches_source":True,
        "classification":"complete-source-production-wired",
        "caller":"RM3020 event1 opcode96 -> bhSetEffect120 -> shared Effect ascending512",
        "owner":"same O_WRK/parent allocation generation and mutable actor model plist; existing actor renderer",
        "failure":"reached node4 then node2 writes retain prefix; room failure latch refuses replay",
        "boundary":"source/static only; runtime, freeze, return/Load and visuals unverified"})
    # RM3240's original record202 produces203 on the existing actor SYS/512.
    eff5_header = source("include/ps2/veronica/prog/effsub5.h")
    uv5 = re.search(r"typedef struct EFF5UV\s*\{.*?\}\s*EFF5UV;", eff5_header, re.S)
    if not uv5: raise ValueError("Jet UV layout drift")
    parts.append(re.sub(r"//[^\n]*", "", uv5[0]))
    jet_replacements = {
        "bhEff202": [
            ("rand()", "recvx_actor_source_rand()"),
            ("op->ct1 = (unsigned short)(op->ct1 + 1024);", "op->ct1 = (unsigned short)((unsigned)op->ct1 + 1024u);"),
            ("op->ct2 = (unsigned short)(op->ct2 + 64);", "op->ct2 = (unsigned short)((unsigned)op->ct2 + 64u);"),
            ("op->ct0++;", "op->ct0 = recvx_actor_jet_increment(op->ct0);"),
            ("pEffect->mdlver = (unsigned int)(4.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) & 0xFF;",
             "pEffect->mdlver = (unsigned char)((unsigned int)(4.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) & 0xFFu);"),
            ("(int)(7281.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) - 3640;",
             "(short)((int)(7281.0f * (-recvx_actor_source_rand() / -2.1474836E9f)) - 3640);"),
            ("njRotateZ(NULL, 65535.0f * (-recvx_actor_source_rand() / -2.1474836E9f));",
             "njRotateZ(NULL, (int)(65535.0f * (-recvx_actor_source_rand() / -2.1474836E9f)));"),
            ("eff[lNumber].exp0 = (unsigned char*)op;", "recvx_actor_jet_parent_set(lNumber, op);"),
        ],
        "bhEff203": [
            ("opp = (O_WRK*)op->exp0;", "opp = recvx_actor_jet_parent(op);"),
            ("op->ct1 = 60.0f / op->sz;", "op->ct1 = recvx_actor_jet_lifetime(60.0f, op->sz);"),
            ("op->ct1 = 30.0f / op->sz;", "op->ct1 = recvx_actor_jet_lifetime(30.0f, op->sz);"),
            ("pInfo = &Eff203UvInfo[op->mdlver];", "pInfo = &Eff203UvInfo[recvx_actor_jet_uv(op->mdlver)];"),
            ("op->ct0++;", "op->ct0 = recvx_actor_jet_increment(op->ct0);"),
            ("((O_WRK*)op->exp0)->spd", "opp->spd"),
            ("op->ax = (short)((op->ax * (int)(100.0 - (5.0 * op->sz))) / 100);", "op->ax = recvx_actor_jet_damp(op->ax, op->sz);"),
            ("op->ay = (short)((op->ay * (int)(100.0 - (5.0 * op->sz))) / 100);", "op->ay = recvx_actor_jet_damp(op->ay, op->sz);"),
            ("((0xFF - ((op->ct0 * 0xFF) / op->ct1)) << 24) | 0xFFFFFF", "recvx_actor_jet_color(op->ct0, op->ct1)"),
            ("op->tv[3].col = -1;", "op->tv[3].col = UINT32_MAX;"),
        ],
    }
    for name in ("bhEff202", "bhEff203"):
        old = function(source("src/ps2/veronica/prog/effsub5.c"), name)
        new = old
        for before, after in jet_replacements[name]:
            if before not in new: raise ValueError("Jet source operand drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(jet_replacements[name]): inverse = inverse.replace(after, before)
        if inverse != old: raise ValueError("Jet complete body inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub5.c",
            "replacements": jet_replacements[name], "inverse_matches_source": True,
            "classification": "complete-source-production-wired",
            "caller": "RM3240 record3 id202/type3 + scd0 EVT+a0 91030300 -> shared Effect ascending512 ->203",
            "owner": "single actor source O_WRK/SYS.ef/shared512; exp0 points to exact effect allocation epoch; room registration60",
            "portability": "explicit low32 counter/product, signed low16 angle, unsigned color shift; checked reached float conversion/divisor/UV",
            "failure": "source and RNG prefixes retained; room Effect failure latch; no replay until retirement",
            "boundary": "source/static only; runtime, return/Load/freeze and visuals unverified"})
    spray_file = "src/ps2/veronica/prog/effsub5.c"
    spray = source(spray_file)
    for name in ("bhEff206", "bhEff207"):
        old = function(spray, name)
        replacements = (("pEffect->type = op->type - 1;", "pEffect->type = (unsigned short)(op->type - 1u);"),
                        ("op->flg &= ~0x1000000;", "op->flg &= ~0x1000000u;"),
                        ("pEffect->ay = op->ay;", "pEffect->ay = (short)op->ay;"),
                        ("pEffect->ax = op->ax;", "pEffect->ax = (short)op->ax;")) if name == "bhEff206" else (
            ("rand()", "recvx_actor_source_rand()"), ("op->tv[3].col = -1;", "op->tv[3].col = UINT32_MAX;"))
        new = old
        for before_text, after_text in replacements:
            if before_text not in new: raise ValueError("Spray source operand drift: " + before_text)
            new = new.replace(before_text, after_text)
        inverse = new
        for before_text, after_text in reversed(replacements):
            inverse = inverse.replace(after_text, before_text)
        if inverse != old: raise ValueError("Spray source inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": spray_file,
            "replacements": replacements, "inverse_matches_source": True,
            "classification": "complete-source-production-wired",
            "caller": "room effect record 206 to bhControlEffect and the original child 207",
            "owner": "shared room/epoch O_WRK and SYS.ef pool, original RNG, TRS queue and room texture 62"})
    parts.append("static int recvx_actor_player_check_flag(unsigned int *, unsigned int);")
    gas_file = "src/ps2/veronica/prog/effsub1.c"
    gas = source(gas_file)
    gas_replacements = {
        "bhEff127": [
            ("bhCkFlg(sys->ev_flg, 2)", "recvx_actor_player_check_flag(recvx_actor_player_event_flags(2u), 2u)"),
            ("rand()", "recvx_actor_source_rand()"),
            ("sys->ef.mdlver = op->lkono;", "sys->ef.mdlver = (unsigned short)op->lkono;"),
            ("plp->mlwP->owP[5].mtx[13]", "recvx_actor_gas_player_height()"),
        ],
        "bhEff128": [
            ("op->ct1 = 160.0f * njSin(op->ct0);", "op->ct1 = (int)(160.0f * njSin(op->ct0));"),
            ("(op->ct1 << 24)", "((uint32_t)op->ct1 << 24)"),
            ("    }\n    \n    op->tv[0].col = argb;", "    default:\n        recvx_actor_source_invalid(\"effect.gas.palette\");\n    }\n    \n    op->tv[0].col = argb;"),
            ("    sys->ef_trs[sys->ef_trsn++] = op;",
             "    if (sys->ef_trsn >= 512u) recvx_actor_source_require(\"effect.gas.trs-capacity\");\n    sys->ef_trs[sys->ef_trsn++] = op;"),
        ],
    }
    for name, replacements in gas_replacements.items():
        old = function(gas, name)
        new = old
        counts = []
        for before, after in replacements:
            count = new.count(before)
            if not count:
                raise ValueError("Gas source operand drift: " + before)
            counts.append(count)
            new = new.replace(before, after)
        inverse = new
        for (before, after), count in reversed(list(zip(replacements, counts))):
            inverse = inverse.replace(after, before, count)
        if inverse != old:
            raise ValueError("Gas source inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update(complete=True, source_file=gas_file, replacements=replacements,
            replacement_counts=counts, inverse_matches_source=True,
            classification="complete-source-production-wired",
            caller="RM7210 ID127/2 plus live EffDispSet/EffTypeSet -> ID128 TRS",
            owner="same room-generation actor effect pool, SYS.gas_py and player")
    from make_water_effect_source import append_water_effects, append_waterfall
    append_water_effects(source, function, record, receipts)
    append_waterfall(source, function, parts, record, receipts)
    # Original sprite-particle allocation/update, including the two O_WRK
    # workspace reservations. Rendering publishes native commands separately;
    # no PS2 texture-list pointer or function pointer crosses that boundary.
    particle = source("src/ps2/veronica/prog/effsub3.c")
    parts.append("#pragma warning(push)\n#pragma warning(disable: 4305) /* original float table literals */")
    for pattern in (r"EFF302PRM_WORK Eff302Prm\[20\]\s*=\s*\{.*?\};",
                    r"static const PD_WORK PtclDat\d+\[\d+\]\s*=\s*\{.*?\};",
                    r"static const PT_WORK PtclTbl\[19\]\s*=\s*\{.*?\};"):
        tables = re.findall(pattern, particle, re.S)
        if not tables:
            raise ValueError("Particle table drift")
        parts.extend(tables)
    parts.append("#pragma warning(pop)")
    parts.append('''int recvx_actor_particle_draw_kind(unsigned movement) {
    for (unsigned type=0;type<19;++type)
        for (int entry=0;entry<PtclTbl[type].set_num;++entry)
            if ((unsigned)PtclTbl[type].pdP[entry].mov_no==movement)
                return PtclTbl[type].pdP[entry].drw_typ;
    return -1;
}''')
    parts.append("static unsigned int owk_scn_noG;\n"
                 "_Static_assert(sizeof(E02_WORK) <= sizeof(O_WRK), \"particle host work extent\");\n"
                 "_Static_assert(sizeof(E02_WRK) <= sizeof(O_WRK), \"particle vertex extent\");")
    for name in ("AllocOwork", "AllocOworkOne"):
        old = extract(particle, name)
        if old.count("!(oP->flg & 0x3)") != 1:
            raise ValueError("Effect workspace allocation scan drift: " + name)
        record(name, old, old.replace("!(oP->flg & 0x3)", "recvx_actor_effect_claim(oP)"))
    old = function(particle, "bhSetBloodPoolLnk")
    record("bhSetBloodPoolLnk", old, old.replace("bhSetBloodPoolLnk(", "recvx_raw_bhSetBloodPoolLnk(", 1))
    old = function(particle, "bhEff300")
    record("bhEff300", old, old)
    parts.append('_Static_assert(sizeof(E17_WORK) == 0x27c && sizeof(E17_WORK) <= sizeof(O_WRK), "source blood pool workspace extent");')
    old = extract(particle, "bhSetEffParticle")
    new = old.replace("bhSetEffParticle(", "recvx_raw_bhSetEffParticle(", 1)
    new = new.replace("O_WRK* oP;", "O_WRK* oP = NULL;")
    new = new.replace("(void*)FuncTbl[pdP->drw_typ]", "NULL")
    new = new.replace("&sys->ef_tlist", "NULL").replace("sys->ef_tn[4]", "0 /* native texture group 4, relative slot */")
    record("bhSetEffParticle", old, new)
    old = extract(particle, "bhSetEffParticleMk2")
    new = old.replace("bhSetEffParticleMk2(", "recvx_raw_bhSetEffParticleMk2(", 1)
    new = new.replace("oP->lkono = lnk_no;", "oP->lkono = lnk_no;\n            recvx_actor_particle_link_record(oP, ewP);", 1)
    new = new.replace("O_WRK* oP;", "O_WRK* oP = NULL;")
    new = new.replace("(void*)FuncTbl[pdP->drw_typ]", "NULL")
    new = new.replace("&sys->ef_tlist", "NULL").replace("sys->ef_tn[4]", "0 /* native texture group 4, relative slot */")
    record("bhSetEffParticleMk2", old, new)
    old = function(particle, "bhEff302")
    parts.append("#define lcmat (&recvx_actor_source_active->local_matrix)")
    record("bhEff302", old, old.replace("rand()", "recvx_actor_source_rand()"))
    parts.append("#undef lcmat")
    old = extract(particle, "bhEff_PtclLineDraw")
    new = old.replace("static void bhEff_PtclLineDraw(", "void recvx_raw_bhEff_PtclLineDraw(", 1)
    # The original function constructs world endpoints. The native renderer
    # applies the authoritative view/projection, not a second CPU camera.
    new = new.replace("njSetMatrix(NULL, cam.mtx);", "/* World-space endpoints; native draw applies the camera. */")
    new = new.replace("njDrawLine3D(", "recvx_actor_emit_particle_line(")
    record("bhEff_PtclLineDraw", old, new)
    old = function(source("src/ps2/veronica/prog/effsub1.c"), "bhEff001")
    new = old.replace("op->py = ((O_WRK*)pp->mlwP->owP)->pyb;",
        'recvx_actor_source_require("shadow.ground.legacy-owork-alias");')
    if new == old: raise ValueError("Shadow legacy alias drift")
    queue = "sys->ef_mdf[sys->ef_mdfn++] = op;"
    if new.count(queue) != 1: raise ValueError("Shadow queue source seam drift")
    new = new.replace(queue, "recvx_actor_shadow_enqueue(op);")
    record("bhEff001", old, new)
    receipts[-1].update({"complete": False, "source_file": "src/ps2/veronica/prog/effsub1.c",
        "caller": "actor Effect shared512 -> bhEff001 (authenticated type1 parent allocation; RM6000 ids93/91 and existing crane56)",
        "owner": "original actor O_WRK/ef_mdf; native convex receiver presentation",
        "remaining": "type0 and legacy floor alias; full modifier device/GS parity"})
    # Original per-entry draw placement, shared by the real ID1/304 modifier
    # callers and the future spider258 family. GPU/GS drawing remains native.
    modifier = function(source("src/ps2/veronica/prog/effect.c"), "bhDrawMdfEffect")
    if hashlib.sha256(modifier.encode()).hexdigest() != "39a4a81cdb8b0c15a3eb4c01815fb26ec308a67b7eb3e4b802ae8e664fc1d5e1":
        raise ValueError("Modifier draw source identity drift")
    start = modifier.index("            njPushMatrixEx();", modifier.index("mlp = op->mlwP;"))
    end = modifier.index("            njMultiMatrix(NULL, op->mtx);", start)
    body = modifier[start:end]
    replacements = [
        ("njTranslateEx((NJS_POINT3*)&op->px);", "njTranslate(NULL, op->px, op->py, op->pz);"),
        # njRotateEx(lv0) is Z/Y/X, distinct from linked njRotateXYZ.
        ("njRotateEx(&op->ax, 0);", "njRotateZ(NULL, op->az);\n                njRotateY(NULL, op->ay);\n                njRotateX(NULL, op->ax);"),
        ("njGetMatrix(op->mtx);", "njSetMatrix(op->mtx, &recvx_actor_source_active->current_matrix);"),
        ("&((O_WRK*)op->lkwkp)->mlwP->owP[op->lkono].mtx", "recvx_actor_modifier_parent_matrix(op)"),
    ]
    adapted = body
    for before,after in replacements:
        if adapted.count(before)!=1:raise ValueError("Modifier matrix operand drift: "+before)
        adapted=adapted.replace(before,after,1)
    generated = "void recvx_raw_modifier_matrix(O_WRK *op)\n{\n" + adapted + "}\n"
    generated = "\n".join(line.rstrip() for line in generated.splitlines())+"\n"
    spans=[dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=body[a:b],generated=generated[c:d])
        for tag,a,b,c,d in actor_opcodes(body, generated) if tag!='equal']
    inverse=generated
    for span in reversed(spans):
        a,b=span['generated_start'],span['generated_end']
        if inverse[a:b]!=span['generated']:raise ValueError("Modifier matrix inverse span drift")
        inverse=inverse[:a]+span['source']+inverse[b:]
    if inverse!=body:raise ValueError("Modifier matrix slice inverse drift")
    record("bhDrawMdfEffect/placement",body,generated)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/effect.c",
        generated_symbol="recvx_raw_modifier_matrix",source_function_sha256=hashlib.sha256(modifier.encode()).hexdigest(),
        adaptation_spans=spans,inverse_matches_source=True,
        caller="bounded ordinary/full main draw prepare, original visible ef_mdf FIFO entry before TRS",
        owner="same authoritative O_WRK.mtx; immutable room/view derived volume, no controller rerun",
        remaining="full bhDrawMdfEffect/GS device drawing, legacy special scopes, spider258 producer/controller and complete spider family")
    old = function(source("src/ps2/veronica/prog/effsub1.c"), "bhEff005")
    new = old.replace("UV_WORK* uvp;", "UV_WORK* uvp = NULL;")
    record("bhEff005", old, re.sub(r"(op->tv\[\d\]\.col = )-1;", r"\g<1>0xFFFFFFFFu;", new))
    fire_type = re.search(r"typedef struct EN01_FIRE_WORK\s*\{.*?\}\s*EN01_FIRE_WORK;",
                          source("include/ps2/veronica/prog/en01.h"), re.S)
    fire_table = re.search(r"EN01_FIRE_WORK en01_fire_tbl\[14\]\s*=\s*\{.*?\};", en01, re.S)
    if not fire_type or not fire_table:
        raise ValueError("Linked zombie fire table drift")
    parts.extend((fire_type[0], fire_table[0]))
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))")
    old = function(en01, "bhEne01_LinkFireEffect")
    new = old.replace("bhEne01_LinkFireEffect(", "recvx_raw_bhEne01_LinkFireEffect(", 1)
    new = new.replace("rand()", "recvx_actor_source_rand()")
    # The sentinel is -1 on the signed-char PS2/MSVC targets. Avoid forming
    # a pointer before the start of the table even though it is not used.
    needle = "        eff_p = &en01_fire_tbl[*ftbl_p];\n        if (*ftbl_p != -1)\n        {"
    if needle not in new:
        raise ValueError("Linked fire sentinel drift")
    new = new.replace(needle, "        if (*ftbl_p != -1)\n        {\n            eff_p = &en01_fire_tbl[*ftbl_p];")
    record("bhEne01_LinkFireEffect", old, new)
    parts.append("#undef EXP0_I")
    fire = source("src/ps2/veronica/prog/effsub4.c")
    effect_layout = re.search(r"typedef struct EFF370_WORK\s*\{.*?\}\s*EFF370_WORK;",
                             source("include/ps2/veronica/prog/effsub4.h"), re.S)
    if not effect_layout:
        raise ValueError("Blood emitter layout drift")
    layouts.append(re.sub(r"//[^\n]*", "", effect_layout[0]))
    for name in ("bhEff_SetSprite", "bhEff_SetSpriteAnime"):
        old = function(fire, name)
        record(name, old, old)
    for name in ("bhEff_Sub350", "bhEff_Sub351"):
        old = function(fire, name)
        replacements = []
        if name == "bhEff_Sub350":
            replacements = [
                ("0.08f * op->ct2", "0.08f * (float)op->ct2"),
                ("rand()", "recvx_actor_source_rand()"),
                ("bhEne01_SePlay((BH_PWORK*)op->lkwkp, (NJS_POINT3*)&op->px, 8961);",
                 "recvx_actor_zombie_acid_sound(op);"),
                ("bhEne_HitCheckParts(plp, &op->cspr.c);",
                 "recvx_actor_zombie_acid_hit_parts(&op->cspr.c);"),
                ("eff[eno].tex_id = op->tex_id;",
                 "eff[eno].tex_id = op->tex_id; recvx_actor_effect_texture_copy(eno, op);")]
        new = old
        for before, after in replacements:
            if before not in new:
                raise ValueError("Zombie acid source drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(replacements):
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError("Zombie acid inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/effsub4.c",
            complete=False, replacements=replacements, inverse_matches_source=True,
            caller="ID1 MV09 -> source Effect 350 -> impact 351",
            owner="shared O_WRK pool, current player and emitter model texture")
    old = function(fire, "bhEff_Sub352")
    new = old.replace("rand()", "recvx_actor_source_rand()")
    parts.append("#define cam (recvx_actor_source_active->effect_camera)")
    record("bhEff_Sub352", old, new)
    parts.append("#undef cam")
    for name in ("bhEff_SetBlood5", "bhEff_Sub356", "bhEff_Sub362", "bhEff_Sub363", "bhEff_Sub370",
                 "bhEff_Sub371", "bhEff_Sub372", "bhEff_Sub373"):
        old = function(fire, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        new = re.sub(r"(op->tv\[0\]\.col = )-1;", r"\g<1>0xffffffffu;", new)
        if name == "bhEff_Sub370":
            needle = "eff[eno].txp[0] = op->txp[0];"
            if new.count(needle) != 1:
                raise ValueError("Blood emitter texture inheritance drift")
            new = new.replace(needle, needle + "\n                        recvx_actor_effect_texture_copy(eno, op);")
        record(name, old, new)
    acid = source("src/ps2/veronica/prog/effsub2.c")
    for name in ("bhEff_SetUVInfo", "bhEff_SetBaseColor", "bhEff_E00_Acid", "bhEff_E00_AcidGenerator"):
        old = function(acid, name)
        record(name, old, old.replace("rand()", "recvx_actor_source_rand()"))
    for name, effect_id in (("bhEff_E00_Fire", 252), ("bhEff_E05_Blood", 259)):
        old = extract(acid, name)
        new = old.replace("bhEff_SetBaseColor(op, -1)", "bhEff_SetBaseColor(op, UINT32_MAX)")
        if effect_id == 252:
            needle = "op->frm_no = 10.0f * (-rand() / -2.1474836E9f);"
            if new.count(needle) != 1:
                raise ValueError("Attached fire random start operand drift")
            # Keep the random start within ten live frames; float rounding at
            # the top of the RNG range can otherwise select the UV sentinel.
            new = new.replace(needle, "op->frm_no = (int)(10.0 * recvx_actor_source_rand() / 2147483648.0);")
        record(name, old, new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/effsub2.c", complete=True,
            caller="bhControlEffect source TRS / ID" + str(effect_id),
            owner="shared 512-slot O_WRK and generation-owned texture/placement")
    # Shared blood burst and sprite controllers. Preserve their authored
    # colour/palette, child allocation, wait and ascending Effect scheduling.
    blood_header = source("include/ps2/veronica/prog/effsub2.h")
    parts.append(re.search(r"typedef struct P_WK\s*\{.*?\}\s*P_WK;", blood_header, re.S)[0])
    blood_helper = source("src/ps2/veronica/prog/zonzon1.c")
    decl = re.search(r"unsigned int BloodCol\[4\]\[2\]\s*=\s*\{.*?\};", blood_helper, re.S)[0]
    parts.append(decl.replace("BloodCol", "recvx_burst_BloodCol"))
    for name in ("bhEff_E00_BloodBurst", "bhEff_E00_Blood"):
        old = extract(acid, name)
        new = old.replace("BloodCol[", "recvx_burst_BloodCol[")
        new = new.replace("bhEff_SetBaseColor(op, -1)", "bhEff_SetBaseColor(op, UINT32_MAX)")
        new = new.replace("bhSetEffParticleMk2(", "recvx_raw_bhSetEffParticleMk2(")
        new = new.replace("&owp->mlwP->owP[op->lkono].mtx", "recvx_actor_model_joint_matrix(owp->mlwP,op->lkono)")
        if name == "bhEff_E00_BloodBurst":
            new = new.replace("pp = (BH_PWORK*)op->lkwkp;", "recvx_actor_blood_burst_validate(op);\n    pp = (BH_PWORK*)op->lkwkp;")
        else:
            new = new.replace("UV_WORK* uvp;", "UV_WORK* uvp;\n    recvx_actor_blood_sprite_validate(op);")
        record(name, old, new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/effsub2.c", complete=True,
            caller="shared512 ascending Effect -> ID297/296", owner="same O_WRK generation, original enemy joint and original BloodCol")
    old = function(en01, "bhEne01_CollCheckWall")
    needle = "*(ATR_WORK**)(epw->exp0 + 0x70)"
    if old.count(needle) != 1:
        raise ValueError("Zombie line collision pointer drift")
    new = old.replace(needle, "(*recvx_actor_zombie_line_slot(epw))")
    new = new.replace("bhEne01_CollCheckWall(", "recvx_raw_bhEne01_CollCheckWall(", 1)
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define lcmat (&recvx_actor_source_active->local_matrix)")
    record("bhEne01_CollCheckWall", old, new)
    parts.append("#undef EXP0_I\n#undef lcmat")
    old = function(en01, "bhEne01_EnemyHitChk")
    record("bhEne01_EnemyHitChk", old, old)
    parts.append("#define EP_EXP0_I(o) (*(int*)(ep->exp0+(o)))\n"
                 "#define EPW_EXP1_UC(o) (*(unsigned char*)((char*)epw->exp1+(o)))")
    old = function(en01, "bhEne01_CollCheckPush")
    new = old.replace("bhEne01_CollCheckPush(", "recvx_raw_bhEne01_CollCheckPush(", 1)
    new = new.replace("NJM_DEG_ANG(180.0f)", "32768")
    record("bhEne01_CollCheckPush", old, new)
    parts.append("#undef EP_EXP0_I\n#undef EPW_EXP1_UC")
    line = source("src/ps2/veronica/prog/hitchkl.c")
    parts.append("static NJS_PLANE PLANE;")
    for name in ("bhCollisionCheckLine", "bhCollisionCheckLineMain", "bhCollisionCheckL2PL",
                 "bhInOutCheck", "bhCollisionCheckL2XZPL", "bhCollisionCheckL2XYPL", "bhCollisionCheckL2YZPL"):
        old = extract(line, name)
        parts.append(old[:old.index("{")].strip() + ";")
    for name in ("bhCollisionCheckLine2", "bhGetHitCollisionNormal"):
        old = extract(line, name)
        record(name, old, old.replace(name + "(", "recvx_raw_" + name + "(", 1))
        receipts[-1].update({"generated_symbol": "recvx_raw_" + name, "complete": True})
    for name in ("bhCollisionCheckLine", "bhCollisionCheckLineMain", "bhCollisionCheckL2PL",
                 "bhInOutCheck", "bhCollisionCheckL2XZPL", "bhCollisionCheckL2XYPL", "bhCollisionCheckL2YZPL"):
        old = extract(line, name)
        new = old.replace("bhCollisionCheckLine(", "recvx_raw_bhCollisionCheckLine(", 1) if name == "bhCollisionCheckLine" else old
        record(name, old, new)
        if name == "bhCollisionCheckLine":
            receipts[-1].update({"generated_symbol": "recvx_raw_bhCollisionCheckLine", "complete": True})
    math_source = source("src/ps2/veronica/prog/ps2_NaColi.c")
    for name in ("njDistanceP2P", "njDistanceP2L", "njDistanceP2PL", "njDistanceL2L",
                 "njDistanceL2PL", "njGetPlaneNormal", "njIsParalellL2L", "njIsParalellL2PL",
                 "njCollisionCheckSS", "njCollisionCheckSC", "njCollisionCheckCC",
                 "njCheckPlane4AndLine", "njCollisionCheckBC"):
        old = extract(math_source, name)
        new = re.sub(r"\b(Float|Int|Bool)\b",
            lambda m: "float" if m[0] == "Float" else "int", old)
        record(name, old, new)
        # The only permitted difference is the PS2 typedef spelling; assert it
        # structurally rather than claiming completeness for free.
        if same_modulo_types(old, new):
            receipts[-1].update({"complete": True, "classification": "complete-source-typedef-only"})
    # Full shared segment/water query, using the same room/dynamic floor
    # records as the other original collision consumers. No nearest-hit sort.
    old = extract(source("src/ps2/veronica/prog/hitchk.c"), "bhCheckL2Water")
    replacements = [
        ("bhCheckL2Water(", "recvx_raw_bhCheckL2Water("),
        ("rom->flr_n + sys->mflr_n", "rom->flr_n + (int)sys->mflr_n"),
        ("            pl.px = fp->px;",
         "            recvx_actor_water_floor(fp);\n            pl.px = fp->px;")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("Water query replacement drift: " + before)
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != old: raise ValueError("Water complete-body inverse drift")
    record("bhCheckL2Water", old, new)
    receipts[-1].update({"complete": True,
        "source_file": "src/ps2/veronica/prog/hitchk.c",
        "generated_symbol": "recvx_raw_bhCheckL2Water", "replacements": replacements,
        "inverse_matches_source": True,
        "owner": "existing room source floors then SYS dynamic floors; caller output written only on first source hit"})
    old = extract(source("src/ps2/veronica/prog/njplus.c"), "npCollisionCheckCC")
    record("npCollisionCheckCC", old, old)
    # Full non-N sound visibility scan. Keep its source filter/cases distinct
    # from bhCheckC2WallN; only actual consumed wall operands are admitted.
    old = extract(source("src/ps2/veronica/prog/pwksub.c"), "bhCheckC2Wall")
    sound_replacements = [
        ("    float* psp;      \n", ""),
        ("    wal_n = rom->wal_n + sys->mwal_n;", "    recvx_actor_sound_wall_owner();\n    wal_n = rom->wal_n + sys->mwal_n;"),
        ("            px = hp->px;", "            recvx_actor_sound_wall_record(hp);\n            px = hp->px;")]
    new = old
    for before, after in sound_replacements:
        if new.count(before) != 1:raise ValueError("Sound wall operand drift: " + before)
        new = new.replace(before, after, 1)
    record("bhCheckC2Wall", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/pwksub.c",
        "generated_symbol":"bhCheckC2Wall","classification":"complete-source-production-wired",
        "sound_replacements":sound_replacements,"caller":"task21 enemy manager -> CheckCollision4Sound",
        "owner":"same checked attached room static ATR and SYS dynamic_wall_storage,call-scoped read-only query"})
    old = extract(source("src/ps2/veronica/prog/sdfunc.c"), "CheckCollision4Sound")
    sound_replacements = [
        ("int CheckCollision4Sound(NJS_POINT3* pP2)", "int recvx_raw_CheckCollision4Sound(unsigned room_flags,const float camera[3],NJS_POINT3* pP2)"),
        ("rom->flg", "room_flags"), ("cam.wpx", "camera[0]"),
        ("cam.wpy", "camera[1]"), ("cam.wpz", "camera[2]"), ("0.1;", "0.1f;")]
    new = old
    for before, after in sound_replacements:
        if new.count(before) != 1:raise ValueError("Sound visibility operand drift: " + before)
        new = new.replace(before, after, 1)
    record("CheckCollision4Sound", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/sdfunc.c",
        "generated_symbol":"recvx_raw_CheckCollision4Sound","classification":"complete-source-production-wired",
        "sound_replacements":sound_replacements,"caller":"task21 sorted enemy request before duplicate/slot",
        "owner":"room flags and world camera from generation-checked current Monitor room;actual wall query"})
    # Exact source capsule visibility scan and caller. No entity-position
    # approximation: the production graph retains original watr/link work.
    for name in ("bhCheckC2WallN", "bhSearchNearEnemyB"):
        old = extract(source("src/ps2/veronica/prog/pwksub.c"), name)
        record(name, old, old)
    old = function(en01, "bhEne01_FastCheck")
    record("bhEne01_FastCheck", old, old)
    # Keep source child dispatch and allocation together. Flying-cap DG00
    # consumes the existing model owner; detached limbs/head and cap DG01
    # still require separate pointer/work or source-recovery evidence.
    # These children allocate their own 32/112-byte work, never ID1 work.
    child = source("src/ps2/veronica/prog/en01sub.c")
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n"
                 "#define EP_EXP0_I(o) (*(int*)(ep->exp0+(o)))\n"
                 "#define EP_EXP0_F(o) (*(float*)(ep->exp0+(o)))")
    for family in ("Arm", "Leg", "Head", "Cap", "Parent"):
        stem = "bhEne01" + family
        for suffix in ("Init", "Move"):
            parts.append(f"void {stem}_{suffix}(BH_PWORK*);")
        if family != "Parent":
            parts.append(f"void {stem}_MV00(void);\nvoid {stem}_Damage(BH_PWORK*);")
        table = re.search(r"^void \(\*" + stem + r"_Mode0\[\d+\]\)\(BH_PWORK\*\)\s*=\s*\{.*?\};", child, re.M | re.S)
        if not table:
            raise ValueError(stem + " dispatch table drift")
        parts.append(table[0])
        if family == "Cap":
            parts.append("void bhEne01Cap_DG00(BH_PWORK*);\nvoid bhEne01Cap_DG01(BH_PWORK*);")
            table = re.search(r"^void \(\*bhEne01Cap_DamageMode\[2\]\)\(BH_PWORK\*\)\s*=\s*\{.*?\};", child, re.M | re.S)
            if not table: raise ValueError("Cap damage dispatch table drift")
            parts.append(table[0])
        old = function(child, stem)
        record(stem, old, old.replace(stem + "(", "recvx_raw_" + stem + "(", 1))
        for suffix in ("Init", "Move") + (() if family == "Parent" else ("MV00",)):
            name = stem + "_" + suffix
            old = function(child, name)
            new = old.replace("bhEne_CallocWork(", "recvx_actor_child_allocate(epw, ")
            if family == "Parent" and suffix == "Move":
                # Original old-style no-argument definition is stored in a
                # one-argument table. Make its unused argument explicit.
                new = new.replace(name + "()", name + "(BH_PWORK *unused)")
            record(name, old, new)
    for name in ("bhEne01Cap_Damage", "bhEne01Cap_DG00"):
        old = function(child, name)
        new = old.replace(name + "(", "recvx_raw_" + name + "(", 1) if name.endswith("_Damage") else old
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01sub.c",
            "generated_symbol": "recvx_raw_" + name if name.endswith("_Damage") else name,
            "caller": "bhControlEnemy -> bhEne01Cap -> bhEne01Cap_Damage",
            "owner": "same linked child BH_PWORK/model O_WORK; checked room/slot generations",
            "remaining": "DG01 and wet-room splash remain required"})
    # Worm attachment (ID35) keeps the detached 112-byte child work and the
    # parent motion bank; the grab redirects lkwkp to the player and back.
    stem = "bhEne01Worm"
    parts.append("void bhEne01Worm_Init(BH_PWORK*);\nvoid bhEne01Worm_Move(BH_PWORK*);\n"
                 "void bhEne01Worm_MV00(BH_PWORK*);\nvoid bhEne01Worm_MV01(BH_PWORK*);\n"
                 "void bhEne01Worm_MV02(BH_PWORK*);\n"
                 "void recvx_raw_bhEne01_ExpWormEffect(BH_PWORK*);")
    for table_name in ("bhEne01Worm_Mode0", "bhEne01Worm_MoveMode"):
        table = re.search(r"^void \(\*" + table_name + r"\[\d+\]\)\(BH_PWORK\*\)\s*=\s*\{.*?\};", child, re.M | re.S)
        if not table: raise ValueError(stem + " dispatch table drift")
        parts.append(table[0])
    for name in (stem, stem + "_Init", stem + "_Move", stem + "_MV00", stem + "_MV01", stem + "_MV02"):
        old = function(child, name)
        new = old
        if name == stem:
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
        if name == stem + "_MV00":
            new = new.replace(name + "()", name + "(BH_PWORK *unused)")
            new = new.replace("{", "{\n    (void)unused;", 1)
        new = new.replace("PEXP0_F(72)", "recvx_actor_worm_player_expansion()->spx")
        new = new.replace("PEXP0_F(80)", "recvx_actor_worm_player_expansion()->spz")
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        new = re.sub(r"(epw|plp)->mnwP\[\1->mtn_no\]\.frm_num",
                     r"(int)recvx_actor_spider_motion(\1,(int)\1->mtn_no)->frm_num", new)
        new = new.replace("obj = epw->mlwP->objP;", "obj = recvx_actor_model_object(epw->mlwP,0);")
        new = new.replace("obj = plp->mlwP->objP;", "obj = recvx_actor_model_object(plp->mlwP,0);")
        new = new.replace("bhEne_CallocWork(", "recvx_actor_child_allocate(epw, ")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("bhEne01_ExpWormEffect(", "recvx_raw_bhEne01_ExpWormEffect(")
        new = new.replace("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)")
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01sub.c",
            "classification": "complete-source-production-wired",
            "caller": "bhControlEnemy -> zombie mdlver21/22 linked ID35 controller",
            "owner": "same linked BH_PWORK, 112-byte child work, parent motion bank, zombie/player link owners"})
    old = function(en01, "bhEne01_ExpWormEffect")
    new = old.replace("bhEne01_ExpWormEffect(", "recvx_raw_bhEne01_ExpWormEffect(", 1)
    new = new.replace("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)")
    texture = "eff[eno].tex_id = bhEne01_ChgTextID(p_epw, 7);"
    if new.count(texture) != 1:
        raise ValueError("Zombie worm burst texture writer drift")
    new = new.replace(texture, texture + "\n                recvx_actor_effect_texture_actor(eno, p_epw);")
    record("bhEne01_ExpWormEffect", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en01.c",
        "classification": "complete-source-production-wired",
        "caller": "bhEne01Worm_MV02 case3 -> shared source effect pass",
        "owner": "same SYS.ef template and shared effect pool, parent texture owner"})
    # Bomb/scope attachments share their parent's model, not the detached
    # limb expansion layout. Keep source initialization/control/effect order.
    table = re.search(r"^CPCL Ene01BomCapColTab\[3\]\s*=\s*\{.*?^\};", child, re.M | re.S)
    if not table: raise ValueError("Bomb capsule table drift")
    parts.append(table[0])
    for family in ("Bom", "Scope"):
        stem = "bhEne01" + family
        parts.append(f"void {stem}_Init(BH_PWORK*);\nvoid {stem}_Move(BH_PWORK*);")
        if family == "Scope": parts.append("void bhEne01Scope_Effect(BH_PWORK*);")
        table = re.search(r"^void \(\*" + stem + r"_Mode0\[2\]\)\(BH_PWORK\*\)\s*=\s*\{.*?\};", child, re.M | re.S)
        if not table: raise ValueError(stem + " dispatch table drift")
        parts.append(table[0])
        for name in (stem, stem + "_Init", stem + "_Move") + ((stem + "_Effect",) if family == "Scope" else ()):
            old = extract(child, name)
            replacements = []
            if name in (stem, "bhEne01Scope_Effect"):
                replacements.append(("void " + name + "(", "void recvx_raw_" + name + "("))
            if name == "bhEne01Bom_Move":
                replacements.append(("bhSetExplosion(&pos2);", "recvx_actor_source_explosion(&pos2);"))
            if name == "bhEne01Scope_Move":
                replacements.append((name + "()", name + "(BH_PWORK *unused)"))
            if name == "bhEne01Scope_Effect":
                replacements.extend([
                    ("if ((eno != -1) || (eno < 512))", 'if (eno < 0 || eno >= 512) recvx_actor_source_require("zombie.scope.effect-allocation");\n        if (eno >= 0 && eno < 512)'),
                    ("eff[eno].exp0 = (unsigned char*)ep;", "eff[eno].exp0 = (unsigned char*)ep;\n            recvx_actor_effect_link_actor(eno, ep);")])
            new = old
            for before, after in replacements:
                if new.count(before) != 1: raise ValueError(name + " replacement drift")
                new = new.replace(before, after, 1)
            inverse = new
            for before, after in reversed(replacements): inverse = inverse.replace(after, before, 1)
            if inverse != old: raise ValueError(name + " inverse drift")
            record(name, old, new)
            receipts[-1].update({"complete": name != "bhEne01Scope_Move",
                "source_file": "src/ps2/veronica/prog/en01sub.c", "replacements": replacements,
                "inverse_matches_source": True,
                "classification": "upstream-empty-not-counted" if name == "bhEne01Scope_Move" else "complete-source-production-wired",
                "caller": "bhControlEnemy -> zombie model40/41 linked ID36/37 controllers",
                "owner": "same linked BH_PWORK/model, parent room/slot generations; shared explosion and effect owners"})
    old = extract(fire, "bhEff_Sub355")
    record("bhEff_Sub355", old, old)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub4.c",
        "classification": "complete-source-production-wired",
        "caller": "bhEne01Scope_Effect -> shared source effect pass",
        "owner": "same O_WRK pool with generation-stamped parent; existing 3D transparent sprite consumer"})
    old = function(collision.replace("ATR_WORK* bhCheckWallRefAngle", "int bhCheckWallRefAngle"), "bhCheckWallRefAngle").replace("int bhCheckWallRefAngle", "ATR_WORK* bhCheckWallRefAngle", 1)
    new = old.replace("bhCheckWallRefAngle(", "recvx_raw_bhCheckWallRefAngle(", 1)
    new = new.replace("rom->wal_n + sys->mwal_n", "rom->wal_n + (int)sys->mwal_n")
    new = new.replace("bhCheckBox(", "recvx_actor_collision_box(")
    # The source triangle and slope switches cover IDs 0..3. The facade
    # rejects other IDs before entry, so all px/pz/py reads are assigned.
    parts.append("#pragma warning(push)\n#pragma warning(disable:4701)")
    inverse = new.replace("recvx_raw_bhCheckWallRefAngle(", "bhCheckWallRefAngle(", 1)
    inverse = inverse.replace("rom->wal_n + (int)sys->mwal_n", "rom->wal_n + sys->mwal_n")
    inverse = inverse.replace("recvx_actor_collision_box(", "bhCheckBox(")
    if inverse != old: raise ValueError("Wall reflection inverse drift")
    record("bhCheckWallRefAngle", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/hitchk.c",
        "generated_symbol": "recvx_raw_bhCheckWallRefAngle", "inverse_matches_source": True,
        "caller": "bhEne01Cap_DG00 -> checked wall reflection facade",
        "owner": "same source room/dynamic ATR records and caller position/angle",
        "accounting": "already in frozen B730 via weapon family; no new B"})
    parts.append("#pragma warning(pop)")
    for name in ("bhEne01Parent_NearestCheck", "bhEne01Parent_NoKaidanCheck"):
        old = function(child, name)
        record(name, old, old)
    parts.append("#undef EXP0_I\n#undef EP_EXP0_I\n#undef EP_EXP0_F")
    for filename, name in (("effect.c", "bhSetShadow"), ("njplus.c", "npSetAllMatColor"), ("hitchk.c", "bhClrUseKaidanFlag")):
        old = function(source("src/ps2/veronica/prog/" + filename), name)
        # Bounded service wrappers validate borrowed ranges before source entry.
        new = old.replace(name + "(", "recvx_raw_" + name + "(", 1)
        if name == "npSetAllMatColor":
            new = re.sub(r"\bplp\b", "polygon_cursor", new)
        if name == "bhSetShadow":
            if old.count("!(opp->flg & 0x3)") != 1:
                raise ValueError("Shadow allocation scan drift")
            new = new.replace("!(opp->flg & 0x3)", "recvx_actor_effect_claim(opp)")
            replacements = (("bhSetShadow(", "recvx_raw_bhSetShadow("),
                            ("!(opp->flg & 0x3)", "recvx_actor_effect_claim(opp)"))
            record(name, old, new, replacements=replacements)
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/effect.c",
                                generated_symbol="recvx_raw_bhSetShadow",
                                classification="complete-source-production-wired",
                                caller="Enemy initialization and shadow setup via bhSetShadow",
                                owner="Shared O_WRK effect pool and live parent actor slot generation")
        else:
            record(name, old, new)
    for filename, name in (("pwksub.c", "bhSetFloorNum"), ("zonzon1.c", "bhEne_InitDamage")):
        old = function(source("src/ps2/veronica/prog/" + filename), name)
        if name == "bhSetFloorNum":
            new = old.replace("void bhSetFloorNum(BH_PWORK* pp)",
                "void recvx_raw_bhSetFloorNum(BH_PWORK* pp, const float ground[31])", 1)
            new = new.replace("rom->grand", "ground")
            if new == old: raise ValueError("Floor explicit-ground source drift")
            record(name, old, new)
            receipts[-1].update({"generated_symbol":"recvx_raw_bhSetFloorNum",
                "replacements":[["void bhSetFloorNum(BH_PWORK* pp)",
                    "void recvx_raw_bhSetFloorNum(BH_PWORK* pp, const float ground[31])"],
                    ["rom->grand", "ground"]],
                "complete":True,
                "owner":"same original floor body, explicit ground; scoped source-name wrapper retains all original actor callers"})
        else:
            record(name, old, old)
    old = function(source("src/ps2/veronica/prog/pwksub.c"), "bhCalcLinkModel")
    replacements = [("void bhCalcLinkModel(", "void recvx_raw_bhCalcLinkModel("),
        ("unsigned int flg;", "uintptr_t flg;"),
        ("flg = (unsigned int)pp & ~0x80000000;", "flg = (uintptr_t)pp;")]
    for operand in ("ep->lkwkp", "ep", "op->lkwkp", "op"):
        replacements.append(("((unsigned int)" + operand + " & ~0x80000000)", "((uintptr_t)" + operand + ")"))
    replacements += [
        ("            bhCalcModel(ep);", "            recvx_actor_link_enemy_owner(ep);\n            bhCalcModel(ep);"),
        ("            njSetMatrix(op->mtx,", "            recvx_actor_link_effect_owner(op);\n            njSetMatrix(op->mtx,")]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Link model consumption seam drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Link model prefix inverse drift")
    record("bhCalcLinkModel", old, new)
    receipts[-1].update({"generated_symbol": "recvx_raw_bhCalcLinkModel", "complete": True,
        "source_file": "src/ps2/veronica/prog/pwksub.c", "replacements": replacements,
        "inverse_matches_source": True,
        "caller": "original enemy/event bhCalcLinkModel -> staged_link_service -> source scan",
        "owner": "same enemy/object/item/effect work; generation checks at original consumption, no whole-scan preflight"})
    event_source = source("src/ps2/veronica/prog/event.c")
    old = extract(event_source, "bhMotionPauseSet")
    replacements = [("bhMotionPauseSet()", "recvx_raw_bhMotionPauseSet(void)"),
        ("((BH_PWORK*)bhCetask->work->exp1)->mode3", "recvx_actor_motion_pause_child(bhCetask->work)->mode3")]
    new = old
    for before, after in replacements: new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Motion pause inverse drift")
    record("bhMotionPauseSet", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/event.c",
        "classification": "complete-source-production-wired",
        "caller": "Event opcode0x2b ID1 -> same room graph parent and primary child",
        "replacements": replacements, "inverse_matches_source": True,
        "owner": "live BH_PWORK mode3; parent write precedes checked exp1 child write"})
    for name in ("bhEneLifeSetM", "bhEnemyHpUp"):
        old = extract(event_source, name)
        record(name, old, old.replace(name + "()", "recvx_raw_" + name + "(void)", 1))
    old = extract(event_source, "bhSvW")
    # Keep the original enemy cases together. Player HP/stage timer remain
    # with Event's existing owners and never enter this actor-only adapter.
    new = old.replace("bhSvW()", "recvx_raw_enemy_saved_hp(void)", 1)
    first, enemy_cases = new.index("    case 5:"), new.index("    case 11:")
    record("bhSvW/enemy-cases11-15", old, new[:first] + new[enemy_cases:])
    event = function(source("src/ps2/veronica/prog/event.c"), "Common_controll")
    old = block(event, 33)
    sample = old[old.index("            ian_w[0x0]"):old.index("            if (bhCetask->model_cno")]
    sample = sample.replace("bhCetask->ian", "points").replace("bhCetask->cnt3", "total").replace("bhCetask->cnt2", "count")
    sample = sample.replace("njOverhauserSpline(ian_w[0],ans,0,", "recvx_room_overhauser_spline(ian_w[0],ans,")
    record("Common_controll/case33/sample", old,
           "void recvx_source_event_spline(const float points[4][3], int count, int total, float ans[3]) {\n"
           "    float ian_w[4][3];\n" + sample + "}\n")
    def common_child_operands(body, selector):
        before = "((BH_PWORK *)bhCetask->work->exp1)"
        after = "recvx_actor_common_child(bhCetask->work)"
        expected = {24: 31, 25: 11, 34: 31}[selector]
        if body.count(before) != expected:
            raise ValueError("Common child operand drift: " + str(selector))
        adapted = body.replace(before, after)
        if adapted.replace(after, before) != body:
            raise ValueError("Common child operand inverse drift: " + str(selector))
        return adapted

    for selector in (24, 25):
        old = block(event, selector)
        old_checked = old.replace("bhSetMotion(bhCetask->work,", "recvx_actor_source_set_motion(bhCetask->work,")
        old_checked = common_child_operands(old_checked, selector)
        # The host admits controls0..3 for Common24 and control1 for Common25.
        # Keep the service table and check child identity at each authored
        # exp1 operand so prior scalar writes survive a missing child.
        checked = re.sub(r"switch\s*\(\*bhScePtr\)\s*\{",
                         "switch(*bhScePtr) {\n                default: return;", old_checked)
        record(f"Common_controll/case{selector}", old,
               "void recvx_raw_actor_common" + str(selector) + "(void) {\n    switch(*bhScePtr) {\n" + checked + "    }\n}")
    old = block(event, 34)
    checked = old.replace("bhSetMotion(bhCetask->work,", "recvx_actor_source_set_motion(bhCetask->work,")
    checked = common_child_operands(checked, 34)
    checked = re.sub(r"switch\s*\(\*bhScePtr\)\s*\{",
        "switch(*bhScePtr) {\n                default: recvx_actor_source_invalid(\"Common34 selector\");", checked)
    checked = checked.replace("*(unsigned short *)bhScePtr << 0x10", "(int)((unsigned int)*(unsigned short *)bhScePtr << 0x10)")
    record("Common_controll/case34", old,
        "void recvx_raw_actor_common34(void) {\n    switch(*bhScePtr) {\n" + checked + "    }\n}\n")
    motion = source("src/ps2/veronica/prog/Motion.c")
    parts.append('''#include "versions/ps2/runtime/player_control.h"
#include <math.h>
static const char NormalTbl[64] = {
0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,
48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63};
static const NJS_MKEY_A_MOD NullMka = {{0,0,0}};
static int mka_ang[3];
static void SetMtnSlow(BH_PWORK*, char*, int);
static void SetMtnNormal(BH_PWORK*, char*, int);
static void SetMtnFast(BH_PWORK*, char*, int);
static void SetMtnSlowHokan(BH_PWORK*, char*, int, float);
static void SetMtnNormalHokan(BH_PWORK*, char*, int, float);
static void SetMtnFastHokan(BH_PWORK*, char*, int, float);
void AngZyxToYzx(int*, int*);
void AngYzxToZyx(int*, int*);
''')
    for name in ("bhSetMotion", "SetMtnSlow", "SetMtnNormal", "SetMtnFast", "SetMtnFastHokan",
                 "SetMtnSlowHokan", "SetMtnNormalHokan", "AngZyxToYzx", "AngYzxToZyx"):
        old = function(motion, name)
        new = old
        if name.startswith("SetMtn"):
            # Keep source traversal/interpolation and all channels. Native tail
            # poses do not become geometry, joints, matrices or render nodes.
            for a, b in (("O_WORK* owP;", "unsigned work_flags;"),
                         ("owP = &ewP->mlwP->owP[*datP];", "work_flags = recvx_actor_motion_flags(ewP, *datP, mode);"),
                         ("owP->flg", "work_flags"),
                         ("ewP->mlwP->objP[*datP].pos", "recvx_actor_motion_position(ewP, *datP, mode)"),
                         ("ewP->mlwP->objP[*datP].ang", "recvx_actor_motion_angles(ewP, *datP, mode)")):
                if a not in new:
                    raise ValueError(name + " motion destination anchor drift: " + a)
                new = new.replace(a, b)
        record(name, old, new)
        if name.startswith("SetMtn"):
            receipts[-1]["native_completion"] = "All authored channels sampled; non-remapped full-actor tracks beyond geometry persist as non-rendering poses. Model count/tree and existing geometry fields remain authoritative."
    # Complete ID4 initializer and motion dependency family. The controller
    # remains unbound until its coherent first-frame services exist.
    # Alfred entry/event family. EXP0+0 is a native sidecar pointer; history
    # keeps its original four-byte offset and 104-byte scalar extent.
    alfred = source("src/ps2/veronica/prog/en16.c")
    names = ("bhEne16", "bhEne16_Init", "bhEne16_Brain", "bhEne16_BR00",
             "bhEne16_Move", "bhEne16_MV00", "bhEne16_MV01")
    for name in names:
        prototype = extract(alfred, name).split("{", 1)[0].strip()
        if name == "bhEne16": prototype = prototype.replace(name, "recvx_raw_" + name)
        parts.append(prototype + ";")
    parts.append("void bhEne16_MV02(BH_PWORK *epw);")
    for table in re.finditer(r"^void\(\*bhEne16_\w+\[\d+\]\)\(BH_PWORK\*\) =\s*\{.*?^\};", alfred, re.M | re.S):
        parts.append(table[0])
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n"
                 "#define EXP0_P(i) (*(NJS_POINT3*)(epw->exp0+4+(i)*12))")
    for name in names:
        old = extract(alfred, name)
        new = old.replace("void bhEne16(", "void recvx_raw_bhEne16(")
        new = new.replace("bhEne_CallocWork(104, 8)", "recvx_actor_alfred_allocate(epw)")
        new = new.replace("EXP0_I(0) = (int)&eff[eff_id];", "recvx_actor_alfred_effect_bind(epw, eff_id);")
        new = new.replace("((char*)EXP0_I(0))[0xC]", "recvx_actor_alfred_effect(epw)->mode0")
        new = new.replace("(O_WRK*)((char*)EXP0_I(0))", "recvx_actor_alfred_effect(epw)")
        new = new.replace("EXP0_I(0)", "recvx_actor_alfred_effect(epw)")
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en16.c",
            "classification": "complete-source-production-wired",
            "caller": "bhControlEnemy ID16 -> native admission -> original entry/idle/event family",
            "owner": "live BH_PWORK plus 104-byte scalar/history and native generation-stamped effect sidecar",
            "remaining": "MV02 shooting pointer-base boundary remains explicit REQUIRED"})
    parts.append("#undef EXP0_I\n#undef EXP0_P")
    old = extract(source("src/ps2/veronica/prog/hitchk.c"), "bhCheckFloorEnemy")
    record("bhCheckFloorEnemy", old, old)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/hitchk.c",
        "classification": "complete-source-production-wired", "caller": "bhEne16_BR00",
        "owner": "same room and dynamic floor ATR arrays"})
    old = extract(source("src/ps2/veronica/prog/effsub2.c"), "bhEff_E16_LaserSight")
    record("bhEff_E16_LaserSight", old, old.replace(
        "(void*)bhEff_E16_LaserSightDraw", "recvx_actor_alfred_draw_callback"))
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub2.c",
        "classification": "complete-source-production-wired",
        "caller": "bhEne16_Init and shared source effect pass",
        "owner": "same shared O_WRK pool and generation-stamped parent",
        "remaining": "shooting MV02 pointer-base boundary remains separate; visible laser consumes original draw body"})

    # Laser gameplay writes execute once in the Effect task. Drawing records
    # source primitives into a bounded per-effect derived cache; presentation
    # reads that cache without repeating collision/history mutation.
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_P(i) (*(NJS_POINT3*)(epw->exp0+4+(i)*12))")
    for name in ("bhEne16_GetEffNum", "bhEne16_GetEffPos", "bhEne16_AddEffPos"):
        old = extract(alfred, name)
        record(name, old, old)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/en16.c",
            "classification": "complete-source-production-wired",
            "caller": "bhEff_E16_LaserSightDraw", "owner": "same checked 104-byte Alfred scalar/history"})
    parts.append("#undef EXP0_I\n#undef EXP0_P")
    old = extract(source("src/ps2/veronica/prog/effsub2.c"), "bhEff_E16_LaserSightDraw")
    replacements = [
        ("bhEff_E16_LaserSightDraw(", "recvx_raw_bhEff_E16_LaserSightDraw("),
        ("char atr[192];", "RecvxActorLaserRenderState atr;"),
        ("NJS_POINT4", "RecvxActorLaserPoint4"),
        ("njGetSystemAttr((NJS_SYS_ATTR*)&atr)", "recvx_actor_laser_state_get(&atr)"),
        ("njSetSystemAttr((NJS_SYS_ATTR*)&atr)", "recvx_actor_laser_state_set(&atr)"),
        ("njColorBlendingMode(", "recvx_actor_laser_blend("),
        ("njFogDisable()", "recvx_actor_laser_fog(0)"),
        ("njFogEnable()", "recvx_actor_laser_fog(1)"),
        ("njDrawLine3DEx(", "recvx_actor_laser_line("),
        ("njDrawPolygon3D(", "recvx_actor_laser_polygon("),
        ("njCalcPoint4(", "recvx_actor_laser_point4("),
        ("njCalcVector(cam.mtx,", "njCalcVector(&cam.mtx,"),
        ("njSetMatrix(NULL, cam.mtx)", "njSetMatrix(NULL, &cam.mtx)"),
        ("njCos(182.04445f * ((360 * i) / 16))", "njCos((int)(182.04445f * ((360 * i) / 16)))"),
        ("njSin(182.04445f * ((360 * i) / 16))", "njSin((int)(182.04445f * ((360 * i) / 16)))"),
        ("255.0f * rate[i + 0]", "(unsigned char)(255.0f * rate[i + 0])"),
        ("255.0f * rate[i + 1]", "(unsigned char)(255.0f * rate[i + 1])"),
        ("255.0f * rate[i]", "(unsigned char)(255.0f * rate[i])"),
        ("255.0f * rate[0]", "(unsigned char)(255.0f * rate[0])"),
    ]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Alfred laser draw replacement drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Alfred laser draw inverse drift")
    parts.append("#define cam (recvx_actor_source_active->effect_camera)")
    record("bhEff_E16_LaserSightDraw", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub2.c",
        "generated_symbol": "recvx_raw_bhEff_E16_LaserSightDraw", "replacements": replacements,
        "inverse_matches_source": True, "classification": "complete-source-production-wired",
        "caller": "Effect task after original ef_fnc queue", "owner": "same O_WRK, Alfred history and bounded primitive cache"})
    parts.append("#undef cam")

    en04 = source("src/ps2/veronica/prog/en04.c")
    en04_types = source("include/ps2/veronica/prog/en04.h")
    for name in ("EN04_ATB", "EN04_MTBL"):
        declaration = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", en04_types, re.S)
        if not declaration:
            raise ValueError(name + " Cerberus type drift")
        layouts.append(declaration[0].replace("u_int", "unsigned int"))
    for name in ("En04SdwTab", "Ene04CapColTab", "en04_hp_tbl", "en04_flipTree", "en04_tree",
                 "en04_mtn_tbl", "en04_mtn_tbl2", "CombWepTbl", "CombJointTbl", "En04_WpnDamageTbl",
                 "en04prt_blood_tbl", "En04_PlyMtn_OffsetTbl"):
        table = re.search(r"^(?:static )?(?:const )?\w+ " + name + r"\[[^;=]+\s*=\s*\{.*?\};", en04, re.M | re.S)
        if not table:
            raise ValueError(name + " Cerberus initializer table drift")
        # The original files use translation-unit-local combination tables.
        # Preserve that separation in this generated combined translation unit.
        new = re.sub(r"\b" + name + r"\b", "recvx_en04_" + name, table[0]) if name.startswith("Comb") else table[0]
        record("en04/" + name, table[0], new)
    parts.append('int recvx_hunter_motion_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_spider_motion_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_giant_spider_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_giant_spider_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_spider_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_tyrant_motion_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_anatomist_motion_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_adult_albinoid_remap(const void *,const char **,size_t *);')
    parts.append('static int recvx_steve_remap(const void *,const char **,size_t *);')
    parts.append('static int recvx_steve_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('static int recvx_alexia_remap(const void *,const char **,size_t *);')
    parts.append('static int recvx_final_remap(const void *,const char **,size_t *);')
    parts.append('static int recvx_final_damage_tables(unsigned,COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('static int recvx_alexia_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_tentacle_motion_remap(const void *,const char **,size_t *);')
    parts.append('int recvx_nosferatu_motion_remap(const void *,const char **,size_t *);')
    parts.append('''int recvx_actor_motion_remap(const void *table, const char **bytes, size_t *size)
{
    if (table == en01_flipTree) { *bytes=en01_flipTree; *size=sizeof(en01_flipTree); }
    else if (table == en01_flipTree2) { *bytes=en01_flipTree2; *size=sizeof(en01_flipTree2); }
    else if (table == en04_flipTree) { *bytes=en04_flipTree; *size=sizeof(en04_flipTree); }
    else if (!recvx_hunter_motion_remap(table,bytes,size)) return 0;
    else if (!recvx_spider_motion_remap(table,bytes,size)) return 0;
    else if (!recvx_giant_spider_remap(table,bytes,size)) return 0;
    else if (!recvx_tyrant_motion_remap(table,bytes,size)) return 0;
    else if (!recvx_anatomist_motion_remap(table,bytes,size)) return 0;
    else if (!recvx_adult_albinoid_remap(table,bytes,size)) return 0;
    else if (!recvx_steve_remap(table,bytes,size)) return 0;
    else if (!recvx_final_remap(table,bytes,size)) return 0;
    else if (!recvx_alexia_remap(table,bytes,size)) return 0;
    else if (!recvx_tentacle_motion_remap(table,bytes,size)) return 0;
    else if (!recvx_nosferatu_motion_remap(table,bytes,size)) return 0;
    else return recvx_player_motion_remap(table, bytes, size);
    return 0;
}''')
    parts.append('int recvx_nosferatu_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_tyrant_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_anatomist_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_adult_albinoid_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_tentacle_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_hunter_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_worm_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('int recvx_bandersnatch_damage_tables(COMBWEP_WORK **,size_t *,COMBJOINT_WORK **,size_t *);')
    parts.append('''int recvx_actor_damage_tables(unsigned id, COMBWEP_WORK **weapons,
    size_t *weapon_count, COMBJOINT_WORK **joints, size_t *joint_count)
{
    if (id == 1) {
        *weapons = CombWepTbl; *weapon_count = sizeof(CombWepTbl) / sizeof(*CombWepTbl);
        *joints = CombJointTbl; *joint_count = sizeof(CombJointTbl) / sizeof(*CombJointTbl);
    } else if (id == 2) {
        return recvx_worm_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 14 || id == 18) {
        return recvx_final_damage_tables(id,weapons,weapon_count,joints,joint_count);
    } else if (id == 12) {
        return recvx_alexia_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 17) {
        return recvx_steve_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 3) {
        return recvx_spider_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 4) {
        *weapons = recvx_en04_CombWepTbl; *weapon_count = sizeof(recvx_en04_CombWepTbl) / sizeof(*recvx_en04_CombWepTbl);
        *joints = recvx_en04_CombJointTbl; *joint_count = sizeof(recvx_en04_CombJointTbl) / sizeof(*recvx_en04_CombJointTbl);
    } else if (id == 5) {
        return recvx_hunter_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 15) {
        return recvx_nosferatu_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 19) {
        return recvx_tyrant_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 26) {
        return recvx_anatomist_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 23) {
        return recvx_giant_spider_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 22) {
        return recvx_adult_albinoid_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 29) {
        return recvx_tentacle_damage_tables(weapons,weapon_count,joints,joint_count);
    } else if (id == 9) {
        return recvx_bandersnatch_damage_tables(weapons,weapon_count,joints,joint_count);
    } else return -2;
    return 0;
}
_Static_assert(sizeof(En04_WpnDamageTbl) / sizeof(*En04_WpnDamageTbl) == 22,
    "Cerberus damage-mode weapon admission");''')
    table = re.search(r"^BP_WORK en04_BldTbl\s*=\s*\{.*?\};", en04, re.M | re.S)
    if not table:
        raise ValueError("Cerberus blood-pool table drift")
    record("en04/en04_BldTbl", table[0], table[0])
    old = function(zonzon, "bhEne_HitCheckParts")
    record("bhEne_HitCheckParts", old, old)
    # Adopt the complete en04 controller family. Keep the original function
    # bodies/tables and route native pointers through checked sidecars.
    en04_names = re.findall(r"^(?:void|int|float|ATR_WORK\*)\s+(bhEne04\w*)\([^;\n]*\)\s*\{", en04, re.M)
    if "bhEne04_RotNeck" not in en04_names:
        en04_names.append("bhEne04_RotNeck")
    for name in en04_names:
        prototype = re.sub(r"//[^\n]*", "", extract(en04, name).split("{", 1)[0]).strip()
        if name == "bhEne04_DmmyBrain":
            prototype = "void bhEne04_DmmyBrain(BH_PWORK *unused)"
        parts.append(prototype + ";")
    # MV06 consumes Escape's state writes only. MV02 also consumes the result;
    # compute its direction only for the caller using the result.
    parts.append("static void recvx_en04_escape_update(BH_PWORK *epw, int res, int r, int *direction);")
    for table in re.finditer(r"^void \(\*bhEne04_\w+\[\d+\]\)\([^)]*\)\s*=\s*\{.*?\};", en04, re.M | re.S):
        parts.append(table[0])
    parts.append("#define en04_contact_flg (recvx_actor_source_active->cerberus_contact_flags)\n"
                 "#define en04_atari_flg (recvx_actor_source_active->cerberus_collision_flags)\n"
                 "#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n"
                 "#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n"
                 "#define EXP0_US(o) (*(unsigned short*)(epw->exp0+(o)))\n"
                 "#define EXP0_S(o) (*(short*)(epw->exp0+(o)))\n"
                 "#define EXP0_C(o) (*(char*)(epw->exp0+(o)))\n"
                 "#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n"
                 "#define EP_EXP0_I(o) (*(int*)(ep->exp0+(o)))\n"
                 "#define EXP1_I(o) (*(int*)(pl->exp1+(o)))\n"
                 "#define PEXP0_F(o) (*(float*)(pl->exp0+(o)))\n"
                 "#define lcmat (&recvx_actor_source_active->local_matrix)")
    old = function(en04, "bhEne04_Init")
    if old.count("bhEne_CallocWork(88, 8)") != 1:
        raise ValueError("Cerberus expansion allocation drift")
    new = old.replace("bhEne04_Init(", "recvx_raw_bhEne04_Init(", 1)
    new = new.replace("bhEne_CallocWork(88, 8)", "recvx_actor_cerberus_allocate(epw)")
    new = new.replace("rand()", "recvx_actor_source_rand()").replace("u_char* addr;", "unsigned char* addr;")
    if new.count("    EXP0_I(0x10) |= 0x21;") != 1:
        raise ValueError("Cerberus initialization clear drift")
    new = new.replace("    EXP0_I(0x10) |= 0x21;", "    recvx_actor_cerberus_clear_collision(epw);\n    EXP0_I(0x10) |= 0x21;")
    record("bhEne04_Init", old, new)
    for name in ("bhEne04_ChgMtn", "bhEne04_SePlay", "bhEne04_CheckMtnTbl", "bhEne04_SetMtn"):
        old = extract(en04, name)
        if name == "bhEne04_SePlay" and old.count("RequestEnemySe(") != 1:
            raise ValueError("Cerberus sound request drift")
        new = old.replace("RequestEnemySe(", "recvx_actor_request_enemy_sound(")
        if name == "bhEne04_SetMtn":
            if old.count("bhSetMotion(epw,") != 1:
                raise ValueError("Cerberus motion sample drift")
            new = new.replace("bhEne04_SetMtn(", "recvx_raw_bhEne04_SetMtn(", 1)
            new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        record(name, old, new)
    old = function(en04, "bhEne04_ChgDmgMode")
    record("bhEne04_ChgDmgMode", old, old)
    old = function(en04, "bhEne04_DamageAdd")
    new = old.replace("bhEne04_DamageAdd(", "recvx_raw_bhEne04_DamageAdd(", 1)
    # Preserve the actual fire/acid producers. Critical fragments originate
    # from the biting joint, without changing djnt_no for the damage controller.
    for needle, replacement in (
        ("    if (epw->hp >= 0)", "    const int recvx_critical = recvx_actor_headshot_test(epw);\n    if (epw->hp >= 0)"),
        ("        epw->hp -= epw->total_dam;", "        epw->hp -= epw->total_dam;\n        if (recvx_critical) epw->hp = -1;"),
        ("owP[epw->djnt_no]", "owP[recvx_critical ? 5 : epw->djnt_no]"),
        ("(wp_tbl->flg & 1) && (epw->comb_flg & 0x10)", "(((wp_tbl->flg & 1) && (epw->comb_flg & 0x10)) || (recvx_critical && epw->wpnr_no != 15))"),
    ):
        if new.count(needle) != 1:
            raise ValueError("Cerberus critical source drift: " + needle)
        new = new.replace(needle, replacement)
    record("bhEne04_DamageAdd", old, new)
    for name in ("bhEne04_CollCheckWall", "bhEne04_CollisionCheck", "bhEne04_PlayerLink", "bhEne04_SetCollision"):
        old = extract(en04, name)
        new = old
        if name == "bhEne04_CollCheckWall":
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
            replacements = {
                "EXP0_I(0x44) = (int)bhCollisionCheckLine": "(*recvx_actor_cerberus_collision_slot(epw, 0x44)) = bhCollisionCheckLine",
                "EXP0_I(0x3C) = (int)hp;": "(*recvx_actor_cerberus_collision_slot(epw, 0x3c)) = hp;",
            }
            for needle, replacement in replacements.items():
                if old.count(needle) != (2 if "0x3C" in needle else 1):
                    raise ValueError("Cerberus collision pointer drift: " + needle)
                new = new.replace(needle, replacement)
        record(name, old, new)
    adopted = {"bhEne04_Init", "bhEne04_ChgMtn", "bhEne04_SePlay", "bhEne04_CheckMtnTbl",
        "bhEne04_SetMtn", "bhEne04_ChgDmgMode", "bhEne04_DamageAdd", "bhEne04_CollCheckWall",
        "bhEne04_CollisionCheck", "bhEne04_PlayerLink", "bhEne04_SetCollision"}
    for name in en04_names:
        if name in adopted:
            continue
        old = extract(en04, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        # en01/en04 originally own separate static tables. Namespace every
        # en04 consumer with its declarations in the combined translation unit;
        # otherwise DmgChk silently binds en01's tables (18 rather than 19 joints).
        if name == "bhEne04_DmgChk" and old.count(
                "bhEne_CalcDamage(epw, CombWepTbl, CombJointTbl)") != 1:
            raise ValueError("Cerberus damage table caller drift")
        for table in ("CombWepTbl", "CombJointTbl"):
            new = re.sub(r"\b" + table + r"\b", "recvx_en04_" + table, new)
        if name in ("bhEne04_PlyDG00", "bhEne04_PlyDG01"):
            new = new.replace("= -0.785082;", "= (float)-0.785082;").replace("= -4.901211;", "= (float)-4.901211;")
        # A route miss leaves the output untouched. Seed only EN04's
        # local destination from the same target as direct pursuit.
        if name == "bhEne04_Brain":
            if old.count("NJS_POINT3 pos;") != 1 or old.count("bhCheckRoute(") != 2:
                raise ValueError("Cerberus route target drift")
            new = new.replace("NJS_POINT3 pos;", "NJS_POINT3 pos = {plp->px, plp->py, plp->pz};")
        if name == "bhEne04_MV02":
            # The turn latch changes phase without moving. Sample the same
            # signed turn as phase 2/3 for RunMotion, without advancing yaw.
            latch = "if (EXP0_I(0x10) & 0x1000) {"
            turn = "rot = ikou3(epw, (NJS_POINT3*)&EXP0_UC(0x24), 1280);"
            if old.count(latch) != 1 or old.count(turn) != 1 or old.count("switch (epw->mode3)") != 1:
                raise ValueError("Cerberus run turn drift")
            new = new.replace(latch, latch + "\n            " + turn)
            new = new.replace("switch (epw->mode3)",
                'if (epw->mode3 > 5) recvx_actor_source_invalid("en04.MV02 phase invalid");\n    switch (epw->mode3)')
            new = new.replace("int rot;", "int rot = 0;")
        if name in ("bhEne04_MV11", "bhEne04_DG01", "bhEne04_DG00"):
            # Retire this actor's occupancy after a successful paired release.
            # DG01 still reads the independent EXP0 stair direction below.
            release = "bhClrUseKaidanFlag(epw);"
            if old.count(release) != 1:
                raise ValueError("Cerberus stair release drift")
            new = new.replace(release, release + " epw->kdnp = NULL; epw->kdnidx = 0;")
        if name == "bhEne04_DG01":
            floor = "rom->grand[epw->flr_no + 2]"
            if old.count("epw->py == 0.0f") != 1 or old.count(floor) != 2:
                raise ValueError("Cerberus stair landing drift")
            new = new.replace("epw->py == 0.0f", "epw->py == " + floor)
            # MV11 adjusts body height on ascent and disables contact.
            # Restore both on the live recovery exit, not during the fall
            # or on the death branch. No later chase state restores them.
            recover = "EXP0_I(0x10) |= 0x2100000;"
            if old.count(recover) != 1:
                raise ValueError("Cerberus stair recovery drift")
            new = new.replace(recover, "epw->cah = 4.0f;\n            EXP0_I(0x10) |= 0x20;\n            " + recover)
        # The active RDX projection has 31 height entries with floor zero
        # at index two. Check each actual read, including jump and damage.
        for index in ("epw->flr_no + 2", "2 + epw->flr_no"):
            new = new.replace("rom->grand[" + index + "]",
                "rom->grand[recvx_actor_cerberus_index((unsigned)(epw->flr_no + 2),31)]")
        if name == "bhEne04_Escape":
            signature = "int bhEne04_Escape(BH_PWORK* epw, int res, int r)"
            result_expression = "return ((d_tmp != 0) ? ((d_tmp > 0) ? 1 : -1) : 0) + 1;"
            if old.count(signature) != 1 or old.count(result_expression) != 1:
                raise ValueError("Cerberus Escape update/result boundary drift")
            new = new.replace(signature,
                "static void recvx_en04_escape_update(BH_PWORK* epw, int res, int r, int *direction)")
            # Phase 0 selects wax before falling through. Keep that turn
            # in phase 1 even when the wall contact has not arrived yet.
            contact = "if (EXP0_I(0x3C) != 0)"
            if old.count(contact) != 1:
                raise ValueError("Cerberus escape phase drift")
            new = new.replace("int d_tmp;", "int d_tmp = 0;")
            contact_turn = "EXP0_I(0x48)++;\n            d_tmp = epw->wax;"
            if new.count(contact_turn) != 1:
                raise ValueError("Cerberus escape contact drift")
            new = new.replace(contact_turn, "EXP0_I(0x48)++;")
            new = new.replace(contact, "d_tmp = epw->wax;\n        " + contact)
            new = new.replace("    switch (EXP0_I(0x48))",
                '    if((unsigned)EXP0_I(0x48)>4u) recvx_actor_source_invalid("en04.Escape state invalid");\n    switch (EXP0_I(0x48))', 1)
            new = new.replace(result_expression, "if (direction) *direction = " + result_expression[7:])
            new += '''
int bhEne04_Escape(BH_PWORK *epw, int res, int r)
{
    int direction;
    recvx_en04_escape_update(epw, res, r, &direction);
    return direction;
}
'''
        if name == "bhEne04_MV06":
            call = "bhEne04_Escape(epw, 600, 256);"
            if old.count(call) != 1:
                raise ValueError("Cerberus MV06 discarded Escape result drift")
            new = new.replace(call, "recvx_en04_escape_update(epw, 600, 256, NULL);")
        if name in ("bhEne04", "bhEne04_MainLoop"):
            new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
        if name == "bhEne04_DmmyBrain":
            new = new.replace("bhEne04_DmmyBrain(void)", "bhEne04_DmmyBrain(BH_PWORK *unused)")
            new = new.replace("{", "{\n    (void)unused;", 1)
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        # Grab retirement writes four PS2 mode bytes; avoid a host int alias
        # through byte fields, as in the other adopted player transitions.
        if name == "bhEne04_PlyDG00" and old.count("*(int*)&pl->mode0 = 1;") != 1:
            raise ValueError("Cerberus player release mode-store drift")
        new = new.replace("*(int*)&pl->mode0 = 1;", "pl->mode0=1; pl->mode1=pl->mode2=pl->mode3=0;")
        new = new.replace("EXP0_I(0x40) = (int)hp;", "(*recvx_actor_cerberus_collision_slot(epw, 0x40)) = hp;")
        new = new.replace("*(unsigned char*)(EXP0_I(0x44) + 1)", "recvx_actor_cerberus_collision(epw,0x44)->type")
        for offset, field in (("20", "prm0"), ("21", "prm1"), ("22", "prm2")):
            new = new.replace("*(unsigned char*)((char*)EXP0_I(0x40) + 0x" + offset + ")",
                "recvx_actor_cerberus_collision(epw,0x40)->" + field)
        new = new.replace("(unsigned char*)EXP0_I(0x44)", "(*recvx_actor_cerberus_collision_slot(epw,0x44))")
        new = new.replace("EXP0_I(0x44)", "(*recvx_actor_cerberus_collision_slot(epw,0x44))")
        new = new.replace("EXP0_I(0x3C)", "(*recvx_actor_cerberus_collision_slot(epw,0x3c))")
        # Check at the actual dispatch read: Brain may change mode2 within
        # the same MainLoop, so entry-only bounds are insufficient.
        for table, bound in (("BrainMode2",12),("MoveMode2",13),("NageMode2",2),
                             ("DamageMode2",3),("DieMode2",1)):
            call = "bhEne04_" + table + "[epw->mode2](epw);"
            new = new.replace(call, 'if(epw->mode2>=' + str(bound) +
                ') recvx_actor_source_invalid("en04.' + table + ' index invalid");\n    ' + call)
        if name == "bhEne04_MVType00":
            new = new.replace("ang_tbl[hp->prm3]", "ang_tbl[recvx_actor_cerberus_wire_angle(hp->prm3)]")
        if name == "bhEne04_ShakeWire":
            new = new.replace("obwp->py += pos[obwp->ct0].y;",
                'if(obwp->ct0<0 || obwp->ct0>=10) recvx_actor_source_invalid("en04 wire tick invalid");\n        obwp->py += pos[obwp->ct0].y;')
        # PS2 variable shifts/indexes must stay bounded on x64. Valid source
        # inputs preserve the original bit arithmetic, including bit31.
        new = new.replace("1 << hp->prm3", "1u << recvx_actor_cerberus_index(hp->prm3,32)")
        new = new.replace("1 << fp->prm3", "1u << recvx_actor_cerberus_index(fp->prm3,32)")
        new = new.replace("1 << (hp2->prm3 + 16)", "1u << (recvx_actor_cerberus_index(hp2->prm3,16) + 16)")
        new = re.sub(r"kaidan_ang\[([^\]]+)\]", r"kaidan_ang[recvx_actor_cerberus_index(\1,4)]", new)
        if name == "bhEne04_AtariCheck2":
            new = new.replace("work[atr_num++] = fp;",
                'if(atr_num>=32) recvx_actor_source_invalid("en04 trigger scratch capacity invalid");\n            work[atr_num++] = fp;')
        # Object identity and count must be checked before original wire writes.
        new = new.replace("sys->obwp[hp->prm2]", "(*recvx_actor_cerberus_object(hp->prm2))")
        new = new.replace("&sys->obwp[i]", "recvx_actor_cerberus_objects() + i")
        if name == "bhEne04":
            # Do not form an object pointer for an empty scan. Negative
            # counts must still reach the owner validation.
            scan = "for (i = 4, op = recvx_actor_cerberus_objects() + i;"
            if new.count(scan) != 1:
                raise ValueError("Cerberus wire scan drift")
            new = new.replace(scan, "if ((unsigned)rom->obj_n > 5u)\n    " + scan)
        record(name, old, new)
    parts.append("#undef EXP0_I\n#undef EXP0_UC\n#undef EXP0_US\n#undef EXP0_S\n#undef EXP0_C\n#undef EXP0_F\n#undef EP_EXP0_I\n#undef EXP1_I\n#undef PEXP0_F\n#undef lcmat\n#undef en04_contact_flg\n#undef en04_atari_flg")
    # ID7 bats share one original eight-byte flock work through the source scan.
    parts.append("static void StartVibrationEx(int attribute,int pattern);")
    bat = source("src/ps2/veronica/prog/en07.c")
    bat_names = re.findall(r"^(?:void|int) (bhEne07\w*)\([^;\n]*\)\s*\{", bat, re.M)
    helper = source("src/ps2/veronica/prog/zonzon1.c")
    helper_names = ("bhEne_DirTarget", "bhEne_GetPartsPos", "bhEne_SetWeponAtr", "bhEne_CallSE",
        "bhEne_CallPlayerVoice", "bhEne_SetBloodEffect4", "bhEne_SetAcidEffect",
        "bhEne_SetBloodEffectBurst", "bhEne_SetFireEffect", "bhEne_BloodPool", "bhEne_SetMinceEffect")
    bat_collision = source("src/ps2/veronica/prog/en03.c")
    collision_names = ("bhEne03_Collision", "bhEne03_CollisionWallBox", "bhEne03_CollisionWallCylinder",
        "bhEne03_CollisionWallTriangle", "bhEne03_CollisionWallSlope", "bhEne03_CollisionWallGround")
    parts.append("typedef struct { unsigned char color,mdlno,tex_id; } RecvxBatBloodType;")
    for table in ("BloodType", "BloodCol"):
        decl = re.search(r"^(?:static )?(?:BT_WK|unsigned int) " + table + r"\[[^=]+?=\s*\{.*?^\};", helper, re.M|re.S)[0]
        parts.append(re.sub(r"\b"+table+r"\b","recvx_bat_"+table,decl.replace("BT_WK", "RecvxBatBloodType")))
    for table in ("ENE07_HITPOINT", "junction_tree", "SdwTab", "AtkPos", "AtkOffset", "AtkAngle", "BloodParam", "CapColTab"):
        decl = re.search(r"^static \w+ " + table + r"(?:\[[^=;]*|)\s*=\s*\{.*?\};",bat,re.M|re.S)[0]
        parts.append(re.sub(r"\b"+table+r"\b", "recvx_bat_"+table,decl))
    for text,names in ((helper,helper_names),(bat_collision,collision_names),(bat,bat_names)):
        for name in names:
            proto=extract(text,name).split("{",1)[0].strip()
            if name=="bhEne07":proto=proto.replace(name,"recvx_raw_"+name)
            if name=="bhEne_GetPartsPos":
                proto=proto.replace(name,"recvx_raw_"+name).replace("NJS_POINT3* p)","NJS_POINT3* p, const char* tree_base, size_t tree_bytes)")
            parts.append(proto+";")
    for table in re.finditer(r"^void \(\*bhEne07_\w+\[\d+\]\)\(BH_PWORK\*\)\s*=\s*\{.*?^\};",bat,re.M|re.S):parts.append(table[0])
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n#define EXP1_I(o) (*(int*)(plp->exp1+(o)))\n#define EXP0_ATR(n) (*recvx_actor_bat_collision_slot(epw,n))")
    for text,names,filename in ((helper,helper_names,"zonzon1.c"),(bat_collision,collision_names,"en03.c"),(bat,bat_names,"en07.c")):
        for name in names:
            old=extract(text,name);new=old
            if name=="bhEne07":new=new.replace("void bhEne07(","void recvx_raw_bhEne07(")
            new=new.replace("bhEne_CallocWork(","recvx_actor_bat_allocate(epw, ")
            if filename=="en07.c":
                new=new.replace("EXP0_I(0x20)","(*recvx_actor_bat_collision_slot(epw,7))").replace("EXP0_I(0x24)","(*recvx_actor_bat_collision_slot(epw,8))")
                if name=="bhEne07_Init":
                    shadow = "sdw = bhSetShadow(SdwTab, (unsigned char*)epw, 1, 5.0f, 2.0f, 4.0f);"
                    if new.count(shadow + "\n        eff[sdw].mdlver = 1;") != 1:
                        raise ValueError("Bat shadow allocation drift")
                    new = new.replace(shadow, shadow + '\n        if (sdw < 0) recvx_actor_source_require("bat.shadow.allocation");')
                if name in ("bhEne07_Init", "bhEne07_DD06"):
                    statement = "epw->mlwP->objP[1].evalflags " + ("&= ~0x8;" if name.endswith("_Init") else "|= 0x8;")
                    if new.count(statement) != 1: raise ValueError("Bat source visibility operand drift: " + name)
                    checked = statement.replace("epw->mlwP->objP[1]", "(*recvx_actor_model_object(epw->mlwP, 1))")
                    new = new.replace(statement, checked + "\n    recvx_actor_model_flags_publish(epw->mlwP, 1);")
            new=new.replace("rand()","recvx_actor_source_rand()").replace("njRandom()","((float)recvx_actor_source_rand()/2147483648.0f)")
            for table in ("ENE07_HITPOINT", "junction_tree", "SdwTab", "AtkPos", "AtkOffset", "AtkAngle", "BloodParam", "CapColTab", "BloodType", "BloodCol"):
                new=re.sub(r"\b"+table+r"\b","recvx_bat_"+table,new)
            if name=="bhEne_SetMinceEffect":
                new=new.replace("    float size;", "    /* Original unused recovered size declaration omitted for /W4. */")
                new=new.replace("    sys->ef.id = 250;", "    const unsigned recvx_mince_prefix=recvx_actor_source_active->spider_prefix_failed;\n    recvx_actor_source_active->spider_prefix_failed=1;\n    sys->ef.id = 250;",1)
                new=new[:new.rfind("}")]+"    recvx_actor_source_active->spider_prefix_failed=recvx_mince_prefix;\n"+new[new.rfind("}"):]
                new=new.replace("recvx_bat_BloodType[epw->id]", "recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)]")
                writer="eff[eno].txp[0] = epw->mdl[recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)].mdlno].texP;"
                if new.count(writer)!=1:raise ValueError("Mince texture writer drift")
                new=new.replace(writer,writer+"\n            recvx_actor_mince_texture(eno,epw,recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)].mdlno);")
            new=new.replace("RequestEnemySe(","recvx_actor_request_enemy_sound(").replace("CallPlayerVoice(no);","recvx_actor_request_player_voice(no);")
            new=new.replace("bhSetEffParticleMk2(","recvx_raw_bhSetEffParticleMk2(")
            new=new.replace("StartVibrationEx(","recvx_actor_enemy_vibration(")
            new=new.replace("njTranslateEx((NJS_VECTOR*)&epw->px);","njTranslate(NULL,epw->px,epw->py,epw->pz);")
            new=new.replace("njTranslateEx((NJS_VECTOR*)objP->pos);","njTranslate(NULL,objP->pos[0],objP->pos[1],objP->pos[2]);")
            new=new.replace("njRotateEx(&epw->ax, 0);","njRotateXYZ(NULL,epw->ax,epw->ay,epw->az);").replace("njRotateEx(objP->ang, 0);","njRotateXYZ(NULL,objP->ang[0],objP->ang[1],objP->ang[2]);")
            # Every raw key read receives an immutable payload bounds check.
            new=re.sub(r"epw->mnwP\[([^\]]+)\]\.md2P->p\[([01])\]",r"recvx_actor_bat_track(epw,\1,\2)",new)
            # Named casts retain PS2 conversion intent under MSVC /WX.
            new=new.replace("epw->frm_no = 0x8000 * ((float)recvx_actor_source_rand()/2147483648.0f) * epw->mnwP[epw->mtn_no].frm_num;","epw->frm_no = (int)(0x8000 * ((float)recvx_actor_source_rand()/2147483648.0f) * epw->mnwP[epw->mtn_no].frm_num);")
            new=new.replace("epw->ct0 = 20.0f * ((float)recvx_actor_source_rand()/2147483648.0f);","epw->ct0 = (int)(20.0f * ((float)recvx_actor_source_rand()/2147483648.0f));")
            new=new.replace("epw->ayp = epw->ay + NJM_DEG_ANG(40) - (NJM_DEG_ANG(20) * ((float)recvx_actor_source_rand()/2147483648.0f));","epw->ayp = (int)(epw->ay + NJM_DEG_ANG(40) - (NJM_DEG_ANG(20) * ((float)recvx_actor_source_rand()/2147483648.0f)));")
            new=new.replace("NJS_POINT3 pos;\n", "NJS_POINT3 pos;\n")
            # One nearest-neighbour loop consumes wdist only after ep2 is set.
            if name=="bhEne07_AvoidWall":new=new.replace("float wdist;","float wdist = 0.0f;")
            if name=="bhEne03_CollisionWallSlope":
                new=new.replace("signed char idx;", "signed char idx = -1;")
                new=new.replace("len = njDistanceP2P(&area[idx], pos);", 'if(idx<0)recvx_actor_source_invalid("bat slope corner invalid");\n                    len = njDistanceP2P(&area[idx], pos);')
            if name=="bhEne_SetBloodEffectBurst":new=new.replace("int eno;","int eno;")
            if name=="bhEne07_Damage":
                needle="    epw->hp -= dam;"
                if new.count(needle)!=1:raise ValueError("Bat accepted damage drift")
                new=new.replace(needle,"    dam = recvx_actor_handgun_damage(epw, dam);\n"+needle)
            if filename=="en07.c":
                for index in ("(epw->frm_no >> 0x10)", "epw->frm_no >> 0x10", "epw->frm_no >> 16"):
                    new=new.replace("mkfP += "+index+";", "mkfP += recvx_actor_bat_frame(epw,epw->mtn_no,"+index+");")
                    new=new.replace("mkaP += "+index+";", "mkaP += recvx_actor_bat_frame(epw,epw->mtn_no,"+index+");")
                if name=="bhEne07_ObjEdge":
                    new=new.replace("switch (hp->type)", 'if(!hp)recvx_actor_source_require("bat edge collision required");\n    switch (hp->type)')
                if name=="bhEne07_PlayerControl":
                    new=new.replace("*((int*)&plp->mode0) = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
                    new=new.replace("switch (plp->mode2)", 'if(sys->ply_id<0 || sys->ply_id>=3 || !plp->exp1)recvx_actor_source_require("bat player owner required");\n    switch (plp->mode2)')
                    new=new.replace("sys->ply_id", "grab_profile").replace("if(grab_profile<0", "const int grab_profile=recvx_actor_grab_profile(sys->ply_id);\n    if(grab_profile<0")
            bat_operand_replacements = []
            if name=="bhEne_GetPartsPos":
                bat_operand_replacements = [
                    ("void bhEne_GetPartsPos(", "void recvx_raw_bhEne_GetPartsPos("),
                    ("NJS_POINT3* p)", "NJS_POINT3* p, const char* tree_base, size_t tree_bytes)"),
                    ("while (*parts != -1)", "while (recvx_actor_get_parts_tree_read(parts, tree_base, tree_bytes) != -1)"),
                    ("&mlwP->objP[*parts++]", "recvx_actor_model_object(mlwP, recvx_actor_get_parts_tree_read(parts++, tree_base, tree_bytes))"),
                ]
            elif name=="bhEne_SetWeponAtr":
                for node in ("j1", "j2"):
                    before = "    owk = &epw->mlwP->owP[" + node + "];"
                    bat_operand_replacements.append((before,
                        "    (void)recvx_actor_model_joint_matrix(epw->mlwP, " + node + ");\n" + before))
            for before, after in bat_operand_replacements:
                if new.count(before)!=1:raise ValueError("Bat model operand drift: " + name + ": " + before)
                new=new.replace(before,after,1)
            spans=[]
            for tag,a0,a1,b0,b1 in actor_opcodes(old, new):
                if tag!="equal":spans.append({"source_start":a0,"source_end":a1,"generated_start":b0,"generated_end":b1,"source":old[a0:a1],"generated":new[b0:b1]})
            inverse=new
            for span in reversed(spans):
                a,b=span["generated_start"],span["generated_end"]
                assert inverse[a:b]==span["generated"]
                inverse=inverse[:a]+span["source"]+inverse[b:]
            if inverse!=old:raise ValueError("Bat inverse drift: "+name)
            record(name,old,new)
            receipts[-1].update({"complete":name not in ("bhEne07_MV06","bhEne07_MV07","bhEne07_CheckLeaningWall"),"inverse_matches_source":True,"adaptation_spans":spans,"source_file":"src/ps2/veronica/prog/"+filename,
                "classification":"source-authored-trivial-excluded" if name in ("bhEne07_MV06","bhEne07_MV07","bhEne07_CheckLeaningWall") else "complete-source-production-wired","caller":"bhControlEnemy ID7 / original bat family",
                "owner":"live BH_PWORK; 68-byte scalar plus native collision sidecar and source-shared eight-byte flock"})
            if bat_operand_replacements:
                receipts[-1].update({"bat_operand_replacements": bat_operand_replacements,
                    "generated_symbol": "recvx_raw_bhEne_GetPartsPos" if name=="bhEne_GetPartsPos" else name,
                    "model_operand_owner": "same actual live ML_WORK geometry/O_WORK allocation; existing room/session checked retirement",
                    "operand_failure": "GetPartsPos condition/index demand preserves Push/root/prior-node matrix prefix; SetWeponAtr second joint refusal retains first endpoint XYZ",
                    "remaining": "direct output storage, bat Init object1 and AtkPos operands, full caller slices and natural-route parity"})
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC\n#undef EXP1_I\n#undef EXP0_ATR")
    # The lab attaches three distinct ants to the same original enemy pool.
    ant_macros = ("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n"
                  "#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n"
                  "#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n"
                  "#define EXP0_C(o) (*(signed char*)(epw->exp0+(o)))")
    parts.append(ant_macros)
    parts.append("typedef void (*RecvxAntController)(BH_PWORK*);")
    for enemy_id in (10, 20, 71):
        ant_prefix = f"bhEne{enemy_id}"
        ant_file = f"src/ps2/veronica/prog/en{enemy_id}.c"
        ant = source(ant_file)
        names = re.findall(r"^void (" + ant_prefix + r"\w*)\([^;\n]*\)\s*\{", ant, re.M)
        tables = re.findall(r"^\w+ " + ant_prefix + r"_(?:Mode0|MoveMode2)\[\d+\]\s*=\s*\{.*?^\};",
                            ant, re.M | re.S)
        if len(tables) != (1 if enemy_id == 71 else 2) or not names:
            raise ValueError("Ant source dispatch drift: " + ant_file)
        bodies = []
        for name in names:
            old = function(ant, name)
            new = old
            empty = not old.split("{", 1)[1].rsplit("}", 1)[0].strip()
            if empty:
                new = re.sub(r"\((?:void)?\)\s*\{", "(BH_PWORK* epw)\n{\n    (void)epw;", new, count=1)
            if name == ant_prefix:
                new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
            new = new.replace("bhEne_CallocWork(", "recvx_actor_ant_allocate(epw, ")
            new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
            new = new.replace("epw->mtn_add, epw->mtn_md,", "epw->mtn_add, (int)epw->mtn_md,")
            new = new.replace("rand()", "recvx_actor_source_rand()")
            new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
            new = new.replace("&epw->mlwP->owP[1]", "recvx_actor_model_joint_work(epw->mlwP, 1)")
            new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "recvx_actor_ant_motion_frames(epw)")
            new = new.replace("epw->flg &= ~0x6;", "epw->flg &= ~0x6u;")
            new = new.replace("epw->flg &= ~4;", "epw->flg &= ~4u;")
            new = new.replace("epw->flg2 &= ~1;", "epw->flg2 &= ~1u;")
            new = new.replace("epw->mdflg &= ~1;", "epw->mdflg &= ~1u;")
            new = new.replace("epw->mdflg &= ~0x20;", "epw->mdflg &= ~0x20u;")
            # Keep the original double expressions and their truncation under /WX.
            new = re.sub(r"(\b(?:ang|ay) = )((?:\()?recvx_actor_source_rand\(\) % 5.*?182\.0444\w*);",
                         r"\1(int)(\2);", new)
            new = new.replace("owk->mtx[13] + 0.2;", "(float)(owk->mtx[13] + 0.2);")
            for phase in ("    case 1:", "        case 1:"):
                new = new.replace("epw->mode3++;\n" + phase,
                                  "epw->mode3++;\n        /* fall through */\n" + phase)
            declarations = new.split("{", 1)[0].strip()
            bodies.append((name, old, new, empty, declarations))
        for _, _, _, _, declaration in bodies:
            parts.append(declaration + ";")
        for table in tables:
            parts.append(re.sub(r"^\w+", "static const RecvxAntController", table))
        for name, old, new, empty, _ in bodies:
            spans = [{"source_start": i, "source_end": j, "generated_start": k, "generated_end": l,
                      "source": old[i:j], "generated": new[k:l]}
                     for tag, i, j, k, l in actor_opcodes(old, new)
                     if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                k, l = span["generated_start"], span["generated_end"]
                inverse = inverse[:k] + span["source"] + inverse[l:]
            if inverse != old:
                raise ValueError("Ant source inverse drift: " + name)
            record(name, old, new)
            receipts[-1].update({"complete": not empty, "source_file": ant_file,
                "inverse_matches_source": True, "adaptation_spans": spans,
                "classification": "source-authored-trivial-excluded" if empty else "complete-source-production-wired",
                "caller": f"bhControlEnemy ID{enemy_id} and its original mode table",
                "owner": "current room/slot generation BH_PWORK, scalar EXP0, original RNG and model/motion work"})
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC\n#undef EXP0_C")
    from make_spider_source import append_spider
    append_spider(parts, layouts, record, receipts)
    from make_giant_spider_source import append_giant_spider
    append_giant_spider(parts, record, receipts)
    from make_hunter_source import append_hunter
    append_hunter(parts, layouts, record, receipts)
    from make_spotter_source import append_spotter
    append_spotter(parts, record, receipts)
    from make_moth_source import append_moth
    append_moth(parts, record, receipts)
    from make_moth_source import append_moth_egg
    parts.append("static unsigned recvx_egg_index(unsigned i,unsigned n) { if(i>=n)recvx_actor_source_invalid(\"moth.egg.mode\");return i; }")
    append_moth_egg(parts, record, receipts)
    from make_core53_source import append_core53
    append_core53(parts, record, receipts)
    from make_nosferatu_source import append_nosferatu
    append_nosferatu(parts, record, receipts)
    from make_bandersnatch_source import append_bandersnatch
    append_bandersnatch(parts, layouts, record, receipts)
    from make_gulp_worm_source import append_gulp_worm
    append_gulp_worm(parts, layouts, record, receipts)
    from make_tyrant_source import append_tyrant
    append_tyrant(parts, layouts, record, receipts)
    # RAP blood 309/311 share the RAP texture helpers adopted by the tyrant
    # family, so this must follow append_tyrant in the same translation unit.
    from make_rap_blood_source import append_rap_blood
    append_rap_blood(parts, layouts, record, receipts)
    # Scripted floor marks, falling drops and the breath emitter pair.
    # The actor family already owns the table allocator, ground and EFF5UV.
    for number, unit in ((147, 6), (148, 6), (238, 5), (239, 5)):
        name = f"bhEff{number}"
        path = f"src/ps2/veronica/prog/effsub{unit}.c"
        old = function(source(path), name)
        new = old
        if number == 148:
            enqueue = re.search(r"(?m)^([ \t]*)sys->ef_trs\[sys->ef_trsn(?:\+{2})?\] = op;", new)
            if not enqueue:
                raise ValueError(name + " queue operand drift")
            new = (new[:enqueue.start()] + enqueue[1] +
                   f'if (sys->ef_trsn >= 512u) recvx_actor_source_require("effect{number}.trs-capacity");\n' +
                   new[enqueue.start():])
        if number == 238:
            new = new.replace("pEffect->ax = op->ax;", "pEffect->ax = (short)op->ax;")
            new = new.replace("pEffect->ay = op->ay;", "pEffect->ay = (short)op->ay;")
            new = new.replace("(((double)-op->sz / 4.0) * 1.2) / 10.0;", "(float)((((double)-op->sz / 4.0) * 1.2) / 10.0);")
            # A direction has no translation. The linked work is a BH_PWORK.
            new = new.replace("((O_WRK*)op->lkwkp)", "((BH_PWORK*)op->lkwkp)")
            new = new.replace("njUnitTransPortion(NULL);", "/* Rotation only via njCalcVector below. */")
            new = new.replace("njCalcPoint(NULL,", "njCalcVector(NULL,")
            if "njCalcVector(NULL," not in new or "njUnitTransPortion" in new:
                raise ValueError("bhEff238 matrix operand drift")
        if number == 239:
            new = new.replace("lAlpha = 16.0f * op->spd;", "lAlpha = (int)(16.0f * op->spd);")
            new = new.replace("(lAlpha << 24)", "((unsigned)lAlpha << 24)")
        record(name, old, new)
        receipts[-1].update(complete=True, source_file=path, owner="room effect O_WRK / ef_trs",
                            caller="bhControlEffect -> " + name)

    from make_alexia_source import append_alexia
    append_alexia(parts, record, receipts)
    from make_alexia_final_source import append_final
    append_final(parts, record, receipts)
    from make_mutant_steve_source import append_steve
    append_steve(parts, record, receipts)
    # Armored knights share Steve's live left arm and reaction word. Keep
    # each original dispatch table, joint selection and motion sequence.
    for kind, joint in ((54, 5), (55, 12)):
        path = f"src/ps2/veronica/prog/en{kind}.c"
        knight = source(path)
        knight_prefix = f"bhEne{kind}"
        entries = re.findall(rf"^(void|int) ({knight_prefix}\w*)\(BH_PWORK\* epw\)", knight, re.M)
        if len(entries) != 12 or entries[0][1] != knight_prefix:
            raise ValueError(f"{knight_prefix} function inventory drift")
        parts.append("\n".join(f"static {ret} {n}(BH_PWORK* epw);" for ret, n in entries[1:]))
        tables = knight[knight.index("typedef void"):knight.index("// 100%")]
        parts.append(re.sub(rf"^{knight_prefix}_", f"static {knight_prefix}_", tables, flags=re.M))
        for _, name in entries:
            old = function(knight, name)
            new = old if name == knight_prefix else "static " + old
            if name == knight_prefix + "_MainLoop":
                call = f"{knight_prefix}_Mode0[epw->mode0](epw);"
                new = new.replace(call, f"""if (epw->mode0 >= 6 || !{knight_prefix}_Mode0[epw->mode0] ||
        ((epw->mode0 == 1 || epw->mode0 == 3) && (epw->type || epw->mode2)))
        recvx_actor_source_invalid("knight.dispatch");
    {call}""")
            elif name == knight_prefix + "_CollCheck":
                new = new.replace("int i;", "unsigned i;")
                new = new.replace("    epp = ene;", """    if (sys->ewk_n > 128u)
        recvx_actor_source_invalid("knight.enemy-count");
    epp = ene;""")
                new = new.replace("&((O_WRK*)epp->exp2)->mlwP->owP[1]",
                                  "&recvx_actor_steve_left(epp)->mlwP->owP[1]")
                if "epp->exp2" in new or "recvx_actor_steve_left" not in new:
                    raise ValueError(f"{name} left arm access drift")
            elif name == knight_prefix + "_CalcEnemy":
                new = new.replace(f"&epw->mlwP->owP[{joint}]", f"recvx_actor_model_joint_work(epw->mlwP,{joint})")
                new = new.replace("owk = epw->mlwP->owP;", "owk = recvx_actor_model_joint_work(epw->mlwP,0);")
                if "->owP" in new:
                    raise ValueError(f"{name} joint access drift")
            elif name == knight_prefix + "_SetMtn":
                new = new.replace("ret = bhSetMotion(", """(void)recvx_actor_spider_motion(epw,(int)epw->mtn_no);
    ret = bhSetMotion(""")
            elif name == knight_prefix + "_DG00":
                new = new.replace("epw->mnwP[epw->mtn_no].frm_num",
                                  "(int)recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num")
            record(name, old, new)
            receipts[-1].update(source_file=path, table_sha256=hashlib.sha256(tables.encode()).hexdigest(),
                                owner=f"ID{kind} slot, ID17 reaction word and linked ID31 arm",
                                caller=f"bhControlEnemy -> {knight_prefix}")

    # ID25: retain the controller's wall, motion, impact and reset even on
    # a protected crossing. The PS2 pointer at +4 cannot alias bytes +8..11.
    ceiling = source("src/ps2/veronica/prog/en25.c")
    names = re.findall(r"^void (bhEne25\w*)\(BH_PWORK\* epw\)", ceiling, re.M)
    if len(names) != 13:
        raise ValueError("Ceiling trap function inventory drift")
    parts.append("\n".join("static void " + n + "(BH_PWORK* epw);" for n in names[1:]))
    tables = ceiling[ceiling.index("static BP_WORK"):ceiling.index("// 100%")]
    parts.append(tables.replace("BloodParam", "recvx_en25_BloodParam").replace("void (*bhEne25", "static void (*bhEne25"))
    parts.append("#define EXP0_UC(o) (epw->exp0[(o)])\n#define EXP0_ATR(n) recvx_actor_ceiling_wall(epw,0)")
    for name in names:
        old = function(ceiling, name)
        new = old if name == "bhEne25" else "static " + old
        if name == "bhEne25":
            new = new.replace("    bhEne25_Mode0", """    if (epw->mode0 >= 6 || (epw->mode0 == 1 && epw->mode2 >= 4))
        recvx_actor_source_invalid("ceiling.mode");
    if (epw->mode0 != 0 || epw->exp0) (void)recvx_actor_ceiling_wall(epw,0);
    bhEne25_Mode0""")
            new = new.replace("    bhSetMotion", """    (void)recvx_actor_ceiling_wall(epw,0);
    (void)recvx_actor_spider_motion(epw,(int)epw->mtn_no);
    bhSetMotion""")
        new = new.replace("bhEne_CallocWork(", "recvx_actor_child_allocate(epw, ")
        new = new.replace("EXP0_ATR(0) = &sys->mwalp[sys->mwal_n++];",
                          "(void)recvx_actor_ceiling_wall(epw,1);")
        new = new.replace("epw->mlwP->owP->mtx", "recvx_actor_model_joint_work(epw->mlwP,0)->mtx")
        new = new.replace("epw->mnwP[epw->mtn_no].frm_num",
                          "(int)recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num")
        new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
        new = new.replace("CallSystemSe(0, ", "recvx_actor_system_sound(0, (int)")
        new = new.replace("&BloodParam", "&recvx_en25_BloodParam")
        new = new.replace("1.5f * i", "1.5f * (float)i")
        new = new.replace("{\n    return;", "{\n    (void)epw;\n    return;")
        record(name, old, new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/en25.c",
                            table_sha256=hashlib.sha256(tables.encode()).hexdigest(),
                            owner="ID25 slot generation, SYS dynamic wall and shared effect pool",
                            caller="bhControlEnemy -> bhEne25")
    parts.append("#undef EXP0_ATR\n#undef EXP0_UC")

    # Player stairs share the admitted original work/motion/collision owner.
    # Keep both continuous controllers and their exact entry/retirement leaves.
    player = source("src/ps2/veronica/prog/player.c")
    parts.append('''#define EXP1_I(o) (*(int*)(plp->exp1+(o)))
void CallPlayerVoice(int number);
''')
    old = function(player, "bhCPM0_damage")
    new = old.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
    trans_replacements = [("float* trsz;", "RecvxPlayerTransZView trsz;"),
        ("bhGetTransZ(", "recvx_actor_player_trans_z_track("),
        ("trsz[plp->frm_no / 65536]", "recvx_actor_player_trans_z_sample(trsz, plp->frm_no / 65536)")]
    for before, after in trans_replacements:
        if before not in new: raise ValueError("Damage TransZ caller drift: " + before)
        new = new.replace(before, after)
    record("bhCPM0_damage", old, new)
    receipts[-1]["trans_z_replacements"] = trans_replacements
    receipts[-1]["trans_z_owner"] = "call-local view of installed immutable player auxiliary track; checked read at source index"
    # Normal death uses the same actual work as ordinary/reaction control.
    # Pointer/extent checks stay at each source operand, after prior writes.
    parts.append(r"""
static float *recvx_death_fade(unsigned component) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    float *p=component==0u?s->death_borrow.fade_alpha:component==1u?s->death_borrow.fade_red:
        component==2u?s->death_borrow.fade_green:s->death_borrow.fade_blue;
    if(component>3u || !p)recvx_actor_source_require("player.normal-death.fade-owner");
    return p;
}
static uint32_t *recvx_death_task_flags(void) {
    uint32_t *p=recvx_actor_source_active->death_borrow.task_flags;
    if(!p)recvx_actor_source_require("player.normal-death.task-flags-owner");
    return p;
}
static void recvx_death_reset_gameover(void) {
    uint8_t *p=recvx_actor_source_active->death_borrow.gameover_modes;
    if(!p)recvx_actor_source_require("player.normal-death.gameover-owner");
    memset(p,0,4);
}
static float recvx_death_joint(unsigned axis) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    BH_PWORK *p=&s->player;
    if(axis>2u || !p->mlwP || !p->mlwP->owP || p->mlwP->obj_num<=2u ||
       !s->model_joint || !s->model_joint(s->service_context,p->mlwP,2u))
        recvx_actor_source_require("player.normal-death.node2-owner");
    const float value=p->mlwP->owP[2].mtx[12u+axis];
    if(!isfinite(value))recvx_actor_source_require("player.normal-death.node2-value");
    return value;
}
static float recvx_death_ground(int floor) {
    const int index=floor+2;
    if(index<0 || index>=31)recvx_actor_source_require("player.normal-death.floor-index");
    const float value=rom->grand[index];
    if(!isfinite(value))recvx_actor_source_require("player.normal-death.floor-value");
    return value;
}
""")
    # Enemy-owned reactions share the original common player tail. Keep the
    # complete selected scalar dispatches rather than the former host copy.
    for name in ("bhCPM0_nage", "bhCPM0_enedam", "bhCPM0_enedie"):
        old=function(player,name)
        new=old.replace("sys->ts_flg", "(*recvx_death_task_flags())").replace(
            "*(int*)&sys->gov_md0 = 0;", "recvx_death_reset_gameover();")
        record(name,old,new)
        receipts[-1].update(complete=True,source_file="src/ps2/veronica/prog/player.c",
            caller="Monitor mode4..6 -> selected source dispatch -> shared motion/wall/floor/model tail",
            owner="same BH_PWORK/EXP0/EXP1 and call-scoped task/gameover borrows",
            inverse_matches_source=True,classification="complete-source-production-wired-history-dedup-pending")
    old=function(player,"bhCPM0_die")
    replacements=trans_replacements+[
        ("sys->fade_an", "(*recvx_death_fade(0u))"),
        ("sys->fade_rn", "(*recvx_death_fade(1u))"),
        ("sys->fade_gn", "(*recvx_death_fade(2u))"),
        ("sys->fade_bn", "(*recvx_death_fade(3u))"),
        ("sys->ts_flg", "(*recvx_death_task_flags())"),
        ("*(unsigned int*)&sys->gov_md0 = 0;", "recvx_death_reset_gameover();"),
        ("plp->mlwP->owP[2].mtx[12]", "recvx_death_joint(0u)"),
        ("plp->mlwP->owP[2].mtx[13]", "recvx_death_joint(1u)"),
        ("plp->mlwP->owP[2].mtx[14]", "recvx_death_joint(2u)"),
        ("rom->grand[plp->flr_no + 2]", "recvx_death_ground(plp->flr_no)"),
    ]
    new=old
    for before,after in replacements:
        if before not in new:raise ValueError("Normal death source operand drift: "+before)
        new=new.replace(before,after)
    inverse=new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=old:raise ValueError("Normal death inverse drift")
    record("bhCPM0_die",old,new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/player.c",
        "classification":"complete-source-production-wired","replacements":replacements,
        "inverse_matches_source":True,"caller":"Monitor periodic-damage -> original hp<0 entry -> mode3 -> one shared motion/collision/model tail",
        "owner":"same room BH_PWORK/EXP0/EXP1/MN_WORK/O_WORK; actual call-scoped SYS fade/task/gameover borrows",
        "census":"normal death complete body adopted; historical identity not recounted without census",
        "remaining":"full bhControlPlayer/head/look/eye and weapon1 special light/arm branch remain bounded separately"})
    control=function(player,"bhControlPlayer")
    a=control.index("        if (plp->hp < 0)")
    z=control.index("        bhCtrPly_mode0[plp->mode0]();",a)
    old=control[a:z].rstrip()
    replacements=[("*(int*)&plp->mode0 = 3;","plp->mode0=3; plp->mode1=plp->mode2=plp->mode3=0;"),
        ("plp->mnwP = plp->mnwPb;","plp->mnwP = plp->mnwPb;\n                recvx_actor_source_active->player_motion_count=recvx_actor_source_active->player_previous_motion_count;")]
    new=old
    for before,after in replacements:
        if new.count(before)!=1:raise ValueError("Normal death entry source drift")
        new=new.replace(before,after)
    inverse=new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=old:raise ValueError("Normal death entry inverse drift")
    record("bhControlPlayer/normal-death-entry",old,
        "void recvx_raw_player_death_entry(void) {\n"+new+"\n}")
    receipts[-1].update({"complete":False,"source_file":"src/ps2/veronica/prog/player.c",
        "replacements":replacements,"inverse_matches_source":True,
        "caller":"Monitor actual player slot after periodic damage, before selected dispatch",
        "owner":"same BH_PWORK; mnwPb bridge identity and derived bound count change together"})
    parts.append("#undef EXP1_I")
    cylinder = function(source("src/ps2/veronica/prog/hitchk.c"), "bhCheckWallEx")
    start = cylinder.index("if (((attr & 0x40))")
    end = cylinder.index("r = 10430.381f", start)
    old = cylinder[start:end]
    record("bhCheckWallEx/cylinder-effect", old,
        "void recvx_raw_player_cylinder_effect(BH_PWORK *pw, ATR_WORK *hp, float px, float pz) {\n"
        "unsigned attr=hp->attr; NJS_VECTOR vec0,vec1; float inn; int j;\n" +
        old.replace("*(int*)&plp->mode0 = 2;", "plp->mode0=2; plp->mode1=plp->mode2=plp->mode3=0;").replace(
            "*(int*)&plp->mode0 = 0x102;", "plp->mode0=2; plp->mode1=1; plp->mode2=plp->mode3=0;") + "\n}")
    for name in ("PlMtnAct", "PlFootSnd", "PlKDU", "PlyLegRoute"):
        declaration = re.search(r"const [^;\n]+ " + name + r"\[.*?\};", player, re.S)
        if not declaration:
            raise ValueError(name + " player stair table drift")
        parts.append("static " + declaration[0])
    # Common24/34 control0 selects the original scripted clip controller.
    # Reuse its complete hold/range/freeze modes and the shared motion tail.
    old = function(source("src/ps2/veronica/prog/pl_evt.c"), "pl_smove08")
    record("pl_smove08", old, old)
    scripted_source = source("src/ps2/veronica/prog/pl_evt.c")
    basic_table = re.search(r"unsigned char basic_motion_pl\[32\]\[2\] =.*?\n};", scripted_source, re.S)
    if not basic_table: raise ValueError("Script05 basic motion table drift")
    parts.append("static const " + basic_table[0])
    parts.append("static void recvx_script05_frame(BH_PWORK *p,uint32_t frame) { uint32_t bits=frame*65536u; memcpy(&p->frm_no,&bits,4); }")
    old = function(scripted_source, "pl_smove05")
    replacements = [
        ("        plp->mtn_no = basic_motion_pl[plp->mode1][1];",
         '        if(plp->mode1>=32u) recvx_actor_source_require("player.script05.basic-motion-row");\n        plp->mtn_no = basic_motion_pl[plp->mode1][1];'),
        ("(plp->ct2 - 1) <=", "((unsigned int)plp->ct2 - 1u) <="),
        ("plp->frm_no = (plp->ct2 - 2) * 65536;", "recvx_script05_frame(plp, (uint32_t)plp->ct2 - 2u);"),
        ("plp->frm_no = (plp->ct2 - 1) * 65536;", "recvx_script05_frame(plp, (uint32_t)plp->ct2 - 1u);"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before)!=1: raise ValueError("Script05 operand drift")
        new = new.replace(before,after,1)
    inverse = new
    for before,after in reversed(replacements): inverse=inverse.replace(after,before,1)
    if inverse!=old: raise ValueError("Script05 inverse drift")
    record("pl_smove05", old, new)
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/pl_evt.c",
        "replacements":replacements,"inverse_matches_source":True,
        "basic_motion_table_sha256":hashlib.sha256(basic_table[0].encode()).hexdigest(),
        "caller":"Player132/143 mode7/5 -> shared source script pass -> motion tail once",
        "owner":"same BH_PWORK and existing player motion/model; original frame bits retained"})
    parts.append("static void StartVibrationEx(int attribute,int pattern);\n")
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))")
    for name in ("bhCPM2_act_kdu", "bhCPM2_act_kdd", "bhCPM2_act_dnu", "bhCPM2_act_dnd", "bhKaidanPlayerMotion", "bhFixPositionXYZ"):
        old = function(player, name)
        new = old.replace("*(int*)&plp->mode0 = 1;",
                          "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        record(name, old, new)
        if name in ("bhCPM2_act_dnu", "bhCPM2_act_dnd"):
            receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/player.c",
                "classification":"complete-source-production-wired", "caller":"Monitor shared original player traversal pass",
                "owner":"same room BH_PWORK/EXP_WORK/head and installed player motion; source motion tail once"})
    parts.append("#undef EXP1_I")
    basic = function(player, "bhCPM1_act_bas")
    rate = basic[basic.index("if ((!(sys->gm_flg"):basic.index("p = plp;")]
    record("bhCPM1_act_bas/stair-prefix", rate,
           "void recvx_raw_player_stair_rate(void) {\n" + rate + "\n}")
    for filename, name in (("hitchk.c", "bhSetUseKaidanFlag"),
                           ("hitchk.c", "bhCheckFloorSound"),
                           ("hitchk.c", "bhCheckWater"),
                           ("hitchk.c", "bhCheckFloorEffect"),
                           ("pwksub.c", "bhCheckFloorNum"),
                           ("Motion.c", "bhGetObjMotion")):
        old = extract(source("src/ps2/veronica/prog/" + filename), name)
        symbol = "recvx_raw_" + name
        rename = (name + "(", symbol + "(")
        new = old.replace(*rename, 1)
        if name in ("bhCheckFloorNum", "bhCheckFloorSound"):
            record(name, old, new, replacements=(rename,))
            callers, owner = {
                "bhCheckFloorNum": ("bhCPM2_act_dnu/dnd and bhEne05_MV05 via bhCheckFloorNum",
                    "live room grand[] height table"),
                "bhCheckFloorSound": ("bhCPM2_act_wlk/run and pl_smove02 via bhCheckFloorSound",
                    "live room/dynamic floor ATR tables and source BH_PWORK status"),
            }[name]
            receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/" + filename,
                generated_symbol=symbol, caller=callers, owner=owner)
        else:
            record(name, old, new)
        if name == "bhCheckFloorEffect":
            receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/hitchk.c",
                "generated_symbol":"recvx_raw_bhCheckFloorEffect",
                "replacements":[["bhCheckFloorEffect(", "recvx_raw_bhCheckFloorEffect("]],
                "classification":"complete-source-production-wired", "caller":"bhEne01_CollCheck continuous floor-effect branch",
                "owner":"same room flrp/flr_n and live SYS mflrp/mflr_n; readonly first-hit ATR query"})
        if name == "bhCheckWater":
            receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/hitchk.c",
                "classification":"complete-source-production-wired", "caller":"bhCPM2_act_dnd and existing source water callers",
                "owner":"same room and dynamic floor ATR tables; checked point query"})
    old = function(source("src/ps2/veronica/prog/Motion.c"), "bhFixPosition")
    record("bhFixPosition", old, old)
    # Exact case1 body, with its two locals supplied by the checked entry.
    interaction = function(source("src/ps2/veronica/prog/hitchk.c"), "bhCheckExmAtari")
    body = interaction.split("case 1:", 1)[1].split("case 2:", 1)[0]
    record("bhCheckExmAtari/case1", body,
           "void recvx_raw_player_stair_interaction(BH_PWORK *pp, ATR_WORK *exp, int i) {\n" + body + "\n}")
    # Original climb admission and edge descent query on the same ATR owner.
    body = interaction.split("case 2:", 1)[1].split("case 3:", 1)[0]
    record("bhCheckExmAtari/case2", body,
        "void recvx_raw_player_climb_interaction(BH_PWORK *pp, ATR_WORK *exp) {\n"
        "NJS_POINT3 ps; ATR_WORK *ckp; float px, pz, pxx, pzz; int danf=0;\n"
        "switch (exp->type) { case 2:\n" + body + "}\n}\n")
    start = interaction.index("if (((!(pp->stflg & 0x20))")
    body = interaction[start:interaction.rfind("}")]
    record("bhCheckExmAtari/climb-descent", body,
        "void recvx_raw_player_climb_descent(BH_PWORK *pp) {\n"
        "NJS_POINT3 ps; ATR_WORK *ckp; int danf=0;\n" + body + "\n}\n")
    # Reuse the contiguous motion/end-frame and foot-anchor portions of the
    # original tail. Collision/floor/model host consumers follow this call.
    control = function(player, "bhControlPlayer")
    capsule_start = control.index("plp->watr.c1.x =")
    capsule_end = control.index("plp->watr.r = 2.5f;", capsule_start) + len("plp->watr.r = 2.5f;")
    capsule = control[capsule_start:capsule_end]
    record("bhControlPlayer/collision-capsule", capsule,
           "void recvx_raw_player_capsule(void) {\n" + capsule + "\n}")
    retirement = control[control.index("plp->flg2 &= ~0x200;"):control.index("if (((plp->stflg & 0x30))")]
    record("bhControlPlayer/stair-retirement", retirement,
           "void recvx_raw_player_stair_release(void) {\n" + retirement + "\n}")
    sample = control[control.index("mnwP = plp->mnwP;"):control.index("if (plp->wpnr_no == 1)", control.index("mnwP = plp->mnwP;"))]
    anchor = control[control.index("if ((plp->flg & 0x40000))"):control.index("if (((plp->flg & 0x20000000))")]
    record("bhControlPlayer/stair-motion-tail", sample + anchor,
           "void recvx_raw_player_stair_motion(void) { MN_WORK *mnwP;\n" +
           sample.replace("bhSetMotion(plp,", "recvx_actor_source_set_motion(plp,") + anchor + "\n}")
    # The original item-box lid owns its angle, request and final unlock.
    old = function(source("src/ps2/veronica/prog/objitm.c"), "bhObjItmBox")
    replacements=[("CallSystemSe(0, 0x80000240);", "recvx_actor_item_box_sound();")]
    new=old.replace(*replacements[0])
    if new.replace(replacements[0][1],replacements[0][0])!=old:
        raise ValueError("Item box sound seam inverse drift")
    record("bhObjItmBox", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired", "caller":"Monitor original object task -> item box pass",
        "replacements":replacements,"inverse_matches_source":True,
        "owner":"same room O_WRK, player BH_PWORK and live SYS callback projection"})
    # A reached sound resource may wait across Game ticks.  Keep the original
    # mode/ct/angle body and call order, but expose a plain-data phase seam so
    # the room scheduler can resume on the same authoritative O_WRK.  The
    # continuation owns no callback, jmp_buf, or resource pointer; the caller
    # supplies the phase and the host-owned sound callback reports WAITING.
    resumable = old.replace(
        "void bhObjItmBox(O_WRK* op)\n{",
        "int recvx_actor_raw_item_box_resumable(O_WRK* op, unsigned *phase)\n{\n"
        "    int sound_result;\n"
        "    if (!op || !phase) return RECVX_ACTOR_SOURCE_REQUIRED;\n"
        "    if (*phase == RECVX_ITEM_BOX_WAIT_SOUND) goto recvx_item_box_sound_resume;\n")
    if resumable.count("CallSystemSe(0, 0x80000240);") != 1:
        raise ValueError("Item-box resumable sound boundary drift")
    resumable = resumable.replace(
        "CallSystemSe(0, 0x80000240);",
        "*phase = RECVX_ITEM_BOX_WAIT_SOUND;\n"
        "recvx_item_box_sound_resume:\n"
        "        sound_result = recvx_actor_item_box_sound_try();\n"
        "        if (sound_result) return sound_result;\n"
        "        *phase = RECVX_ITEM_BOX_SOUND_ACCEPTED;", 1)
    end = resumable.rfind("}")
    resumable = resumable[:end] + "    *phase = RECVX_ITEM_BOX_CONTROLLER_DONE;\n    return RECVX_ACTOR_SOURCE_OK;\n" + resumable[end:]
    resume_spans = []
    for tag, a0, a1, b0, b1 in actor_opcodes(old, resumable):
        if tag != "equal": resume_spans.append({"source_start":a0,"source_end":a1,
            "generated_start":b0,"generated_end":b1,"source":old[a0:a1],
            "generated":resumable[b0:b1]})
    resume_inverse = resumable
    for span in reversed(resume_spans):
        a, b = span["generated_start"], span["generated_end"]
        if resume_inverse[a:b] != span["generated"]:
            raise ValueError("Item-box resumable inverse span drift")
        resume_inverse = resume_inverse[:a] + span["source"] + resume_inverse[b:]
    if resume_inverse != old:
        raise ValueError("Item-box resumable inverse differs")
    parts.append(resumable)
    receipts.append({"function":"bhObjItmBox/continuation", "complete":False,
        "classification":"source-continuation-slice-with-plain-data-phase",
        "source_file":"src/ps2/veronica/prog/objitm.c",
        "original_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(resumable.encode()).hexdigest(),
        "generated_symbol":"recvx_actor_raw_item_box_resumable",
        "adaptation_spans":resume_spans,
        "caller":"room actor graph item-box scheduler continuation",
        "owner":"same room O_WRK; phase is control-flow provenance only",
        "replacements":[("CallSystemSe(0, 0x80000240);","recvx_actor_item_box_sound_try() with WAITING")],
        "inverse_matches_source":True,
        "remaining":"runtime validation; complete typed ObjItm caller/list/equipment outside this slice"})
    start = interaction.index("op = &sys->obwp[exp->prm0];")
    end = interaction.index("                    return;", start)
    body = interaction[start:end].rstrip()
    # This range ends at the enclosing else; retain its source if-body only.
    body = body[:body.rfind("}")].rstrip()
    record("bhCheckExmAtari/item-box", body,
        "void recvx_raw_player_item_box(BH_PWORK *pp, ATR_WORK *exp) { O_WRK *op;\n" +
        body.replace("*(int*)&op->mode0 = 0;", "op->mode0=op->mode1=op->mode2=op->mode3=0;") + "\n}")
    # Complete initializers borrow the actual source destination explicitly;
    # no ambient active source state or unchecked SYS pointer arithmetic.
    for name, table in (("bhSetObject", "obwp"), ("bhSetItem", "itwp")):
        old = extract(source("src/ps2/veronica/prog/objitm.c"), name)
        symbol = "recvx_raw_" + name
        replacements = [
            ("O_WRK* " + name + "(ETTY_WORK* " + ("otp" if table == "obwp" else "itp") + ", int no, unsigned char* lkp)",
             "O_WRK* " + symbol + "(ETTY_WORK* " + ("otp" if table == "obwp" else "itp") + ", int no, unsigned char* lkp, O_WRK* destination)"),
            ("opp = &sys->" + table + "[no];", "opp = destination;")]
        new = old
        for before, after in replacements:
            if new.count(before) != 1: raise ValueError(name + " initializer seam drift")
            new = new.replace(before, after, 1)
        inverse = new
        for before, after in reversed(replacements): inverse = inverse.replace(after, before, 1)
        if inverse != old: raise ValueError(name + " initializer inverse drift")
        record(name, old, new)
        receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
            "classification":"complete-source-production-wired-history-dedup-pending",
            "generated_symbol":symbol,"replacements":replacements,"inverse_matches_source":True,
            "caller":"room actor source attach ordinary4+ and item0+",
            "owner":"same room source O_WRK destination, then accepted live scalar overlay and real model binding",
            "remaining":"historical dedup; equipment/session full initializer and exact original installation phase"})
    # Authored dummy table entries still execute the real caller prefix.
    # This is the original empty body, not a replacement for missing handlers.
    object_source = source("src/ps2/veronica/prog/objitm.c")
    table = re.search(r"void \(\*bhJumpObject\[101\]\)\(\) =\s*\{(.*?)\};", object_source, re.S)
    if not table: raise ValueError("bhJumpObject table drift")
    entries = re.findall(r"\bbhObj\w+\b", table[1])
    if len(entries) != 101: raise ValueError("bhJumpObject length drift")
    dummy_types = [i for i, name in enumerate(entries) if name == "bhObjDmy"]
    if dummy_types != [0] + list(range(13, 100)):
        raise ValueError("bhJumpObject dummy mapping drift")
    alternate = re.search(r"void \(\*bhJumpObject2\[13\]\)\(\) =\s*\{(.*?)\};", object_source, re.S)
    if not alternate: raise ValueError("bhJumpObject2 table drift")
    alternate_entries = re.findall(r"\bbhObj\w+\b", alternate[1])
    if alternate_entries != ["bhObjClpn"] + ["bhObjDmy"] * 9 + ["bhObjWpn", "bhObjClpn", "bhObjWssg"]:
        raise ValueError("bhJumpObject2 mapping drift")
    old = function(object_source, "bhObjDmy")
    record("bhObjDmy", old, old)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired-history-dedup-pending",
        "dummy_types":dummy_types,"dispatch_table_sha256":hashlib.sha256(table[0].encode()).hexdigest(),
        "alternate_dummy_ids":list(range(1201,1210)),
        "alternate_dispatch_table_sha256":hashlib.sha256(alternate[0].encode()).hexdigest(),
        "caller":"Monitor ordinary indexed dispatch -> original dummy after shared prefix",
        "owner":"actual ordinary source O_WRK; no invented writes",
        "remaining":"historical dedup; non-dummy unadopted controllers remain required"})
    # ID1212 is a distinct authored empty body; do not alias it to bhObjDmy.
    old = function(object_source, "bhObjWssg")
    if re.sub(r"\s+", "", old) != "voidbhObjWssg(){}":
        raise ValueError("bhObjWssg empty source body drift")
    record("bhObjWssg", old, old)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired-history-dedup-pending",
        "alternate_id":1212,
        "alternate_dispatch_table_sha256":hashlib.sha256(alternate[0].encode()).hexdigest(),
        "caller":"Monitor ordinary indexed alternate dispatch after shared prefix",
        "owner":"actual ordinary source O_WRK; authored no writes; same list/tail",
        "remaining":"historical dedup and runtime; Clpn IDs1200/1211 remain required"})
    # Complete ordinary Clpn family. The work, EXP arenas and actual pose are
    # authoritative; services check only reached reads/writes. In particular,
    # mode0 compares parent identity without borrowing a model, and Clpn's
    # hair pointer expression cannot reject before the parent reset prefix.
    parts.append('_Static_assert(sizeof(HAIR_WORK) == 48u, "original Clpn HAIR_WORK extent");')
    for name in ("bhCalcHair", "bhObjClpn"):
        clpn_source_file = "src/ps2/veronica/prog/" + ("player.c" if name == "bhCalcHair" else "objitm.c")
        old = function(source(clpn_source_file), name)
        replacements, counts = [], []
        new = old

        def clpn_replace(before, after, expected=1):
            nonlocal new
            count = new.count(before)
            if count != expected:
                raise ValueError("Clpn operand drift: " + name + ": " + before)
            replacements.append((before, after)); counts.append(count)
            new = new.replace(before, after)

        if name == "bhCalcHair":
            clpn_replace("void bhCalcHair(", "void recvx_raw_clpn_calc_hair(")
            clpn_replace("hair = (HAIR_WORK*)op->exp3;",
                         "hair = (HAIR_WORK*)recvx_actor_clpn_exp(op, 3u, sizeof(HAIR_WORK));")
            for axis, scalar in enumerate(("ax", "ay", "az")):
                clpn_replace(scalar + " = pp->" + scalar + " + pp->mlwP->objP[0].ang[" + str(axis) + "];",
                    scalar + " = recvx_actor_clpn_short((int64_t)recvx_actor_clpn_parent_angle(pp, UINT32_MAX, " + str(axis) + "u) + recvx_actor_clpn_parent_angle(pp, 0u, " + str(axis) + "u));")
                for node in range(1, 6):
                    clpn_replace(scalar + " += pp->mlwP->objP[" + str(node) + "].ang[" + str(axis) + "];",
                        scalar + " = recvx_actor_clpn_short((int64_t)" + scalar + " + recvx_actor_clpn_parent_angle(pp, " + str(node) + "u, " + str(axis) + "u));")
        else:
            clpn_replace("op->lkwkp == (unsigned char*)plp", "recvx_actor_clpn_parent_is_player(op)")
            clpn_replace("op->exp0 = &sys->pletcp[4096];", "op->exp0 = recvx_actor_clpn_player_exp(op, 0u);")
            clpn_replace("op->exp3 = sys->pletcp;", "op->exp3 = recvx_actor_clpn_player_exp(op, 3u);")
            clpn_replace("bhGetFreeMemory(0x4000, 32)", "recvx_actor_clpn_allocate(op, 0x4000, 32)")
            clpn_replace("bhGetFreeMemory(0x1000, 32)", "recvx_actor_clpn_allocate(op, 0x1000, 32)")
            clpn_replace("pp = (BH_PWORK*)op->lkwkp;", "pp = recvx_actor_clpn_parent(op);")
            clpn_replace("npSetMemoryL((unsigned int*)op->exp0, 0x1000, 0);",
                         "npSetMemoryL((unsigned int*)recvx_actor_clpn_exp(op, 0u, 0x4000u), 0x1000, 0);")
            clpn_replace("npSetMemory(op->exp3, sizeof(HAIR_WORK), 0);",
                         "npSetMemory(recvx_actor_clpn_exp(op, 3u, sizeof(HAIR_WORK)), sizeof(HAIR_WORK), 0);")
            clpn_replace("bhCalcHair(op, pp);", "recvx_raw_clpn_calc_hair(op, pp);")
            clpn_replace("(NJS_POINT3*)op->exp0", "(NJS_POINT3*)recvx_actor_clpn_exp(op, 0u, 0x4000u)", 4)
            clpn_replace("+ op->ct0;", "+ recvx_actor_clpn_cursor(op);")
            clpn_replace("(NJS_POINT3*)&op->exp0[4096]", "(NJS_POINT3*)(recvx_actor_clpn_exp(op, 0u, 0x4000u) + 4096u)")
            clpn_replace("(NJS_POINT3*)&op->exp0[8192]", "(NJS_POINT3*)(recvx_actor_clpn_exp(op, 0u, 0x4000u) + 8192u)")
            clpn_replace("&pp->mlwP->owP[5].mtx", "recvx_actor_clpn_joint(pp, 5u)", 2)
            clpn_replace("ay = 10430.381f * atan2f(ps3.x, 0.1f + ps3.z);",
                         "ay = recvx_actor_clpn_float(10430.381f * atan2f(ps3.x, 0.1f + ps3.z));")
            clpn_replace("ax = 182.04445f * (150.0f * -ps3.y);",
                         "ax = recvx_actor_clpn_float(182.04445f * (150.0f * -ps3.y));")
            for scalar in ("rx", "ry"):
                angle = "ax" if scalar == "rx" else "ay"
                clpn_replace(scalar + " -= " + angle + ";",
                    scalar + " = recvx_actor_clpn_short((int64_t)" + scalar + " - " + angle + ");")
            for axis in (0, 1):
                angle = "ax" if axis == 0 else "ay"
                clpn_replace("op->mlwP->objP[i].ang[" + str(axis) + "] = " + angle + ";",
                    "*recvx_actor_clpn_angle(op, (unsigned)i, " + str(axis) + "u) = " + angle + ";")
        for offset in (12, 13, 14):
            clpn_replace("op->mlwP->owP->mtx[" + str(offset) + "]",
                         "(*recvx_actor_clpn_root(op))[" + str(offset) + "]")
        inverse = new
        for (before, after), count in reversed(list(zip(replacements, counts))):
            if inverse.count(after) != count:
                raise ValueError("Clpn inverse operand count drift: " + name)
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError("Clpn complete-body inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": clpn_source_file,
            "generated_symbol": "recvx_raw_clpn_calc_hair" if name == "bhCalcHair" else name,
            "classification": "complete-source-production-wired-history-dedup-pending",
            "replacements": replacements, "replacement_counts": counts, "inverse_matches_source": True,
            "caller": "Monitor ordinary indexed alternate dispatch IDs1200/1211 -> bhObjClpn -> bhCalcHair",
            "owner": "same ordinary source O_WRK; original arena/SYS EXP0/EXP3; actual entity pose/O_WORK",
            "hair_layout_source": "include/ps2/veronica/prog/objitm.h",
            "hair_layout_sha256": hashlib.sha256(hair_layout[0].encode()).hexdigest(),
            "source_gate": "flg80 and mode0!=2; no reached service for false gate",
            "failure": "required at reached operand; preserve flags, accepted allocation/reset/history/angle prefixes",
            "remaining": "historical complete-body dedup, active/runtime continuous/return/load/freeze and PS2 numeric parity"})
    from make_water_object_source import append_water_object
    append_water_object(source, function, parts, record, receipts)
    old = function(object_source, "bhObj004")
    replacements = [
        ("npChangeMatAlphaColor(op->mlwP->objP, op->mlwP->obj_num, 0);", "recvx_actor_object_change_alpha(op, 0);"),
        ("npChangeMatAlphaColor(op->mlwP->objP, op->mlwP->obj_num, sys->thunder);", "recvx_actor_object_change_alpha(op, recvx_actor_object_thunder());")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("bhObj004 source drift")
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before, 1)
    if inverse != old: raise ValueError("bhObj004 inverse drift")
    record("bhObj004", old, new)
    receipts[-1].update({"complete":False,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-body-bounded-service-thunder-required-history-dedup-pending",
        "replacements":replacements,"inverse_matches_source":True,
        "caller":"Monitor ordinary indexed dispatch type4",
        "owner":"same source O_WRK; actual shared room mutable material bytes",
        "remaining":"SYS.thunder producer bhEff105; runtime and historical dedup"})
    old = function(object_source, "bhObj010")
    replacements = [
        ("bhCkFlg(&sys->rm_flg, 31)", "recvx_actor_object_room_flag31()"),
        ("npSetOffsetUV(op->mlwP->objP->model, 32, 0);", "recvx_actor_object_offset_uv(op, 32, 0);"),
        ("npSetOffsetUV(op->mlwP->objP->model, -1024, 0);", "recvx_actor_object_offset_uv(op, -1024, 0);"),
        ("op->ct0 = (op->ct0 + 32) & 0x3FF;", "op->ct0 = recvx_actor_item_pulse_add(op->ct0, 32) & 0x3FF;")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("bhObj010 source drift")
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before, 1)
    if inverse != old: raise ValueError("bhObj010 inverse drift")
    record("bhObj010", old, new)
    receipts[-1].update({"complete":False,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-body-bounded-assembly-uv-adapter-history-dedup-pending",
        "replacements":replacements,"inverse_matches_source":True,
        "caller":"Monitor ordinary indexed type10 after shared prefix",
        "owner":"same source O_WRK and live SYS room flag; actual shared mutable plist",
        "remaining":"npSetOffsetUV assembly/native arithmetic parity and runtime; historical dedup"})
    # Earlier object callers share the later private original flag.c body.
    parts.append("static int recvx_actor_player_check_flag(unsigned int *, unsigned int);")
    old = function(object_source, "bhObj009")
    replacements = [
        ("    POS* ptp;", "    /* POS fields borrow the actual room table at each read. */"),
        ("ptp = rom->posp;", "/* Reached POS field helpers retain read order. */"),
        ("bhCkFlg(&sys->rm_flg, 31)", "recvx_actor_object_room_flag31()"),
        ("bhCkFlg(sys->ev_flg, 60)", "recvx_actor_player_check_flag(recvx_actor_player_event_flags(60u), 60)"),
        ("bhCrFlg(&sys->rm_flg, 31);", "recvx_actor_object_path_clear31();"),
        ("sys->fade_pbk", "recvx_actor_ufo_fade_color()"),
        ("bhSetScreenFade(", "recvx_actor_ufo_fade("),
        ("op->ay += (op->ayp - op->ay) / 16;", "op->ay = recvx_actor_object_path_lerp(op->ay, op->ayp);"),
        ("op->ct0++;", "op->ct0 = recvx_actor_item_pulse_add(op->ct0, 1);"),
        ("op->ct1++;", "op->ct1 = recvx_actor_item_pulse_add(op->ct1, 1);"),
        ("op->ct2++;", "op->ct2 = recvx_actor_item_pulse_add(op->ct2, 1);"),
        ("ptp[op->ct0 + 1].ay - 16384", "recvx_actor_item_pulse_add(recvx_actor_object_path_next_angle(op), -16384)"),
        ("ptp[op->ct0].ay - 16384", "recvx_actor_item_pulse_add(recvx_actor_object_path_angle(op->ct0), -16384)"),
        ("ptp[12].ay - 16384", "recvx_actor_item_pulse_add(recvx_actor_object_path_angle(12), -16384)"),
        ("-rand() / -2.1474836E9f", "-(float)recvx_actor_source_rand() / -2.1474836E9f")]
    for index in ("op->ct0 + 1", "op->ct0", "11", "12"):
        reached = "recvx_actor_item_pulse_add(op->ct0, 1)" if index == "op->ct0 + 1" else index
        for field, axis in (("px", 0), ("pz", 2)):
            before = "ptp[" + index + "]." + field
            if before in old: replacements.append((before, "recvx_actor_object_path_position(" + reached + ", " + str(axis) + "u)"))
    replacements.append(("*(int*)&op->mode0 = 0;", "op->mode0 = op->mode1 = op->mode2 = op->mode3 = 0;"))
    new, counts = old, []
    for before, after in replacements:
        count = new.count(before)
        if not count: raise ValueError("bhObj009 source drift: " + before)
        counts.append(count); new = new.replace(before, after)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count: raise ValueError("bhObj009 inverse count drift")
        inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("bhObj009 inverse mismatch")
    record("bhObj009", old, new)
    receipts[-1].update({"complete":False,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-body-production-wired-history-dedup-pending",
        "replacements":replacements,"replacement_counts":counts,"inverse_matches_source":True,
        "caller":"Monitor ordinary indexed type9 path API after shared prefix",
        "owner":"same O_WRK plus actual room POS/live SYS flags/RNG/fade",
        "terminal_lookahead":{"policy":"authored-loop-entry-angle-only-when-POS15-is-absent",
            "caller":"post-increment ct0=14/spd0 read, before xn comparison and source wrap7",
            "extent":"exactly15 positions uses actual POS7 angle; real POS15 and all ordinary reads stay strict",
            "deviation":"deterministic completion, not PS2 out-of-range alias parity"},
        "remaining":"runtime/float rounding and historical dedup"})
    # Scalar ordinary controllers execute on the same source O_WRK as boxes.
    # Preserve signed-add boundaries at the reached expression, never preflight
    # or wrap source signed overflow into fabricated state.
    for name in ("bhObj002", "bhObj003", "bhObj011"):
        old = function(source("src/ps2/veronica/prog/objitm.c"), name)
        new = old
        if name == "bhObj002":
            before = "op->ay += (int)(182.04445f * (0.5f * op->aspd)) & 0xFFFF;"
            after = "op->ay = recvx_actor_item_pulse_add(op->ay, (int)(182.04445f * (0.5f * op->aspd)) & 0xFFFF);"
            if new.count(before) != 1: raise ValueError("bhObj002 source addition drift")
            new = new.replace(before, after, 1)
        elif name == "bhObj003":
            before, after = "op->ct0 += 1024;", "op->ct0 = recvx_actor_item_pulse_add(op->ct0, 1024);"
            if new.count(before) != 1: raise ValueError("bhObj003 source addition drift")
            new = new.replace(before, after, 1)
        inverse = new.replace(after, before, 1) if name != "bhObj011" else new
        if inverse != old: raise ValueError(name + " inverse drift")
        record(name, old, new)
        receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
            "scalar_add_replacement": [before, after] if name != "bhObj011" else [],
            "classification":"complete-source-production-wired-history-dedup-pending",
            "caller":"Monitor indexed ordinary pass -> recvx_room_actor_graph_scalar_object_index",
            "owner":"actual room source O_WRK scalar; derived room root/O_WORK tail",
            "inverse_matches_source":True,
            "remaining":"historical body dedup; full typed ObjItm/list and runtime validation"})
    # Rotating push uses the original object and player controllers as one family.
    parts.append("static void recvx_actor_player_set_flag(unsigned int *, unsigned int);")
    parts.append("int recvx_actor_run_turntable(void);")
    old = function(object_source, "bhObj007")
    replacements = [
        ("njDistanceP2L((NJS_POINT3*)&plp->px, &lin, &ps0);", "recvx_actor_wall_distance((NJS_POINT3*)&plp->px, &lin, &ps0);"),
        ("PEXP0_F(72)", "((EXP_WORK*)plp->exp0)->spx"),
        ("PEXP0_F(80)", "((EXP_WORK*)plp->exp0)->spz"),
        ("op->ct0++;", "op->ct0 = recvx_actor_item_pulse_add(op->ct0, 1);"),
        ("if ((plp->mode2 == 3) || (plp->mode2 == 4) || (plp->mode2 == 5))",
         "if ((plp->mode2 == 3) || (plp->mode2 == 4) || (plp->mode2 == 5) || recvx_actor_run_turntable())"),
        ("ABS((short)op->ay)", "ABS(recvx_actor_clpn_short(op->ay))"),
        ("bhStFlg(sys->ev_flg, 2);", "recvx_actor_player_set_flag(recvx_actor_player_event_flags(2u), 2);")]
    new, counts = old, []
    for before, after in replacements:
        count = new.count(before)
        if not count: raise ValueError("bhObj007 source seam drift: " + before)
        counts.append(count); new = new.replace(before, after)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count: raise ValueError("bhObj007 inverse count drift")
        inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("bhObj007 inverse drift")
    record("bhObj007", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired-history-dedup-pending",
        "replacements":replacements,"replacement_counts":counts,"inverse_matches_source":True,
        "caller":"Monitor indexed ordinary type7 after original status/backup prefix",
        "owner":"same room O_WRK and current player BH_PWORK/EXP0; live event flag2",
        "remaining":"natural interaction, motion, return/load/freeze and numeric parity"})
    # Pushable object/player family. All controller bodies are pinned source;
    # native arrays are bounded at the host entry before original allocations.
    parts.append("typedef struct { float x,y; } NJS_POINT2;\nint njCollisionCheckBS(NJS_BOX *box,NJS_SPHERE *sphere);\n")
    for name in ("bhCheckInnerP4", "bhCheckInnerTriangle2", "bhCheckBox2Box", "bhCheckWallType2", "bhCheckWall2Box"):
        old = extract(collision, name)
        if name == "bhCheckWall2Box":
            # The checked caller rejects triangle ids outside 0..3; MSVC
            # cannot infer the exhaustive original switch from that guard.
            parts.append("#pragma warning(push)\n#pragma warning(disable:4701)")
        record(name, old, old)
        receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/hitchk.c",
            "classification":"complete-source-production-wired", "caller":"bhObj001 box collision family",
            "owner":"room source O_WRK and shared authoritative ATR arrays"})
        if name == "bhCheckWall2Box": parts.append("#pragma warning(pop)")
    old = extract(math_source, "njCollisionCheckBS")
    record("njCollisionCheckBS", old, re.sub(r"\b(Float|Int|Bool)\b",
        lambda m: "float" if m[0] == "Float" else "int", old))
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/ps2_NaColi.c",
        "classification":"complete-source-production-wired", "caller":"bhCheckWallType2",
        "owner":"call-local source sphere/box values"})
    old = function(source("src/ps2/veronica/prog/objitm.c"), "bhObj001")
    record("bhObj001", old, old)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired", "caller":"Monitor post-player object pass -> recvx_room_actor_graph_boxes",
        "owner":"room source objects + SYS mwalp/metcp/mflrp; host views derived"})
    # RM4020's large container is the original type-8 controller.  Keep its
    # complete dynamic-wall body and adapt only the native wall append/root
    # joint seams; the room owner supplies the actual object O_WORK array.
    old = function(source("src/ps2/veronica/prog/objitm.c"), "bhObj008")
    new = old.replace("        op->ct0 = sys->mwal_n++;\n        \n        hp = &sys->mwalp[op->ct0];",
        "        op->ct0 = sys->mwal_n;\n        hp = recvx_actor_dansa_append();")
    if new == old:
        raise ValueError("bhObj008 append seam drift")
    new = new.replace("hp->px = op->mlwP->owP->mtx[12] - 6.0f;",
        "hp->px = (*recvx_actor_model_joint_matrix(op->mlwP, 0))[12] - 6.0f;")
    new = new.replace("hp->py = op->mlwP->owP->mtx[13];",
        "hp->py = (*recvx_actor_model_joint_matrix(op->mlwP, 0))[13];")
    new = new.replace("hp->pz = op->mlwP->owP->mtx[14] - 11.0f;",
        "hp->pz = (*recvx_actor_model_joint_matrix(op->mlwP, 0))[14] - 11.0f;")
    if new.count("recvx_actor_model_joint_matrix(op->mlwP, 0)") != 3:
        raise ValueError("bhObj008 root joint seam drift")
    inverse = new.replace("        op->ct0 = sys->mwal_n;\n        hp = recvx_actor_dansa_append();",
        "        op->ct0 = sys->mwal_n++;\n        \n        hp = &sys->mwalp[op->ct0];")
    inverse = inverse.replace("(*recvx_actor_model_joint_matrix(op->mlwP, 0))[12]", "op->mlwP->owP->mtx[12]")
    inverse = inverse.replace("(*recvx_actor_model_joint_matrix(op->mlwP, 0))[13]", "op->mlwP->owP->mtx[13]")
    inverse = inverse.replace("(*recvx_actor_model_joint_matrix(op->mlwP, 0))[14]", "op->mlwP->owP->mtx[14]")
    if inverse != old:
        raise ValueError("bhObj008 adaptation inverse drift")
    record("bhObj008", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired", "inverse_matches_source":True,
        "caller":"Monitor object collision pass -> RM4020 type8 container owner",
        "adaptation_spans":[["sys->mwal_n++","recvx_actor_dansa_append"],
                             ["op->mlwP->owP->mtx[12..14]","recvx_actor_model_joint_matrix"]],
        "owner":"same room O_WRK, room model O_WORK root, SYS mwalp dynamic-wall table"})
    # Type12 shares the actual dynamic wall allocator and persistent O_WORK.
    old = function(source("src/ps2/veronica/prog/objitm.c"), "bhObj012")
    replacements = [
        ("op->ct0 = sys->mwal_n++;", "op->ct0 = sys->mwal_n;"),
        ("hp = &sys->mwalp[op->ct0];", "hp = recvx_actor_dansa_append();"),
        ("rom->grand[hp->flr_no + 2]", "recvx_actor_wall_floor(hp->flr_no)"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != (2 if before.startswith("hp =") else 1):
            raise ValueError("bhObj012 reached allocation seam drift")
        new = new.replace(before, after, 1)
    for component in (12, 13, 14):
        before = "op->mlwP->owP->mtx[" + str(component) + "]"
        after = "(*recvx_actor_model_joint_matrix(op->mlwP, 0))[" + str(component) + "]"
        if new.count(before) != 1: raise ValueError("bhObj012 root seam drift")
        new = new.replace(before, after, 1)
        replacements.append((before, after))
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before, 1)
    if inverse != old: raise ValueError("bhObj012 inverse drift")
    record("bhObj012", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/objitm.c",
        "classification":"complete-source-production-wired-history-dedup-pending",
        "caller":"Monitor per-index type12 -> room box range -> source controller",
        "owner":"actual source O_WRK + shared SYS mwalp + actual model O_WORK",
        "replacements":replacements,"inverse_matches_source":True,
        "remaining":"historical body dedup; full typed caller/list; runtime validation"})
    parts.append("/* bhObj008 is emitted once below with its source-controller registration. */")
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))")
    parts.append("static void StartVibrationEx(int attribute,int pattern) { recvx_actor_push_vibration(attribute,pattern); }")
    old = function(player, "bhCPM2_act_psh")
    new = old.replace("float* trsz;", "RecvxPlayerTransZView trsz;").replace(
        "bhGetTransZ(", "recvx_actor_player_trans_z_track(").replace(
        "trsz[(plp->frm_no / 65536) + 1]", "recvx_actor_player_trans_z_sample(trsz, (plp->frm_no / 65536) + 1)").replace(
        "*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
    # This translation table already has a declaration in later firearm code.
    trs = re.search(r"char PlyTrsZ\[6\]\[3\].*?};", player, re.S)
    parts.append("static " + trs[0])
    info = re.search(r"float PlyInfo\[4\]\[2\].*?};", player, re.S)
    parts.append("static " + info[0])
    record("bhCPM2_act_psh", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/player.c",
        "classification":"complete-source-production-wired", "caller":"recvx_player_basic_frame -> recvx_room_actor_graph_push",
        "owner":"same BH_PWORK/EXP_WORK/head/installed player motion + transZ; single host motion tick"})
    old = function(player, "bhCPM2_act_rpsh")
    replacements = [
        ("ayn = plp->ay;", "ayn = recvx_actor_clpn_short(plp->ay);"),
        ("(short)((short)plp->ayp - ayn)", "recvx_actor_clpn_short((int)recvx_actor_clpn_short(plp->ayp) - ayn)"),
        ("ABS((short)plp->ayp - ayn)", "ABS((int)recvx_actor_clpn_short(plp->ayp) - ayn)"),
        ("plp->mnwP = sys->rmthp;", "plp->mnwP = recvx_actor_rotating_push_bank();"),
        ("(plp->mnwP[plp->mtn_no].frm_num - 1) * 65536", "recvx_actor_rotating_push_last_frame()"),
        ("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")]
    new, counts = old, []
    for before, after in replacements:
        count = new.count(before)
        if not count: raise ValueError("rotating push source seam drift: " + before)
        counts.append(count); new = new.replace(before, after)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count: raise ValueError("rotating push inverse count drift")
        inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("rotating push inverse drift")
    record("bhCPM2_act_rpsh", old, new)
    receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/player.c",
        "classification":"complete-source-production-wired-history-dedup-pending",
        "replacements":replacements,"replacement_counts":counts,"inverse_matches_source":True,
        "caller":"player basic mode22 -> shared push bridge -> original rotating push",
        "owner":"same player BH_PWORK/EXP/head; actual room motion and mnwPb restoration; one motion tick",
        "remaining":"natural push/cancel/completion, room motion asset and audio parity"})
    parts.append("#undef EXP1_I")
    push = function(player, "bhCPM2_act_wlk")
    start = push.index("if ((plp->psh_ct > 5)")
    end = push.index("bhCheckPlayerKegaMotion", start)
    record("bhCPM2_act_wlk/push-entry", push[start:end],
        "void recvx_raw_player_push_entry(void) {\n" + push[start:end] + "\n}")
    start = control.index("if (expw->arn != expw->arp)")
    end = control.index("bhCheckFloorP(plp);", start)
    tail = control[start:end]
    # Both callers consume the same original wall range. The ordinary push
    # bridge retains its existing contact owner; script reaches the original
    # player contact gate after its own single motion/probe prefix.
    wall_start = tail.index("        fsnd = plp->flg;")
    wall_old = tail[wall_start:]
    record("bhControlPlayer/shared-wall-collision", wall_old,
        "void recvx_raw_player_wall_collision(void) { EXP_WORK *expw=(EXP_WORK*)plp->exp0; unsigned int fsnd, stf_bk; int bhit; NJS_POINT3 bps;\n" + wall_old + "\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c",
        "inverse_matches_source":True,"complete":False,
        "caller":"ordinary push or script after one body probe",
        "owner":"same BH_PWORK/EXP0 and shared WallEx/SYS collision owner",
        "remaining":"floor/head/full player sequencing and runtime"})
    enemy_gate = "        if ((plp->flg & 0x8)) \n        {\n            bhCheckEnemies(plp);\n        }"
    if tail[:wall_start].count(enemy_gate) != 1:
        raise ValueError("Player collision contact gate drift")
    push_prefix = tail[:wall_start].replace(enemy_gate, "", 1)
    record("bhControlPlayer/push-collision", control[start:end],
        "void recvx_raw_player_push_collision(void) { EXP_WORK *expw=(EXP_WORK*)plp->exp0;\n" + push_prefix + "        recvx_raw_player_wall_collision();\n}")
    script_start = tail.index(enemy_gate)
    script_old = tail[script_start:]
    script_prefix = tail[script_start:wall_start]
    if script_prefix + wall_old != script_old:
        raise ValueError("Script collision shared range inverse drift")
    record("bhControlPlayer/script-collision", script_old,
        "void recvx_raw_player_script_collision(void) {\n" + script_prefix + "        recvx_raw_player_wall_collision();\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c",
        "inverse_matches_source":True,"complete":False,
        "shared_wall_sha256":hashlib.sha256(wall_old.encode()).hexdigest(),
        "caller":"source script controller/turn/motion/probe -> contact/wall once",
        "owner":"same player/enemy source work and actual room/dynamic ATR owner",
        "remaining":"floor/head/full player sequencing and runtime"})
    # Player firearm raise/hold/lower family uses the same authoritative
    # BH_PWORK, EXP_WORK, enemy capsules and visibility services as combat.
    # Do not replace unavailable firing/reload/scope services with success.
    declaration = re.search(r"const unsigned short PlMtnWpn\[5\].*?};", player, re.S)
    parts.append("static " + declaration[0])
    declaration = re.search(r"EF_WORK WpnEffTab\[23\]\[4\].*?};", player, re.S)
    parts.append("static " + declaration[0])
    parts.append(r'''
#undef cam
#define cam (recvx_actor_source_active->effect_camera)
#define ply (*plp)
#define bhCheckBullet recvx_actor_player_check_bullet
#define bhCountBullet recvx_actor_player_count_bullet
#define bhSearchBullet recvx_actor_player_search_bullet
#define bhSetGunFire recvx_actor_player_set_gun_fire
#define CallPlayerWeaponSeEx recvx_actor_player_weapon_sound
#define bhCkFlg recvx_actor_player_check_flag
#define bhStFlg recvx_actor_player_set_flag
#define bhCrFlg recvx_actor_player_clear_flag
#define bhSetWaterSplash recvx_actor_player_water_splash
#define bhCPM2_SearchPch recvx_actor_player_search_pouch
static short bhCheckBullet(void);
static int bhCountBullet(void);
static int bhSearchBullet(void) {
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (s && !recvx_inventory_weapon_matches(s->player_inventory, (unsigned)s->player.wpnr_no))
        return 0;
    RecvxInventoryReloadWork work = {s ? s->player_inventory : NULL, 16,
        (uint8_t)(s ? s->system.gm_mode : 0),
        (uint8_t)((s && (s->system.gm_flg & 0x8000000u)) ? 10u : 8u), 0, 0,
        s ? s->system.gm_flg : 0, s ? s->system.st_flg : 0, s ? s->player_inventory_check_flags : 0};
    if (recvx_ps2_inventory_reload_search(&work))
        recvx_actor_source_require("player.firearm.reload-search");
    return work.result ? 1 : 0;
}
static void bhSetGunFire(BH_PWORK *p,int w,int n,int h,int a) { recvx_actor_player_emit(p,w,n,h,a,0); }
#define bhSetYakkyou recvx_actor_player_set_casing
static void bhSetYakkyou(BH_PWORK *p,int w,int n,int h,int a) { recvx_actor_player_emit(p,w,n,h,a,1); }
static void CallPlayerWeaponSeEx(NJS_POINT3 *p,unsigned a,int b) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->player_weapon_sound || s->player_weapon_sound(s->player_weapon_context,a,(unsigned)b,(const float *)p))
        recvx_actor_source_require("player.firearm.weapon-sound");
}
#define bhCheckL2Wall recvx_actor_player_line_wall
#define bhCheckWallAttrB89 recvx_actor_player_wall_attribute
#define bhCheckGunAtari recvx_actor_player_gun_hit
int bhCheckGunAtari(GA_WORK *shot);
#define bhSetGunSplash recvx_actor_player_gun_splash
#define bhSetEffGunSpark recvx_actor_player_gun_spark
static void bhSetEffGunSpark(NJS_POINT3 *p,NJS_POINT3 *v,unsigned a,unsigned b,int type) {
    recvx_actor_player_spark((const float *)p,(const float *)v,a,b,type);
}
#define bhSetExplosion recvx_actor_player_gun_explosion
static void bhSetExplosion(NJS_POINT3 *p) { recvx_actor_source_require("player.firearm.explosive-wall"); }
static void bhSetWaterSplash(BH_PWORK *p,int a,int b,float x,float y,float z) { recvx_raw_bhSetWaterSplash(p,a,b,x,y,z); }
static void bhCPM2_SearchPch(void);
static void bhCPM2_act_atk(void);
''')
    # Complete original bit helpers consume the checked live event-flag span.
    # Monitor137 also reaches the original clear helper during zoom-out.
    for name in ("bhCkFlg", "bhStFlg", "bhCrFlg"):
        old = function(source("src/ps2/veronica/prog/flag.c"), name)
        new = "static " + old
        record(name, old, new)
        receipts[-1].update({"complete": True,
            "source_file": "src/ps2/veronica/prog/flag.c",
            "generated_symbol": {"bhCkFlg":"recvx_actor_player_check_flag","bhStFlg":"recvx_actor_player_set_flag","bhCrFlg":"recvx_actor_player_clear_flag"}[name],
            "declaration_adaptation": "static; existing family macro gives private host symbol",
            "caller": "bhCPM2_act_wpn/bhCPM2_act_atk/bhCPM2_act_atk_pch" if name == "bhCkFlg" else "bhCPM2_act_wpn",
            "owner": "live Monitor SYS event_flags checked at original source operand"})
    # Reload is a continuous source action, not a menu-side bullet search.
    # Keep its authored frame/effect/audio ordering and route only the native
    # effect allocator through the existing actor owner.
    magazine = function(source("src/ps2/veronica/prog/pwksub.c"), "bhSetMagazine")
    magazine_cursor = ("sys->mg_ct", "(*recvx_actor_magazine_cursor())")
    if magazine.count(magazine_cursor[0]) != 3:
        raise ValueError("Magazine cursor owner operand drift")
    adapted_magazine = magazine.replace(*magazine_cursor)
    if adapted_magazine.replace(magazine_cursor[1], magazine_cursor[0]) != magazine:
        raise ValueError("Magazine cursor inverse drift")
    record("bhSetMagazine", magazine, "static " + adapted_magazine)
    receipts[-1].update(shared_magazine_cursor_replacement=magazine_cursor,
        shared_magazine_cursor_owner="session SYS scalar in the bound effect pool",
        shared_magazine_cursor_inverse=True)
    reload = function(player, "bhCPM2_act_rld")
    retire_before = re.search(r" {32}if \(.*eff\[j\]\.flr_no.*\n {32}\{\n"
                              r" {36}eff\[j\]\.flg = 0;\n {32}\}", reload)
    if retire_before is None or reload.count(retire_before[0]) != 1:
        raise ValueError("Reload casing retirement operand drift")
    retire_after = "                                recvx_actor_retire_reload_casing((unsigned)j);"
    adapted_reload = reload.replace(retire_before[0], retire_after, 1)
    if adapted_reload.replace(retire_after, retire_before[0], 1) != reload:
        raise ValueError("Reload casing retirement inverse drift")
    record("bhCPM2_act_rld", reload, "static " + adapted_reload)
    receipts[-1].update(casing_retirement_replacement=[retire_before[0], retire_after],
        casing_retirement_inverse=True,
        casing_retirement_owner="original ascending scan resolves each actual shared slot owner")
    scope = extract(source("src/ps2/veronica/prog/playpch2.c"), "bhCPM2_act_scp")
    if hashlib.sha256(scope.encode()).hexdigest() != "9611b4fe71c961cd60698c70ba9192fa5def531b7dd2727568ff912492be5356":
        raise ValueError("PS2 player scope source drift")
    scope_replacements = [
        ("void bhCPM2_act_scp()", "static void bhCPM2_act_scp(void)"),
        ("    switch (plp->mode3)", "    recvx_actor_player_scope_admit();\n\n    switch (plp->mode3)"),
        ("((SYS_WORK*)plp)->itm[95]", "plp->frm_mode"),
        ("cam.ax = cam.axp = cam.pe_ax = 0;", "recvx_actor_player_scope_reset_pitch();"),
        ("cam.ppers =", "*recvx_actor_player_scope_perspective() ="),
        ("StartVibrationEx(", "recvx_actor_player_scope_vibration("),
        ("bhStFlg(sys->ev_flg, 75);\n                }",
         "bhStFlg(recvx_actor_player_event_flags(75u), 75);\n                }\n                break;"),
        ("plp->mode3++;\n    case 1:", "plp->mode3++;\n        /* fall through */\n    case 1:"),
        ("    case 3:\n", "        /* fall through */\n    case 3:\n"),
        ("    GA_WORK gap;", "    GA_WORK gap = {0};"),
        ("&plp->mlwP->owP[5].mtx", "recvx_actor_model_joint_matrix(plp->mlwP, 5)"),
        ("&plp->mlwP->owP[9].mtx", "recvx_actor_model_joint_matrix(plp->mlwP, 9)"),
        ("(NJS_POINT3*)recvx_actor_model_joint_matrix(plp->mlwP, 9)[12]", "(NJS_POINT3*)&(*recvx_actor_model_joint_matrix(plp->mlwP, 9))[12]"),
        ("plp->mlwP->owP[5].mtx[", "(*recvx_actor_model_joint_matrix(plp->mlwP, 5))["),
    ]
    adapted = scope
    for before, after in scope_replacements:
        if before not in adapted:
            raise ValueError("PS2 scope operand drift: " + before)
        adapted = adapted.replace(before, after)
    inverse = adapted
    for before, after in reversed(scope_replacements):
        inverse = inverse.replace(after, before)
    if inverse != scope:
        raise ValueError("PS2 player scope inverse drift")
    record("bhCPM2_act_scp", scope, adapted)
    receipts[-1].update(source_file="src/ps2/veronica/prog/playpch2.c", complete=True,
        inverse_matches_source=True, replacements=scope_replacements, caller="bhCPM1_act_atk mode71",
        owner="live BH_PWORK, EXP_WORK, camera, point flags and existing weapon services")
    knife_recoil = function(player, "bhCPM2_act_knf")
    declaration = ("void bhCPM2_act_knf()", "static void bhCPM2_act_knf(void)")
    if knife_recoil.count(declaration[0]) != 1:
        raise ValueError("PS2 knife recoil declaration drift")
    record("bhCPM2_act_knf", knife_recoil, knife_recoil.replace(*declaration),
           replacements=[declaration])
    receipts[-1].update(source_file="src/ps2/veronica/prog/player.c", complete=True,
        caller="bhCPM1_act_atk mode72",
        owner="same player action BH_PWORK, EXP0, installed knife motion and source Pad")
    pouch_source = source("src/ps2/veronica/prog/playpch.c")
    pouch_names = ("MixSetToJointRot", "GetOneObjectMotion", "SetOneObjectMotion",
                   "bhSearchEnemy", "SetLockOnDirection", "CheckGunHit",
                   "bhCPM2_act_suw_pch", "bhCPM2_act_wsc_pch", "bhCPM2_act_atk_pch",
                   "bhCPM2_SearchPch", "PlyPchMain")
    for name in pouch_names:
        declaration = extract(pouch_source, name).split("{", 1)[0].strip()
        if not declaration.startswith("static ") and name != "PlyPchMain":
            declaration = "static " + declaration
        parts.append(declaration + ";")
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))\n"
                 "#define PEXP0_I(o) (*(int*)(plp->exp0+(o)))\n"
                 "#define lcmat (recvx_actor_source_active->pouch_matrices)")
    # Angle-order conversion is already adopted with the Motion.c family.
    for name in pouch_names:
        old = extract(pouch_source, name)
        new = old
        if not new.startswith("static ") and name != "PlyPchMain":
            new = "static " + new
        if name == "SetLockOnDirection":
            new = new.replace("return (int)topP;", "return topP != NULL;")
        if name == "GetOneObjectMotion":
            new = new.replace("    int flp;", "    recvx_actor_player_pouch_motion(ewP, obj_no);\n    int flp;")
            # Motion.c and playpch.c originally have separate translation
            # units. Preserve the pouch-local table when combining them,
            # without shadowing Motion.c's file-scope NormalTbl under /WX.
            if len(re.findall(r"\bNormalTbl\b", new)) != 2:
                raise ValueError("GetOneObjectMotion local route table drift")
            new = re.sub(r"\bNormalTbl\b", "recvx_pouch_normal_table", new)
            new = new.replace("rutP = recvx_pouch_normal_table;", "rutP = (char*)recvx_pouch_normal_table;")
        if name == "SetOneObjectMotion":
            new = new.replace("*srcP = 32768 + *srcP++;", "*srcP = 32768 + *srcP; srcP++;")
            new = new.replace("*srcP = 32768 + *++srcP;", "srcP++; *srcP = 32768 + *srcP;")
            new = new.replace("static int tmpS[3], tmpD[3];", "int tmpS[3], tmpD[3];")
        if name == "bhSearchEnemy":
            new = new.replace("    ewP = ene;", "    recvx_actor_player_pouch_targets();\n    ewP = ene;")
            new = new.replace("                    lstP->dir =",
                '                    if (lstP == ppP->SchLst + 64) recvx_actor_source_require("player.firearm.pouch-target-capacity");\n                    lstP->dir =')
        if name == "CheckGunHit":
            new = new.replace("static GA_WORK gap;", "#define gap (recvx_actor_source_active->pouch_shot)")
            new += "\n#undef gap\n"
        record(name, old, new)
    parts.append("#undef EXP1_I\n#undef PEXP0_I\n#undef lcmat")
    for name in ("bhCheckBullet", "bhCountBullet"):
        old = extract(weapon, name)
        # Borrow the actual S_WORK inventory; do not copy ammo into another owner.
        read_slot = "    iw = swork.pip[0];"
        if old.count(read_slot) != 1:
            raise ValueError(name + " equipment read drift")
        new = old.replace(read_slot,
            "    if (!recvx_inventory_weapon_matches(swork.pip, (unsigned)plp->wpnr_no)) return 0;\n" + read_slot)
        record(name, old, "static " + new.replace("swork.pip", "recvx_actor_source_active->player_inventory"))
    for name in ("EneDamMid", "EneDamFar"):
        parts.append(re.search(r"^const short " + name + r"\[31\]\[22\]\s*=\s*\{.*?\};", weapon, re.M | re.S)[0])
    for filename, names in (("njplus.c", ("npCollisionCheckCCEx", "npDistanceP2C", "npCollisionCheckSC")),
                            ("pwksub.c", ("bhCheckL2Wall",)),
                            ("hitchk.c", ("bhCheckWallAttrB89",)),
                            ("weapon.c", ("bhCheckCapCol2Capsule", "bhSetGunSplash", "bhCheckGunAtari", "bhCheckKnifeAtari"))):
        for name in names:
            old = extract(source("src/ps2/veronica/prog/" + filename), name)
            new = old
            if name == "npCollisionCheckSC":
                new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
            if name == "bhCheckCapCol2Capsule":
                new = new.replace("cpcl = pp->cpcl;", """if (pp->id==11u) {
        NJS_POINT3 contact;
        if(!npCollisionCheckCCEx(cap,&pp->watr,&contact))return -1;
        npDistanceP2C(&contact,&pp->watr,hps);
        return 0;
    }
    cpcl = pp->cpcl;""")
                new = new.replace("if (jnt_a == jnt_b)",
                    "jnt_a = recvx_actor_player_gun_joint(pp, jnt_a);\n"
                    "        jnt_b = recvx_actor_player_gun_joint(pp, jnt_b);\n"
                    "        if (jnt_a == jnt_b)")
            if name == "bhCheckGunAtari":
                # Aimed shots already have a fully resolved 3D origin and
                # segment. Do not lower it again or reject steep contacts
                # using only the horizontal projected angle.
                new = new.replace("if (((gap->at_flg & 0x4)) && ((wp_flg & 0x5000)))",
                    "if (!recvx_actor_source_active->shoulder_aim && (gap->at_flg & 4) && (wp_flg & 0x5000))")
                new = new.replace("if (!(wp_flg & 0x20000000))",
                    "if (!(wp_flg & 0x20000000) && !recvx_actor_source_active->shoulder_aim)")
                if new.count("} while (FALSE);") != 1 or new.count("!recvx_actor_source_active->shoulder_aim") != 2:
                    raise ValueError("Review bullet loop and shoulder guards")
                # walhit/id and the weapon flag guard the matching pointer,
                # contact and joint writes. Preserve the guarded exits from the single-pass loop.
                parts.append("#pragma warning(push)\n#pragma warning(disable:4701 4703 4702)")
                new = new.replace("static int igct;", "#define igct (recvx_actor_source_active->gun_impact_count)")
                # Non-capsule weapons never consume jno; avoid an indeterminate
                # scalar read in the decompiled unconditional jno=kno copy.
                new = new.replace("jno = kno;", "if (wp_flg & 0x8) jno = kno;")
                new = new.replace("wno = gap->wpn_no;", "recvx_actor_player_gun_validate(gap);\n    wno = gap->wpn_no;")
                for table in ("EneDamNear", "EneDamMid", "EneDamFar"):
                    new = new.replace(table + "[pp->id][wno]", table + "[pp->id][recvx_actor_gun_damage_weapon(wno)]")
                # Both piercing and nearest-target branches, three ranges:
                # roll after each real damage write, never per frame/trigger.
                for table in ("EneDamNear", "EneDamMid", "EneDamFar"):
                    needle = "pp->dam[kno] += " + table + "[pp->id][recvx_actor_gun_damage_weapon(wno)];"
                    if new.count(needle) != 2:
                        raise ValueError("Bullet critical hit source drift: " + table)
                    new = new.replace(needle, needle + "\n            recvx_actor_bullet_critical(pp, " + table + "[pp->id][recvx_actor_gun_damage_weapon(wno)]);")
                new += "\n#undef igct\n"
                new = new.replace("rand()", "recvx_actor_source_rand()")
            if name == "bhCheckKnifeAtari":
                knife_replacements = [
                    ("void bhCheckKnifeAtari(", "void recvx_raw_bhCheckKnifeAtari("),
                    ("((BH_PWORK*)pp->lkwkp)->stflg", "recvx_actor_parent_status(pp)"),
                    ("npCollisionCheckCC(&cap, &pp->watr) != 0",
                     "(recvx_actor_knife_target_capsule(pp), npCollisionCheckCC(&cap, &pp->watr) != 0)"),
                    ("(int)pp->mlwP->obj_num", "recvx_actor_player_gun_model_count(pp)"),
                    ("                    sca.x = gap->px",
                     "                    (void)recvx_actor_player_gun_joint(pp, j);\n                    sca.x = gap->px"),
                    ("EneDamNear[pp->id][gap->wpn_no]", "recvx_actor_knife_target_damage(pp, kno)"),
                    ("sys->ef.px = ps.x + ((-rand()", "sys->ef.px = ps.x + ((-recvx_actor_source_rand()"),
                    ("sys->ef.pz = ps.z + ((-rand()", "sys->ef.pz = ps.z + ((-recvx_actor_source_rand()"),
                ]
                for before, after in knife_replacements:
                    if old.count(before) != 1:
                        raise ValueError("Knife contact operand drift: " + before)
                    new = new.replace(before, after)
                record(name, old, new, replacements=knife_replacements)
                receipts[-1].update(source_file="src/ps2/veronica/prog/weapon.c", complete=True,
                    caller="bhControlPlayer after bhCalcModel and inside KnfAtrTab window",
                    owner="shared actor collision, damage, SYS.ef, sound and SPQ owners")
                continue
            if name == "npCollisionCheckSC":
                record(name, old, new, replacements=(("npCollisionCheckSC(", "recvx_raw_npCollisionCheckSC("),))
                receipts[-1].update(complete=True, source_file="src/ps2/veronica/prog/njplus.c",
                                    generated_symbol="recvx_raw_npCollisionCheckSC",
                                    classification="complete-source-production-wired",
                                    caller="Enemy attack and collision queries via npCollisionCheckSC",
                                    owner="Caller-owned sphere and capsule, borrowed for the original geometry test")
            else:
                record(name, old, new)
            if name == "bhCheckGunAtari":
                receipts[-1]["generated_symbol"] = "recvx_gun_contact"
                parts.append("int bhCheckGunAtari(GA_WORK *shot) { return recvx_gun_contact(shot, NULL); }")
                parts.append("#pragma warning(pop)")
    # USA retail SLUS_201.84 0x1ea218/21c/228 and 0x1ea388 prove
    # these fields belong to the laser O_WRK reached through EXP0[0].
    # The decompilation incorrectly applies both offsets to the 104-byte EXP0.
    old = extract(alfred, "bhEne16_MV02")
    new = old
    replacements = [
        ("(int)((BH_PWORK*)EXP0_I(0x3D4))", "recvx_actor_alfred_effect(epw)->ct0"),
        ("(ATR_WORK*)(BH_PWORK*)EXP0_I(0x2F0)", "recvx_actor_alfred_wall(epw)"),
        ("(*(BH_PWORK**)epw->exp0)", "recvx_actor_alfred_effect(epw)"),
        ("(BH_PWORK*)EXP0_I(0x0)", "recvx_actor_alfred_effect(epw)"),
        ("owp = plp->mlwP->owP;", "owp = recvx_actor_alfred_player_nodes();"),
        ("epw->mlwP->owP->mtx", "recvx_actor_alfred_root(epw)->mtx"),
        ("epw->mlwP->objP->ang", "recvx_actor_alfred_angles(epw)"),
        ("bhSetEffGunSpark(&pos, &v,", "recvx_actor_player_spark((const float *)&pos, (const float *)&v,"),
        # Native completion: spark v points back to the shooter; GA_WORK stores
        # incoming bullet travel, which bhSetGunSplash negates for outward debris.
        # Retail leaves these fields unwritten; this is an intentional local fix.
        ("bhSetGunSplash(&gap, &pos, hp->prm0);",
         "gap.vx = -v.x;\n                    gap.vy = -v.y;\n                    gap.vz = -v.z;\n                    bhSetGunSplash(&gap, &pos, hp->prm0);"),
        ("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)"),
    ]
    # Unique tokens retain a reversible source mapping when distinct PS2
    # pointer spellings project to the same checked native owner.
    for index, (before, after) in enumerate(replacements):
        if before not in new: raise ValueError("Alfred MV02 seam drift: " + before)
        new = new.replace(before, "RECVX_MV02_SEAM_" + str(index) + "_END")
    inverse = new
    for index, (before, after) in enumerate(replacements):
        inverse = inverse.replace("RECVX_MV02_SEAM_" + str(index) + "_END", before)
    if inverse != old: raise ValueError("Alfred MV02 inverse drift")
    for index, (before, after) in enumerate(replacements):
        new = new.replace("RECVX_MV02_SEAM_" + str(index) + "_END", after)
    if "EXP0_I(0x0)" in new or "EXP0_I(0x3D4)" in new or "EXP0_I(0x2F0)" in new:
        raise ValueError("Alfred MV02 raw pointer remained")
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))")
    record("bhEne16_MV02", old, new)
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/en16.c",
        "classification":"source-production-wired-partial-service-closure",
        "complete":False,"replacements":replacements,"inverse_matches_source":True,
        "caller":"bhControlEnemy ID16 -> original Move -> MV02",
        "owner":"same BH_PWORK/104-byte history/generation-authenticated laser O_WRK",
        "evidence":"SLUS_201.84 sha256 d3e3e77da56e3af5f2048f506d70d51dd88bdb45de0ac535b80ccb92f74d2b12; standard LW chains 1ea218/21c/228,1ea388",
        "native_completion":"Initialize GA_WORK incoming direction as -spark v; reuse original splash material/allocation path. User-authorized deterministic completion, not PS2 stack parity",
        "remaining":"natural missed-shot/stair progression, return/Load and visual parity remain bounded runtime acceptance"})
    parts.append("#undef EXP0_I")
    old = function(weapon, "bhCheckBombAtari")
    new = old.replace("bhCheckBombAtari(", "recvx_raw_bhCheckBombAtari(", 1)
    # Preserve the original four mode bytes without an aliasing int store.
    new = new.replace("*(int*)&plp->mode0 = 0x20002;",
        "plp->mode0=2; plp->mode1=0; plp->mode2=2; plp->mode3=0;")
    new = new.replace("*(int*)&plp->mode0 = 0x20102;",
        "plp->mode0=2; plp->mode1=1; plp->mode2=2; plp->mode3=0;")
    for amount in ("dmax", "dmin"):
        new = new.replace("plp->hp -= " + amount + ";",
            "recvx_actor_bomb_delta(&plp->hp, -" + amount + ");")
        new = new.replace("pp->dam[kno] += " + amount + ";",
            "recvx_actor_bomb_delta(&pp->dam[kno], " + amount + ");")
    # Model and physical joint admission belong at the actual source operands,
    # after player damage and the current enemy's already published hit prefix.
    bomb_matrix_replacements = [
        ("(int)pp->mlwP->obj_num", "recvx_actor_bomb_model_count(pp)"),
        ("sca.x = pp->dpx - pp->mlwP->owP[j].mtx[12];",
         "recvx_actor_bomb_joint(pp, j);\n                    sca.x = pp->dpx - pp->mlwP->owP[j].mtx[12];"),
    ]
    previous = new
    for before, after in bomb_matrix_replacements:
        if new.count(before) != 1: raise ValueError("Bomb matrix operand drift")
        new = new.replace(before, after, 1)
    inverse = new
    for before, after in reversed(bomb_matrix_replacements):
        inverse = inverse.replace(after, before, 1)
    if inverse != previous: raise ValueError("Bomb matrix operand inverse drift")
    record("bhCheckBombAtari", old, new)
    receipts[-1].update({"bomb_matrix_replacements": bomb_matrix_replacements,
        "bomb_matrix_operand_inverse": True,
        "source_file": "src/ps2/veronica/prog/weapon.c",
        "bomb_matrix_owner": "actual enemy ML_WORK descriptor and allocated O_WORK node; no eager full-table matrix scan",
        "bomb_matrix_failure": "model/storage REQUIRED; nonfinite consumed XYZ INVALID; source player/enemy prefix retained",
        "bomb_matrix_remaining": "scalar/capsule/parent preflight timing, outer frame timing, natural route"})
    light_control = function(source("src/ps2/veronica/prog/light.c"), "bhControlLight")
    light_case = light_control.split("case 101:", 1)[1].split("break;", 1)[0]
    if "lp->ct0 += lp->aspd << 8;" not in light_case or "lp->flg &= ~0x2;" not in light_case:
        raise ValueError("Explosion light101 source drift")
    record("bhControlLight/case101", light_case,
           "void recvx_raw_explosion_light_tick(LGT_WORK *lp,float color[3]) {\n"
           "float fl,r,g,b;\n" + light_case + "\ncolor[0]=r; color[1]=g; color[2]=b;\n}")
    parts.append(re.search(r"typedef struct SC_WORK\s*\{.*?\} SC_WORK;",
        source("include/ps2/veronica/prog/pwksub.h"), re.S)[0])
    for name in ("bhCalcLockEneYR", "bhSearchNearEnemy", "bhSearchNextEnemy"):
        old = function(source("src/ps2/veronica/prog/pwksub.c"), name)
        if name == "bhSearchNearEnemy":
            parts.append("/* epx/epz are assigned together with idx; MSVC does not track that invariant. */\n#pragma warning(push)\n#pragma warning(disable:4701)")
        record(name, old, old)
        if name == "bhSearchNearEnemy":
            parts.append("#pragma warning(pop)")
    for name in ("bhCPM2_act_suw", "bhCPM2_act_wpn", "bhCPM2_act_wre", "bhCPM1_act_atk", "bhCPM2_act_atk"):
        parts.append("void " + name + "(void);")
    # Optimized MSVC can see that unsupported service leaves do not return.
    # Keep the following original statements intact, including partial writes.
    parts.append("#pragma warning(push)\n#pragma warning(disable:4702)")
    for name in ("bhCPM2_act_suw", "bhCPM2_act_wpn", "bhCPM2_act_wre", "bhCPM1_act_atk", "bhCPM2_act_atk"):
        old = function(player, name)
        new = old
        if name == "bhCPM2_act_wpn":
            new = new.replace("bhCPM2_SearchPch(plp, plp->wpnr_no)", "bhCPM2_SearchPch()")
            # Only case 10/19. The outer bhCountBullet still owns the
            # base round, including the PS2 effect pool exhaustion case.
            call = "bhSetEffectTb(eft, &fpsb, NULL, 0);"
            start = new.index("case 19:", new.index("case 10:"))
            end = new.index("case 14:", start)
            if new[start:end].count(call) != 1:
                raise ValueError("crossbow projectile call drift")
            fan = ("{\n                                int extras = recvx_actor_bolt_fire(eft, &fpsb, bn);\n"
                   "                                while (extras-- > 0) bhCountBullet();\n                            }")
            adapted = new[:start] + new[start:end].replace(call, fan) + new[end:]
            if adapted.replace(fan, call) != new:
                raise ValueError("crossbow projectile inverse drift")
            new = adapted
        if name == "bhCPM2_act_atk":
            # Match bhCPM2_act_wpn on repeat attacks. The reload search can
            # mutate the bag, so exclude non-ammo weapons before calling it.
            search = "(!bhCheckBullet()) && (bhSearchBullet() != 0)"
            guarded = "!(WpnTab[plp->wpnr_no].flg & 0x40000000) && " + search
            if new.count(search) != 1 or guarded in new:
                raise ValueError("Repeat attack reload condition drift")
            new = new.replace(search, guarded)
            new = new.replace("njPushMatrix(NULL)", "njPushMatrixEx()")
            new = new.replace("njPopMatrix(1)", "njPopMatrixEx()")
        record(name, old, new)
    parts.append("#pragma warning(pop)")
    entry = function(player, "bhCPM0_action")
    entry = entry[entry.index("if (((sys->pad_on"):entry.index("if (!(plp->flg & 0x10000))")]
    record("bhCPM0_action/firearm-entry", entry,
        "void recvx_raw_player_firearm_entry(void) {\n#define EXP1_I(o) (*(int*)(plp->exp1+(o)))\n" + entry + "\n#undef EXP1_I\n}")
    # Player_controll/131 selects the same source event work as Common24/34.
    # Include entry, steady/turn and backwalk rather than consuming the opcode
    # without its continuous control. Water services keep their required seam.
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))")
    scripted = source("src/ps2/veronica/prog/pl_evt.c")
    parts.append("#pragma warning(push)\n#pragma warning(disable:4702)")
    for name in ("pl_smove00", "pl_smove01", "pl_smove04"):
        old = function(scripted, name)
        record(name, old, old)
    parts.append("#pragma warning(pop)\n#undef EXP1_I")
    parts.append(r'''
static unsigned recvx_script67_target(BH_PWORK *p,unsigned slot) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || p->wpnr_no<0 || p->wpnr_no>=2 || slot<2u || slot>3u ||
       !s->player_expansion || p->exp0!=(unsigned char*)s->player_expansion ||
       s->player_expansion->dmlvl<0 || s->player_expansion->dmlvl>=3)
        recvx_actor_source_require("player.script67.motion-table-row");
    return PlMtnAct[p->wpnr_no][s->player_expansion->dmlvl][slot];
}
static unsigned recvx_script67_frames(BH_PWORK *p,unsigned clip) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || !p->mnwP || clip>=s->player_motion_count ||
       !p->mnwP[clip].datP || p->mnwP[clip].frm_num<2u)
        recvx_actor_source_require("player.script67.motion-frame-owner");
    return p->mnwP[clip].frm_num;
}
static float *recvx_script67_joint(BH_PWORK *p,unsigned node) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || !p->mlwP || !p->mlwP->owP || node>=p->mlwP->obj_num)
        recvx_actor_source_require("player.script67.foot-joint-owner");
    float *matrix=p->mlwP->owP[node].mtx;
    if(!isfinite(matrix[12]) || !isfinite(matrix[14]))
        recvx_actor_source_require("player.script67.foot-joint-position");
    return matrix;
}
static short recvx_script67_short(int value) {
    uint16_t bits=(uint16_t)(uint32_t)value;short result;
    memcpy(&result,&bits,sizeof(result));return result;
}
''')
    for name,slot in (("pl_smove06",2),("pl_smove07",3)):
        old=function(scripted,name)
        target="PlMtnAct[plp->wpnr_no][((EXP_WORK*)plp->exp0)->dmlvl]["+str(slot)+"]"
        replacements=[
            ("plp->mnwP["+target+"].frm_num", "recvx_script67_frames(plp, recvx_script67_target(plp,"+str(slot)+"u))"),
            (target, "recvx_script67_target(plp,"+str(slot)+"u)"),
            ("plp->mnwP[plp->mtn_no].frm_num", "recvx_script67_frames(plp,plp->mtn_no)"),
            ("ct0 = plp->ct0;", "ct0 = recvx_script67_short(plp->ct0);"),
        ]
        for node in (17,21):
            for axis in (12,14):
                replacements.append(("plp->mlwP->owP["+str(node)+"].mtx["+str(axis)+"]",
                    "recvx_script67_joint(plp,"+str(node)+"u)["+str(axis)+"]"))
        new=old
        for before,after in replacements:
            if before not in new: raise ValueError("Script67 source operand drift")
            new=new.replace(before,after)
        spans=[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
        inverse=new
        for span in reversed(spans):
            a,b=span["start"],span["end"]
            if inverse[a:b]!=span["adapted"]:raise ValueError("Script67 inverse span drift")
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse!=old: raise ValueError("Script67 inverse drift")
        record(name,old,new)
        receipts[-1].update({"source_file":"src/ps2/veronica/prog/pl_evt.c",
            "replacements":replacements,"adaptation_spans":spans,"inverse_matches_source":True,
            "caller":"Player140 mode6/7 -> existing source script pass -> motion/model tail once",
            "owner":"same source BH_PWORK/motion/EXP0 and reached O_WORK joints17/21; authored wpnr_no table index retained"})
    parts.append(r'''
static unsigned recvx_script23_target(BH_PWORK *p,unsigned slot) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || slot<2u || slot>3u || !s->player_expansion ||
       p->exp0!=(unsigned char*)s->player_expansion ||
       s->player_expansion->wpntp<0 || s->player_expansion->wpntp>=2 ||
       s->player_expansion->dmlvl<0 || s->player_expansion->dmlvl>=3)
        recvx_actor_source_require("player.script23.motion-table-row");
    return PlMtnAct[s->player_expansion->wpntp][s->player_expansion->dmlvl][slot];
}
''')
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))")
    for name,slot in (("pl_smove02",2),("pl_smove03",3)):
        old=function(scripted,name)
        target="PlMtnAct[((EXP_WORK*)plp->exp0)->wpntp][((EXP_WORK*)plp->exp0)->dmlvl]["+str(slot)+"]"
        replacements=[
            ("plp->mnwP["+target+"].frm_num", "recvx_script67_frames(plp, recvx_script23_target(plp,"+str(slot)+"u))"),
            (target, "recvx_script23_target(plp,"+str(slot)+"u)"),
            ("plp->mnwP[plp->mtn_no].frm_num", "recvx_script67_frames(plp,plp->mtn_no)"),
        ]
        for node in (17,21):
            for axis in (12,14):
                replacements.append(("plp->mlwP->owP["+str(node)+"].mtx["+str(axis)+"]",
                    "recvx_script67_joint(plp,"+str(node)+"u)["+str(axis)+"]"))
        new=old
        for before,after in replacements:
            if before not in new: raise ValueError("Script23 source operand drift")
            new=new.replace(before,after)
        spans=[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
        inverse=new
        for span in reversed(spans):
            a,b=span["start"],span["end"]
            if inverse[a:b]!=span["adapted"]:raise ValueError("Script23 inverse span drift")
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse!=old:raise ValueError("Script23 inverse drift")
        record(name,old,new)
        receipts[-1].update({"source_file":"src/ps2/veronica/prog/pl_evt.c",
            "replacements":replacements,"adaptation_spans":spans,"inverse_matches_source":True,
            "caller":"Player131 mode2/3 -> existing source script pass -> motion/model tail once",
            "owner":"same source BH_PWORK/EXP0/EXP1/motion and reached joints17/21; water108/splash remain required"})
    parts.append("#undef EXP1_I")
    event_table=re.search(r"bhCPM0_event_proc bhCPM0_event_tbl\[10\] =.*?\n};",scripted,re.S)
    if not event_table:raise ValueError("Player source event table drift")
    parts.append(event_table[0].replace("bhCPM0_event_proc bhCPM0_event_tbl[10]", "static void (*const bhCPM0_event_tbl[10])()"))
    old=function(scripted,"bhCPM0_event")
    new=old.replace("\tbhCPM0_event_tbl[plp->mode2]();", '    if(plp->mode2>=10u) recvx_actor_source_require("player.script-control.dispatch-index");\n\tbhCPM0_event_tbl[plp->mode2]();')
    if new==old:raise ValueError("Player source event dispatcher drift")
    record("bhCPM0_event",old,new)
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/pl_evt.c",
        "adaptation_spans":[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"],
        "inverse_matches_source":True,"table_sha256":hashlib.sha256(event_table[0].encode()).hexdigest(),
        "caller":"same source script-control entry after reached target admission",
        "owner":"same source BH_PWORK; original ten authored dispatch rows including mode9 alias0"})
    turn_control=function(player,"bhControlPlayer")
    a=turn_control.index("        if ((plp->flg & 0x100000))")
    z=turn_control.index("        if (plp->wpnr_no == 1)",a)
    turn_old=turn_control[a:z].rstrip()
    parts.append(r'''
static void recvx_script_turn_step(BH_PWORK *p) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || !s->player_expansion ||
       p->exp0!=(unsigned char*)s->player_expansion || s->player_expansion->yrct<=0)
        recvx_actor_source_require("player.script-turn.positive-counter");
    uint16_t bits=(uint16_t)((uint32_t)p->ayp-(uint32_t)p->ay);
    short delta;memcpy(&delta,&bits,sizeof(delta));
    const int step=(int)delta/s->player_expansion->yrct;
    uint32_t next=(uint32_t)p->ay+(uint32_t)step;memcpy(&p->ay,&next,sizeof(next));
}
static void recvx_script_turn_splash3(NJS_POINT3 *position,int angle,int effect,float x,float y,float z) {
    recvx_raw_bhSetWaterSplash3(position,angle,effect,x,y,z);
}
''')
    replacements=[
        ("plp->ay += (short)(plp->ayp - plp->ay) / ((EXP_WORK*)plp->exp0)->yrct;", "recvx_script_turn_step(plp);"),
        ("                    owP = plp->mlwP->owP;", "                    /* Source joint borrowed at each read below. */"),
        ("owP[17].mtx[12]", "recvx_script67_joint(plp,17u)[12]"),
        ("owP[17].mtx[14]", "recvx_script67_joint(plp,17u)[14]"),
        ("bhSetWaterSplash3(", "recvx_script_turn_splash3("),
    ]
    turn_new=turn_old
    for before,after in replacements:
        if turn_new.count(before)!=1:raise ValueError("Script turn source operand drift")
        turn_new=turn_new.replace(before,after,1)
    inverse=turn_new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before,1)
    if inverse!=turn_old:raise ValueError("Script turn inverse drift")
    record("bhControlPlayer/script-turn-tail",turn_old,
        "void recvx_raw_player_script_turn(void) { float px,py,pz;\n"+turn_new+"\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c",
        "replacements":replacements,"slice_sha256":hashlib.sha256(turn_old.encode()).hexdigest(),
        "inverse_matches_source":True,"caller":"source script dispatcher -> turn once -> shared motion tail",
        "owner":"same source BH_PWORK/EXP0 yrct and reached foot joint17; water services remain required"})

    # Ordinary controller actions use the same BH_PWORK and borrowed services
    # as stairs/scripts. Keep complete bodies; adapt only reached operands.
    parts.append(r"""
static unsigned recvx_basic_motion(int weapon,int damage,int action) {
    if(weapon<0 || weapon>=2 || damage<0 || damage>=3 || action<0 || action>=7)
        recvx_actor_source_require("player.basic.motion-table-row");
    return PlMtnAct[weapon][damage][action];
}
static int recvx_basic_foot(int side,int action) {
    const int player=recvx_actor_source_active->system.ply_id;
    if(player<0 || player>=4 || side<0 || side>=2 || action<0 || action>=5)
        recvx_actor_source_require("player.basic.footstep-table-row");
    return PlFootSnd[player][side][action];
}
static int recvx_basic_track(int family,int damage) {
    if(family<0 || family>=6 || damage<0 || damage>=3)
        recvx_actor_source_require("player.basic.trans-table-row");
    return PlyTrsZ[family][damage];
}
static int recvx_basic_angle(int angle,int change) {
    uint32_t bits=(uint32_t)angle+(uint32_t)change;int result;
    memcpy(&result,&bits,sizeof(result));return result;
}
static void recvx_basic_stand_counter(void) {
    if(plp->ct3==INT32_MAX)recvx_actor_source_require("player.basic.stand-counter-overflow");
    plp->ct3++;
}
#define EXP1_I(o) (*(int*)(plp->exp1+(o)))
#define bhCheckPlayerKegaMotion recvx_basic_injury
#define bhSetWaterSplash3 recvx_raw_bhSetWaterSplash3
static int recvx_basic_injury(int wpntp,int dmlvl,int num);
""")
    basic_names=("bhCheckPlayerKegaMotion","bhCPM2_act_std","bhCPM2_act_srt",
        "bhCPM2_act_wlk","bhCPM2_act_run","bhCPM2_act_bak","bhCPM2_act_bk2","bhCPM2_act_sta")
    for name in basic_names:
        old=function(player,name)
        new=old
        # Replace table operands before enclosing frame-count operands.
        table_pattern=r"PlMtnAct\[(\(\(EXP_WORK\*\)plp->exp0\)->wpntp|wpntp)\]\[(\(\(EXP_WORK\*\)plp->exp0\)->dmlvl|dmlvl)\]\[(\d+|num)\]"
        new=re.sub(table_pattern,lambda m:"recvx_basic_motion("+m[1]+","+m[2]+","+m[3]+")",new)
        new=re.sub(r"PlFootSnd\[sys->ply_id\]\[(\d+)\]\[(\d+)\]",
            lambda m:"recvx_basic_foot("+m[1]+","+m[2]+")",new)
        new=re.sub(r"PlyTrsZ\[(\d+)\]\[(\(\(EXP_WORK\*\)plp->exp0\)->dmlvl|dmlvl)\]",
            lambda m:"recvx_basic_track("+m[1]+","+m[2]+")",new)
        # Capture nested checked table calls without parsing unrelated code.
        frame_pattern=r"plp->mnwP\[(plp->mtn_no|recvx_basic_motion\([^\n]*?\))\]\.frm_num"
        new=re.sub(frame_pattern,lambda m:"recvx_script67_frames(plp,"+m[1]+")",new)
        new=re.sub(r"plp->mlwP->owP\[(17|21)\]\.mtx",lambda m:"recvx_script67_joint(plp,"+m[1]+"u)",new)
        if "float* trsz;" in new:
            new=new.replace("float* trsz;","RecvxPlayerTransZView trsz;")
            new=new.replace("bhGetTransZ(","recvx_actor_player_trans_z_track(")
            new=new.replace("trsz[(plp->frm_no / 65536) + 1]",
                "recvx_actor_player_trans_z_sample(trsz, (plp->frm_no / 65536) + 1)")
        if name in ("bhCPM2_act_wlk","bhCPM2_act_run"):
            new=re.sub(r"^\s*int fsnd;\n","\n",new,flags=re.M)
        new=new.replace("plp->ct3++;","recvx_basic_stand_counter();")
        new=new.replace("(NJS_POINT3*)&EXP1_I(12)","recvx_actor_player_head_position()")
        if name=="bhCPM2_act_srt":new=new.replace("plp->gpx, plp->gpz", "recvx_actor_player_ground_x(), plp->gpz")
        new=new.replace("plp->ayp = (plp->ay + 32767) + 1;","plp->ayp = recvx_basic_angle(plp->ay,32768);")
        new=new.replace("njSinCos(plp->ayp + 16384,", "njSinCos(recvx_basic_angle(plp->ayp,16384),")
        new=re.sub(r"plp->ay ([+-])= (\(int\)\(182\.04445f \* \([^;]+);",
            lambda m:"plp->ay = recvx_basic_angle(plp->ay,"+("-" if m[1]=="-" else "")+m[2]+");",new)
        if name=="bhCheckPlayerKegaMotion":new=new.replace("int bhCheckPlayerKegaMotion(","static int bhCheckPlayerKegaMotion(",1)
        else:new=new.replace("void "+name+"()","static void "+name+"(void)",1)
        if "PlMtnAct[" in new or "PlFootSnd[" in new or "PlyTrsZ[" in new or "plp->mnwP[" in new:
            raise ValueError("Ordinary source operand not adapted: "+name)
        spans=[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
        inverse=new
        for span in reversed(spans):
            a,b=span["start"],span["end"]
            if inverse[a:b]!=span["adapted"]:raise ValueError("Ordinary inverse span drift: "+name)
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse!=old:raise ValueError("Ordinary complete body inverse drift: "+name)
        record(name,old,new)
        receipts[-1].update({"complete":True,"source_file":"src/ps2/veronica/prog/player.c",
            "adaptation_spans":spans,"inverse_matches_source":True,
            "classification":"complete-source-production-wired",
            "caller":"recvx_player_basic_frame -> room basic action -> same source body -> one motion/collision/model tail",
            "owner":"same room BH_PWORK/EXP_WORK/head/MN_WORK/O_WORK; sound,108,weapon11 at original call sites",
            "census":"existing adopted KegaMotion identity; no recount" if name=="bhCheckPlayerKegaMotion" else "ordinary complete body; historical census requires separate review"})
    basic=function(player,"bhCPM1_act_bas")
    a=basic.index("    if ((!(sys->gm_flg & 0x40))")
    z=basic.index("    case 14:",a)
    old=basic[a:z]
    new=old
    new=re.sub(r"p->ay ([+-])= (\(int\)\(182\.04445f \* \([^;]+);",
        lambda m:"p->ay = recvx_basic_angle(p->ay,"+("-" if m[1]=="-" else "")+m[2]+");",new)
    new=new.replace("fabsf(sys->pad_dx)","fabsf((float)sys->pad_dx)").replace("fabsf(sys->pad_ax)","fabsf((float)sys->pad_ax)")
    new="void recvx_raw_player_basic_action(void) { BH_PWORK *p;\n"+new+"    default: recvx_actor_source_require(\"player.basic.dispatch-mode\");\n    }\n    recvx_raw_player_script_turn();\n}\n"
    spans=[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
        for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
    inverse=new
    for span in reversed(spans):
        a,b=span["start"],span["end"]
        if inverse[a:b]!=span["adapted"]:raise ValueError("Ordinary dispatch inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=old:raise ValueError("Ordinary dispatch inverse drift")
    record("bhCPM1_act_bas/ordinary-dispatch",old,new)
    receipts[-1].update({"complete":False,"source_file":"src/ps2/veronica/prog/player.c",
        "slice_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "adaptation_spans":spans,
        "inverse_matches_source":True,
        "caller":"already admitted Pad/mtn_md prefix -> original rate/yaw/actions -> adopted enclosing timed turn once",
        "owner":"same source player, no second tick/motion/model or effect state",
        "remaining":"full bhCPM1_act_bas modes14+ remain separate existing controllers; full bhControlPlayer unclaimed"})
    parts.append("#undef bhSetWaterSplash3\n#undef bhCheckPlayerKegaMotion\n#undef EXP1_I")
    # One coherent original family replaces the former XYZ-only slice.
    parts.append("#define EXP1_I(o) (*(int*)(plp->exp1+(o)))\n#define EXP1_S(o) (*(short*)(plp->exp1+(o)))\n#define EXP1_F(o) (*(float*)(plp->exp1+(o)))\n#define EXP1_UC(o) (*(unsigned char*)(plp->exp1+(o)))")
    eye=re.search(r"const char PlyEyeTab\[8\].*?;",player,re.S)
    if not eye:raise ValueError("PlyEyeTab source drift")
    parts.append(eye[0].replace("const char PlyEyeTab","static const char PlyEyeTab"))
    parts.append("static int recvx_head_eye_index(int index) { if(index<0 || index>7) recvx_actor_source_require(\"player.head.eye-counter\"); return index; }")
    for name,file in (("bhSearchNearEnemy2","pwksub.c"),("bhLookNearEnemy","player.c"),
                      ("bhSetHeadRotation","player.c"),("bhControlPlayerHead","player.c")):
        old=function(source("src/ps2/veronica/prog/"+file),name)
        new=old
        if name=="bhSearchNearEnemy2":
            new=new.replace("    float a;        \n", "")
            new=new.replace("i < sys->ewk_n", "i < recvx_actor_head_target_count(2)")
            new=new.replace("epp->mlwP->owP[epp->lok_jno].mtx", "(*recvx_actor_model_joint_matrix(epp->mlwP,epp->lok_jno))")
            new=new.replace("yr = 10430.381f * atan2f(-vc0.x, -vc0.z);", "yr = (int)(10430.381f * atan2f(-vc0.x, -vc0.z));")
        elif name=="bhLookNearEnemy":
            new=new.replace("EXP1_S(68) = id;", "EXP1_S(68) = recvx_script67_short(id);")
        elif name=="bhSetHeadRotation":
            new=new.replace("    BH_PWORK* pwp;", "    int target_kind;")
            new=new.replace("    POS* psp;", "    NJS_POINT3 target;")
            new=new.replace("rom->obj_n", "recvx_actor_head_target_count(3)").replace("rom->itm_n", "recvx_actor_head_target_count(4)")
            new=new.replace("sys->ewk_n", "recvx_actor_head_target_count(2)").replace("rom->eff_n", "recvx_actor_head_target_count(5)").replace("rom->pos_n", "recvx_actor_head_target_count(6)")
            for before,after in [("pwp = &ene[EXP1_S(68)];","target_kind = 2;"),
                ("pwp = (BH_PWORK*)&sys->obwp[EXP1_S(68)];","target_kind = 3;"),
                ("pwp = (BH_PWORK*)&sys->itwp[EXP1_S(68)];","target_kind = 4;"),
                ("pwp = (BH_PWORK*)&eff[sys->efid[EXP1_S(68)]];","target_kind = 5;")]:
                assert new.count(before)==1;new=new.replace(before,after)
            # Pinned player.c retains trailing spaces on the POS assignment
            # and blank separator. Match only that whitespace, preserving a
            # unique, literal operand sequence and the original-source receipt.
            position_block = re.compile(
                r"        psp = &rom->posp\[EXP1_S\(68\)\];[ \t]*\n"
                r"[ \t]*\n        lpx = psp->px;\n"
                r"        lpy = psp->py;\n        lpz = psp->pz;")
            matches = list(position_block.finditer(new))
            if len(matches) != 1:
                raise ValueError("bhSetHeadRotation POS target block drift")
            before = matches[0].group(0)
            after="""        recvx_actor_head_target_position(6,EXP1_S(68),0,&target);
        lpx = target.x;
        lpy = target.y;
        lpz = target.z;"""
            assert new.count(before)==1;new=new.replace(before,after)
            before=new[new.index("        if (ono == 0)"):new.index("    px = lpx - EXP1_F(72);")]
            after="""        recvx_actor_head_target_position(target_kind,EXP1_S(68),ono,&target);
        lpx = target.x;
        lpy = target.y;
        lpz = target.z;
    }

"""
            new=new.replace(before,after,1)
            new=new.replace("        break;\n    }\n    \n    if ((EXP1_I(64) > 1)", "        break;\n    default: recvx_actor_source_require(\"player.head.target-type\");\n    }\n    \n    if ((EXP1_I(64) > 1)")
        else:
            new=new.replace("void bhControlPlayerHead()", "void recvx_raw_player_head(void)")
            new=new.replace("-rand()", "-(float)recvx_actor_source_rand()")
            new=new.replace("plp->txp[PlyEyeTab[EXP1_I(4)]]", "recvx_actor_head_texture((unsigned)PlyEyeTab[recvx_head_eye_index(EXP1_I(4))])")
            new=new.replace("plp->txp[0]", "recvx_actor_head_texture(0u)")
        # The field type remains short. Make every arithmetic narrowing explicit,
        # including each compound step, preserving low16 at the original stores.
        if name in ("bhControlPlayerHead","bhSetHeadRotation"):
            new=re.sub(r"^(    +)(ax|ay|az|lax|lay|pax|pay) ([+]?=) ([^;]+);",
                lambda m:m[1]+m[2]+" = recvx_head_short("+("(int64_t)"+m[2]+" + ("+m[4]+")" if m[3]=="+=" else m[4])+");",new,flags=re.M)
        new=re.sub(r"plp->mlwP->objP\[(\d+)\]",r"(*recvx_actor_model_object(plp->mlwP,\1))",new)
        new=new.replace("plp->mlwP->owP[5].mtx", "(*recvx_actor_model_joint_matrix(plp->mlwP,5))")
        for angle in ("ax","ay","az"):
            new=new.replace("= recvx_head_short(plp->"+angle+" +", "= recvx_head_short((int64_t)plp->"+angle+" +")
        # record() also applies the common parent short-circuit adaptation.
        # MSVC cannot prove these original output/control-flow correlations:
        # Search2 assigns cap.c2 with idx, Look consumes id only on return1,
        # and Rotation assigns target_kind for2..5 / XYZ for1,6.
        if name in ("bhSearchNearEnemy2","bhLookNearEnemy","bhSetHeadRotation"):
            parts.append("#pragma warning(push)\n#pragma warning(disable:4701)")
        final=record(name,old,new)
        spans=[dict(source=old[a:b],adapted=final[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, final) if tag!="equal"]
        inverse=final
        for span in reversed(spans):inverse=inverse[:span['start']]+span['source']+inverse[span['end']:]
        if inverse!=old:raise ValueError("Head complete-body inverse drift: "+name)
        if name in ("bhSearchNearEnemy2","bhLookNearEnemy","bhSetHeadRotation"):
            parts.append("#pragma warning(pop)")
        receipts[-1].update(complete=True,source_file="src/ps2/veronica/prog/"+file,
            generated_symbol="recvx_raw_player_head" if name=="bhControlPlayerHead" else name,
            adaptation_spans=spans,inverse_matches_source=True,
            owner="same session EXP1, real sampled nodes/prior O_WORK/shared RNG/resource texture identities and typed target reads",
            remaining="runtime route/visual/Load validation; unsupported actual effect-node owner remains required at reached read")
    parts.append("#undef EXP1_I\n#undef EXP1_S\n#undef EXP1_F\n#undef EXP1_UC")
    control=function(player,"bhControlPlayer")
    a=control.index("        if (((plp->stflg & 0x30)) || (plp->mode0 == 7))")
    z=control.index("        plp->gpy =",a)
    old=control[a:z].rstrip()
    new=old.replace("plp->mlwP->owP->mtx", "recvx_script67_joint(plp,0u)")
    new="void recvx_raw_player_basic_ground_position(void) {\n"+new+"\n}"
    record("bhControlPlayer/ground-position-publish",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/player.c",inverse_matches_source=True,
        adaptation_spans=[dict(source=old[a:b],adapted=new[c:d],start=c,end=d)
            for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"],
        owner="same source ground XZ, after unique model; no action-entry reconstruction or extra model tick")
    probe_control=function(player,"bhControlPlayer")
    a=probe_control.index("        if (((plp->flg & 0x20000000))")
    z=probe_control.index("        if ((plp->flg & 0x8))",a)
    probe_old=probe_control[a:z].rstrip()
    record("bhControlPlayer/script-body-probe",probe_old,
        "void recvx_raw_player_script_probe(void) { EXP_WORK *expw=(EXP_WORK*)plp->exp0;\n"+probe_old+"\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c",
        "slice_sha256":hashlib.sha256(probe_old.encode()).hexdigest(),
        "inverse_matches_source":True,"caller":"source script motion/foot-anchor tail -> residual speed/radius/body probe once",
        "owner":"same source BH_PWORK/EXP0 arn/arp/fp/body fields, no new state",
        "remaining":"full collision/floor/head and original full player sequencing/runtime"})
    parts.append(r'''
/* Common24 selects rmthp even for the standing selector. bhSetRoomMtn
 * zeroes the full table; only accept its untouched tail for this hold.
 * Keep the actual PlMtnAct lookup here with the original pl_smove08. */
int recvx_actor_script_empty_stand(const RecvxActorSourceState *s, unsigned target) {
    const BH_PWORK *p=&s->player;
    if(p->mode0!=7u || p->mode1!=42u || p->mode2!=8u || p->mode3>1u ||
        p->ct0!=0 || p->ct1!=0 || p->ct2!=6 || p->frm_no!=0 || !s->player_expansion ||
        !p->mnwP || p->mnwP!=s->system.rmthp || !s->room_motion_count ||
        target<s->room_motion_count || target>=RECVX_ROOM_MOTION_SLOTS ||
        s->player_motion_count!=RECVX_ROOM_MOTION_SLOTS) return 0;
    const unsigned w=(unsigned)s->player_expansion->wpntp,d=(unsigned)s->player_expansion->dmlvl;
    if(w>=2u || d>=3u || target!=PlMtnAct[w][d][0]) return 0;
    const MN_WORK *clip=&p->mnwP[target];
    return !clip->flg && !clip->obj_num && !clip->frm_num && !clip->datP && !clip->md2P && !clip->atrP;
}

void recvx_raw_player_script_control(void) {
    RecvxActorSourceState *s=recvx_actor_source_active;
    BH_PWORK *p=&s->player;
    unsigned target=p->mtn_no;
    const int w=s->player_expansion->wpntp,d=s->player_expansion->dmlvl;
    if(p->mode2==0u || p->mode2==9u) target=PlMtnAct[w][d][6]+(p->mode3==2u?1u:0u);
    else if(p->mode2==1u) target=PlMtnAct[w][d][p->mode1?1:0];
    else if(p->mode2==4u) target=PlMtnAct[w][d][4];
    else if(p->mode2==8u && !p->mode3)
        target=p->mode1==42u?PlMtnAct[w][d][0]:p->mode1;
    else if(p->mode2!=8u && p->mode2!=5u && p->mode2!=6u && p->mode2!=7u && p->mode2!=2u && p->mode2!=3u && p->mode2!=9u) recvx_actor_source_require("player.script-control.submode");
    if(p->mode2!=5u && p->mode2!=6u && p->mode2!=7u && p->mode2!=2u && p->mode2!=3u &&
        !recvx_actor_script_empty_stand(s,target) &&
        (target>=s->player_motion_count || !p->mnwP[target].datP ||
        p->mnwP[target].frm_num<2u ||
        ((p->mode2==0u || p->mode2==9u) && p->mode3<2u &&
            (target+1u>=s->player_motion_count || !p->mnwP[target+1u].datP ||
                p->mnwP[target+1u].frm_num<2u))))
        recvx_actor_source_require("player.script-control.target-clip");
    bhCPM0_event();
}
''')
    # Keep the pre-model floor effect and post-model ground/capsule on the
    # same script caller. The latter consumes the already evaluated model.
    a=turn_control.index("        if ((sys->st_flg & 0x100))",turn_control.index("bhCheckFloorP(plp);"))
    z=turn_control.index("        if ((plp->mode0 == 1)",a)
    old=turn_control[a:z].rstrip()
    record("bhControlPlayer/script-floor-effect",old,
        "void recvx_raw_player_script_floor_effect(void) { ATR_WORK *hp;\n"+old+"\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c","complete":False,
        "caller":"script after shared floor, before model projection",
        "owner":"same player mdflg/previous ground coordinates and actual source floor table"})
    a=turn_control.index("        if (((plp->stflg & 0x30)) || (plp->mode0 == 7))")
    z=turn_control.index("plp->watr.r = 2.5f;",a)+len("plp->watr.r = 2.5f;")
    old=turn_control[a:z]
    new=old
    replacements=[]
    for node,spelling in [(0,"plp->mlwP->owP->mtx"),(1,"plp->mlwP->owP[1].mtx"),(4,"plp->mlwP->owP[4].mtx")]:
        replacement="recvx_script67_joint(plp,"+str(node)+"u)"
        if spelling not in new:raise ValueError("Player ground joint drift")
        new=new.replace(spelling,replacement);replacements.append([spelling,replacement])
    inverse=new
    for before,after in reversed(replacements):inverse=inverse.replace(after,before)
    if inverse!=old:raise ValueError("Player ground inverse drift")
    record("bhControlPlayer/script-ground-capsule",old,
        "void recvx_raw_player_script_ground(void) {\n"+new+"\n}")
    receipts[-1].update({"source_file":"src/ps2/veronica/prog/player.c","complete":False,
        "replacements":replacements,"inverse_matches_source":True,
        "caller":"script after its single model evaluation; no second sampler/model",
        "owner":"same player global ground/capsule, actual source O_WORK and common ground query"})
    from make_anatomist_source import append_anatomist
    append_anatomist(parts, layouts, record, receipts)
    from make_albinoid_source import append_albinoid
    append_albinoid(parts, layouts, record, receipts)
    from make_adult_albinoid_source import append_adult_albinoid
    append_adult_albinoid(parts, layouts, record, receipts)
    from make_tentacle_source import append_tentacle
    append_tentacle(parts, layouts, record, receipts)
    from make_crossbow_source import append_crossbow
    append_crossbow(parts, record, receipts)
    # Keep these credentials beside the real tables, including file-static
    # renamed families. No values or sentinels are copied into a registry.
    parts.append(r'''
static int recvx_cpcl_table_row(const CPCL *table,size_t bytes,
    const CPCL *initial,const CPCL *row)
{
    const uintptr_t base=(uintptr_t)table,start=(uintptr_t)initial,address=(uintptr_t)row;
    return start>=base && start-base<bytes && (start-base)%sizeof(CPCL)==0 &&
        address>=base && address-base<bytes && (address-base)%sizeof(CPCL)==0;
}
int recvx_actor_cpcl_row_owned(const CPCL *initial,const CPCL *row)
{
    if(!initial || !row)return 0;
#define RECVX_CPCL_TABLE(table) if(recvx_cpcl_table_row(table,sizeof(table),initial,row))return 1
    RECVX_CPCL_TABLE(En00CapColTab);
    RECVX_CPCL_TABLE(Ene01CapColTabA);
    RECVX_CPCL_TABLE(Ene01CapColTabB);
    RECVX_CPCL_TABLE(Ene01BomCapColTab);
    RECVX_CPCL_TABLE(Ene04CapColTab);
    RECVX_CPCL_TABLE(recvx_bat_CapColTab);
    RECVX_CPCL_TABLE(recvx_en02_CapColTab);
    RECVX_CPCL_TABLE(recvx_en03_CapColTabA);
    RECVX_CPCL_TABLE(recvx_en03_CapColTabB);
    RECVX_CPCL_TABLE(recvx_en05_CapColTab);
    RECVX_CPCL_TABLE(recvx_en06_CapColTab);
    RECVX_CPCL_TABLE(recvx_en15_CapColTab);
    RECVX_CPCL_TABLE(recvx_en12_CapColTab);
    RECVX_CPCL_TABLE(recvx_en14_CapColTab);
    RECVX_CPCL_TABLE(Ene17CapColTab);
    RECVX_CPCL_TABLE(recvx_en18_CapColTab);
    RECVX_CPCL_TABLE(tyrant_Ene19CapColTbl);
    RECVX_CPCL_TABLE(recvx_en24_CapColTab);
    RECVX_CPCL_TABLE(recvx_en23_CapColTabA);
    RECVX_CPCL_TABLE(recvx_en23_CapColTabB);
    RECVX_CPCL_TABLE(recvx_en09_Ene09CapColTab);
    RECVX_CPCL_TABLE(recvx_en21_CapColTab);
    RECVX_CPCL_TABLE(Ene22CapColTab);
    RECVX_CPCL_TABLE(Ene29CapColTbl);
    RECVX_CPCL_TABLE(recvx_en26_Ene26CapColTab);
    RECVX_CPCL_TABLE(recvx_en30_CapColTab);
#undef RECVX_CPCL_TABLE
    return 0;
}
''')
    # Keep row credentials beside the original objects. A char pointer may
    # begin inside a row; the resolver never scans values or crosses rows.
    parts.append(r'''
static int recvx_parts_tree_table_span(const char *table,size_t row_bytes,size_t rows,
    const char *tree,const char **base,size_t *bytes)
{
    const uintptr_t first=(uintptr_t)table,address=(uintptr_t)tree;
    if(address<first || address-first>=row_bytes*rows)return 0;
    const size_t row=(size_t)(address-first)/row_bytes;
    *base=table+row*row_bytes;*bytes=row_bytes;return 1;
}
void recvx_actor_parts_tree_span(const char *tree,const char **base,size_t *bytes)
{
    *base=NULL;*bytes=0;
    if(!tree)return;
#define RECVX_PARTS_TREE(table) if(recvx_parts_tree_table_span((const char *)&(table),sizeof((table)[0]),sizeof(table)/sizeof((table)[0]),tree,base,bytes))return
    RECVX_PARTS_TREE(en01_tree);
    RECVX_PARTS_TREE(en04_tree);
    RECVX_PARTS_TREE(recvx_en09_en09_tree);
    RECVX_PARTS_TREE(recvx_en26_en26_tree);
#undef RECVX_PARTS_TREE
}
/* FixOffset also consumes the original player leg route. Keep PartsPos's
 * accepted static objects unchanged; neither resolver reads source bytes. */
void recvx_actor_fix_tree_span(const char *tree,const char **base,size_t *bytes)
{
    recvx_actor_parts_tree_span(tree,base,bytes);
    if(!*base && tree)
        (void)recvx_parts_tree_table_span((const char *)en17_tree,sizeof(en17_tree[0]),2,tree,base,bytes);
    if(!*base && tree)
        (void)recvx_parts_tree_table_span((const char *)recvx_en12_joint_tree,
            sizeof(recvx_en12_joint_tree),1,tree,base,bytes);
    if(!*base && tree)
        (void)recvx_parts_tree_table_span((const char *)&PlyLegRoute,sizeof(PlyLegRoute[0]),
            sizeof(PlyLegRoute)/sizeof(PlyLegRoute[0]),tree,base,bytes);
    if(!*base && tree)
        (void)recvx_parts_tree_table_span(recvx_en15_rfoot_joint_tree,
            sizeof(recvx_en15_rfoot_joint_tree),1,tree,base,bytes);
    if(!*base && tree)
        (void)recvx_parts_tree_table_span(recvx_en15_lfoot_joint_tree,
            sizeof(recvx_en15_lfoot_joint_tree),1,tree,base,bytes);
}
/* GetPartsPos has its own source junction row; do not widen the other
 * part/fix resolvers. Resolve storage only, without reading any tree byte. */
void recvx_actor_get_parts_tree_span(const char *tree,const char **base,size_t *bytes)
{
    *base=NULL;*bytes=0;
    if(tree) {
        if(recvx_parts_tree_table_span((const char *)recvx_en12_joint_tree,
            sizeof(recvx_en12_joint_tree),1,tree,base,bytes))return;
        if(!recvx_parts_tree_table_span((const char *)&recvx_bat_junction_tree,sizeof(recvx_bat_junction_tree[0]),
            sizeof(recvx_bat_junction_tree)/sizeof(recvx_bat_junction_tree[0]),tree,base,bytes))
            (void)recvx_parts_tree_table_span((const char *)&recvx_en06_junction_tree,sizeof(recvx_en06_junction_tree[0]),
                sizeof(recvx_en06_junction_tree)/sizeof(recvx_en06_junction_tree[0]),tree,base,bytes);
    }
}
''')
    # The damage-effect table remains mutable source gameplay data. Resolve
    # only actual storage and index at the first field demand, never values.
    parts.append(r'''
static BT_WORK *recvx_damage_effect_table_row(BT_WORK *table,size_t count,
    BT_WORK *base,int node)
{
    const uintptr_t first=(uintptr_t)table,address=(uintptr_t)base;
    if(address<first || address-first>=count*sizeof(*table) ||
       (address-first)%sizeof(*table))return NULL;
    const size_t start=(size_t)(address-first)/sizeof(*table);
    if(node<0)recvx_actor_source_invalid("damage-effect table index invalid");
    if((size_t)node>=count-start)recvx_actor_source_require("damage-effect table storage owner required");
    return &table[start+(size_t)node];
}
BT_WORK *recvx_actor_damage_effect_table_row(BT_WORK *base,int node)
{
    BT_WORK *row;
#define RECVX_DAMAGE_TABLE(table) row=recvx_damage_effect_table_row(table,sizeof(table)/sizeof((table)[0]),base,node);if(row)return row
    RECVX_DAMAGE_TABLE(en01prt_blood_tbl);
    RECVX_DAMAGE_TABLE(en04prt_blood_tbl);
    RECVX_DAMAGE_TABLE(recvx_en09_en09prt_blood_tbl);
    RECVX_DAMAGE_TABLE(en17prt_blood_tbl);
    RECVX_DAMAGE_TABLE(en22prt_blood_tbl);
    RECVX_DAMAGE_TABLE(recvx_en26_en26prt_blood_tbl);
#undef RECVX_DAMAGE_TABLE
    recvx_actor_source_require("damage-effect table storage owner required");
    /* noreturn required boundary above owns this exit. */
}
''')

    # Fish (ID8): same live BH_PWORK/motion/model/collision owner as the other
    # original controllers. No fish expansion or host update loop is created.
    fish = source("src/ps2/veronica/prog/en08.c")
    fish_names = ("bhEne08", "bhEne08_Init", "bhEne08_Move", "bhEne08_MV00",
                  "bhEne08_MV01", "bhEne08_MV02", "bhEne08_Nage", "bhEne08_Damage", "bhEne08_Die")
    fish_macros = source("include/ps2/veronica/prog/macros.h")
    for spelling in (
        "#define PI 3.141592f",
        "#define PI_2 (PI * 2.0f)",
        "#define njRandom()       ((Float)((Float)-rand()/(Float)(RAND_MAX+1)))",
        "#define bhRandomAngle(deg)      njRandom() * ((Float)(NJM_DEG_ANG(deg)) * 2) - NJM_DEG_ANG(deg)",
        "#define njArcSin(n)      ((Angle)NJM_RAD_ANG(asinf  ((Float)(n)) ))",
        "#define NJM_RAD_ANG(n)  ((Angle)((n) * (65536.0f / PI_2)))",
        "#define NJM_DEG_ANG(n)  ((Angle)(((n) * 65536.0f) / 360.0f))"):
        if fish_macros.count(spelling) != 1:
            raise ValueError("Fish source macro drift: " + spelling)
    parts.append(r"""
/* Source macro conversions, using the existing shared RNG and PS2 float PI.
 * Refuse only at the reached conversion; preserve prior work/matrix writes. */
static int recvx_fish_angle(float value)
{
    if(!isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f)
        recvx_actor_source_invalid("en08.angle-conversion");
    return (int)value;
}
static int recvx_fish_asin(float value)
{
    if(!isfinite(value) || value < -1.0f || value > 1.0f)
        recvx_actor_source_invalid("en08.asin-domain");
    return recvx_fish_angle(asinf(value) * (65536.0f / (3.141592f * 2.0f)));
}
#define RECVX_FISH_DEG(v) ((int)(((v) * 65536.0f) / 360.0f))
/* Keep source's unparenthesized expansion: ay + product - degrees. */
#define bhRandomAngle(deg) ((float)recvx_actor_source_rand()/2147483648.0f) * ((float)RECVX_FISH_DEG(deg) * 2) - RECVX_FISH_DEG(deg)
#define njArcSin(n) recvx_fish_asin((float)(n))
""")
    for name in fish_names:
        parts.append("void " + name + "(BH_PWORK* epw);")
    for table, typename, bound in (("bhEne08_Mode0", "Mode0_proc", 6),
                                   ("bhEne08_MoveMode2", "MoveMode2_proc", 3)):
        match = re.search(r"^" + typename + " " + table + r"\[" + str(bound) + r"\] =\s*\{.*?^\};", fish, re.M | re.S)
        if not match:
            raise ValueError("Fish source table drift: " + table)
        parts.append(match[0].replace(typename + " " + table,
            "static void (*" + table).replace("] =", "])(BH_PWORK*) =", 1))
    for name in fish_names:
        old = extract(fish, name); new = old
        new = new.replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        if name == "bhEne08":
            call = "    bhEne08_Mode0[epw->mode0](epw);"
            assert new.count(call) == 1
            new = new.replace(call, '    if(epw->mode0>=6u) recvx_actor_source_invalid("en08.Mode0-index");\n' + call, 1)
        if name == "bhEne08_Move":
            call = "    bhEne08_MoveMode2[epw->mode2](epw);"
            assert new.count(call) == 1
            new = new.replace(call, '    if(epw->mode2>=3u) recvx_actor_source_invalid("en08.MoveMode2-index");\n' + call, 1)
        if name in ("bhEne08_MV00", "bhEne08_MV01", "bhEne08_MV02"):
            # Source assignment truncates the complete float RHS, including ay.
            new = re.sub(r"epw->ayp = ([^;\n]*bhRandomAngle[^;\n]*);",
                         r"epw->ayp = recvx_fish_angle(\1);", new)
            if name == "bhEne08_MV02":
                before = "epw->ayp = epw->ay + (epw->ct1 * (epw->ayp + (3640.0f * (-recvx_actor_source_rand() / -2.1474836e9f))));"
                after = "epw->ayp = recvx_fish_angle(epw->ay + (epw->ct1 * (epw->ayp + (3640.0f * (-recvx_actor_source_rand() / -2.1474836e9f)))));"
                if new.count(before) != 1: raise ValueError("Fish MV02 conversion drift")
                new = new.replace(before, after, 1)
        if name in ("bhEne08_Nage", "bhEne08_Damage", "bhEne08_Die"):
            new = new.replace("(void)", "(BH_PWORK* epw)", 1)
            new = new.replace("{", "{\n    (void)epw;", 1)
        spans = []
        for tag, a0, a1, b0, b1 in actor_opcodes(old, new):
            if tag != "equal": spans.append({"source_start": a0, "source_end": a1,
                "generated_start": b0, "generated_end": b1, "source": old[a0:a1], "generated": new[b0:b1]})
        inverse = new
        for span in reversed(spans):
            a, b = span["generated_start"], span["generated_end"]
            assert inverse[a:b] == span["generated"]
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError("Fish source inverse drift: " + name)
        record(name, old, new)
        nonempty = name not in ("bhEne08_Nage", "bhEne08_Damage", "bhEne08_Die")
        receipts[-1].update({"complete": nonempty, "inverse_matches_source": True,
            "adaptation_spans": spans, "source_file": "src/ps2/veronica/prog/en08.c",
            "classification": "complete-source-production-wired" if nonempty else "source-authored-empty-excluded",
            "caller": "bhControlEnemy ID8 / original Fish mode tables",
            "owner": "same room-generation/slot-generation live BH_PWORK; existing motion/model/collision and shared RNG",
            "remaining": "PS2 numeric/device parity and natural movement; no new resource owner"})
    parts.append("#undef njArcSin\n#undef bhRandomAngle\n#undef RECVX_FISH_DEG")

    # Original crane/UFO controller. Live BH_PWORK and the common SYS UFO
    # scalar fields are the sole state owner; checked operands retain prefixes.
    crane = source("src/ps2/veronica/prog/eneset.c")
    old = extract(crane, "bhEne56"); new = old
    new = new.replace("bhCkFlg(sys->ev_flg, 0x3B)",
        "bhCkFlg(recvx_actor_player_event_flags(0x3B), 0x3B)")
    new = new.replace("bhSetMotion(ep,", "recvx_actor_source_set_motion(ep,")
    new = new.replace("rand()", "recvx_actor_source_rand()")
    new = new.replace("CallSystemSe(0, 0x80000211);",
        "recvx_actor_system_sound(0, (int)0x80000211u);")
    new = new.replace("&sys->obwp[sys->ufo_oidx]", "recvx_actor_ufo_object(sys->ufo_oidx)")
    new = new.replace("sys->obwp[sys->ufo_oidx]", "(*recvx_actor_ufo_object(sys->ufo_oidx))")
    for node in (3, 5, 7, 9):
        new = new.replace("&ep->mlwP->owP[" + str(node) + "].mtx[12]",
            "&(*recvx_actor_model_joint_matrix(ep->mlwP, " + str(node) + "))[12]")
        new = new.replace("ep->mlwP->owP[" + str(node) + "].mtx[12]",
            "(*recvx_actor_model_joint_matrix(ep->mlwP, " + str(node) + "))[12]")
    for axis in (12, 13, 14):
        new = new.replace("op->mlwP->owP->mtx[" + str(axis) + "]",
            "(*recvx_actor_model_joint_matrix(op->mlwP, 0))[" + str(axis) + "]")
    # Keep the source pointer write, then publish only its validity credential.
    # Parent credentials do not store movement or invent another state machine.
    new = new.replace("op->lkwkp = (unsigned char*)ep;",
        "op->lkwkp = (unsigned char*)ep;\n            recvx_actor_ufo_link(op, ep);")
    spans = []
    for tag, a0, a1, b0, b1 in actor_opcodes(old, new):
        if tag != "equal": spans.append({"source_start": a0, "source_end": a1,
            "generated_start": b0, "generated_end": b1, "source": old[a0:a1], "generated": new[b0:b1]})
    inverse = new
    for span in reversed(spans):
        a, b = span["generated_start"], span["generated_end"]
        assert inverse[a:b] == span["generated"]
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Crane controller inverse drift")
    record("bhEne56", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/eneset.c",
        "classification": "complete-source-production-wired", "inverse_matches_source": True,
        "adaptation_spans": spans, "caller": "bhControlEnemy ID56",
        "owner": "same room/slot-generation BH_PWORK, SYS ufo_md/flg/oidx/pos, live event flags and original object work",
        "remaining": "bhEff134 interaction/custom UI, object model late reads, PS2 numeric/device parity and natural route"})
    # Original interactive UFO controller uses the same effect O_WRK, shared
    # SYS crane fields and 512 queue as the enemy/model family above. Monitor
    # borrows are reached per operand: source prefixes survive late refusal.
    ufo_source = source("src/ps2/veronica/prog/effsub1b.c")
    if hashlib.sha256(ufo_source.encode()).hexdigest() != "cb698f05db3583f0dc86711100ee3d3a7339a6c85496cf9b793d3a02fab2ec24":
        raise ValueError("UFO134 original source file drift")
    old = extract(ufo_source, "bhEff133")
    if hashlib.sha256(old.encode()).hexdigest() != "2d4481a2201d66e0299145b43f51ac723556336366ddd474dd798e51103b1185":
        raise ValueError("Thermometer original body drift")
    new = old
    thermometer_replacements = [
        ("sys->st_flg & 0x40000000", "recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_ST) & 0x40000000u"),
        ("sys->st_flg |= 0x40000000;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0u, 0x40000000u);"),
        ("op->ct3 = sys->sp_flg;", "op->ct3 = (int32_t)recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_SP);"),
        ("sys->sp_flg &= ~0x3;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, 3u, 0u);"),
        ("sys->ef_tn[42]", "recvx_actor_thermometer_texture()"),
        ("CallSystemSe(", "recvx_actor_system_sound("),
        ("bhStFlg(sys->ev_flg, 58)", "bhStFlg(recvx_actor_player_event_flags(58u), 58)"),
        ("sys->sp_flg = op->ct3;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, UINT32_MAX, (unsigned)op->ct3);"),
        ("sys->st_flg &= ~0x40000000;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0x40000000u, 0u);"),
        ("*(int*)&op->mode0 = 0;", "op->mode0 = op->mode1 = op->mode2 = op->mode3 = 0;"),
        ("            op->mode0 = 1;\n        case 1:", "            op->mode0 = 1;\n            /* fall through */\n        case 1:"),
    ]
    for before, after in thermometer_replacements:
        if before not in new:
            raise ValueError("Thermometer source operand drift: " + before)
        new = new.replace(before, after, 1 if before == "sys->st_flg & 0x40000000" else old.count(before))
    inverse = new
    for before, after in reversed(thermometer_replacements):
        if after not in inverse:
            raise ValueError("Thermometer inverse drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Thermometer complete body inverse drift")
    record("bhEff133", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub1b.c",
        "classification": "complete-source-production-wired", "inverse_matches_source": True,
        "replacements": thermometer_replacements, "caller": "ascending shared512 Effect task",
        "owner": "room SYS thermometer fields and effect mode bytes; live Monitor pad, flags and system sound",
        "remaining": "natural RM7050 confirmation, retry and result branches"})
    old = extract(ufo_source, "bhEff134"); new = old
    if hashlib.sha256(old.encode()).hexdigest() != "69c39930b467c3d645d7240c97642714e8df392b21a9f0a496e8074295ca7602":
        raise ValueError("UFO134 original body drift")
    replacements = [
        ("sys->st_flg |= 0x4;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0u, 0x4u);"),
        ("op->ct3 = sys->sp_flg;", "op->ct3 = (int32_t)recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_SP);"),
        ("sys->sp_flg &= ~0x1;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, 0x1u, 0u);"),
        ("bhCkFlg(sys->ev_flg, 59)", "bhCkFlg(recvx_actor_player_event_flags(59u), 59)"),
        ("bhStFlg(sys->ev_flg, 59)", "bhStFlg(recvx_actor_player_event_flags(59u), 59)"),
        ("sys->gm_flg |= 0x1000;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_GM, 0u, 0x1000u);"),
        ("sys->gm_flg &= ~0x10000;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_GM, 0x10000u, 0u);"),
        ("sys->fixcno = op->type;", "recvx_actor_ufo_fixed_camera(op->type);"),
        ("op->func = (void*)bhDraw134;", "op->func = recvx_actor_ufo_draw_callback;"),
        ("sys->obwp[op->lkono]", "(*recvx_actor_ufo_object(op->lkono))"),
        ("bhSetScreenFade(", "recvx_actor_ufo_fade("),
        ("0xFF000000, 30.0f", "0xFF000000u, 30.0f"),
        ("sys->fade_pbk", "recvx_actor_ufo_fade_color()"),
        ("bhStandPlayerMotion();", "recvx_actor_ufo_stand();"),
        ("StopSystemSe();", "recvx_actor_ufo_stop_sound();"),
        ("sys->gm_flg |= 0x800;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_GM, 0u, 0x800u);"),
        ("sys->st_flg &= ~0x1;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0x1u, 0u);"),
        ("sys->cb_flg &= ~0x44;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_CB, 0x44u, 0u);"),
        ("sys->sp_flg = op->ct3;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, UINT32_MAX, (unsigned)op->ct3);"),
        ("*(int*)&op->mode0 = 0;", "op->mode0 = op->mode1 = op->mode2 = op->mode3 = 0;"),
        ("sys->st_flg &= ~0x4;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0x4u, 0u);"),
        ("rand()", "recvx_actor_source_rand()"),
        ("(float)(2 << 30)", "-2147483648.0f"),
        ("op->ct0++;", "op->ct0 = recvx_actor_ufo_increment(op->ct0);"),
        ("(op->ct0 + 2048) & 0x7FFF", "(int)(((unsigned)op->ct0 + 2048u) & 0x7FFFu)"),
        ("sys->ef_fnc[sys->ef_fncn++] = op;", "recvx_actor_ufo_enqueue(op);"),
    ]
    for number in range(0x20A, 0x211):
        replacements.append(("CallSystemSe(0, 0x80000" + format(number, "03X") + ");",
            "recvx_actor_system_sound(0, (int)0x80000" + format(number, "03X") + "u);"))
    for before, after in replacements:
        if before not in new: raise ValueError("UFO134 source operand drift: " + before)
        new = new.replace(before, after)
    spans = []
    for tag, a0, a1, b0, b1 in actor_opcodes(old, new):
        if tag != "equal": spans.append({"source_start": a0, "source_end": a1,
            "generated_start": b0, "generated_end": b1, "source": old[a0:a1], "generated": new[b0:b1]})
    inverse = new
    for span in reversed(spans):
        a, b = span["generated_start"], span["generated_end"]
        if inverse[a:b] != span["generated"]: raise ValueError("UFO134 inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("UFO134 complete body inverse drift")
    record("bhEff134", old, new)
    receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub1b.c",
        "classification": "complete-source-production-wired", "inverse_matches_source": True,
        "adaptation_spans": spans, "replacements": replacements,
        "caller": "bhControlEffect original ascending shared512/source actor effect owner, custom queue consumed by source draw",
        "owner": "same effect O_WRK, live Monitor SYS flag/fixed-camera/fade borrows, common SYS UFO and checked original object work",
        "remaining": "bhDraw134 presentation/source draw timing, original crane animation/object late model reads, PS2 numeric/device and natural route parity"})
    for name in ("bhEff135", "bhEff136"):
        old = extract(ufo_source, name)
        new = old.replace("pp = (BH_PWORK*)op->lkwkp;",
            "pp = recvx_actor_afterimage_parent(op);")
        if name == "bhEff135":
            new = re.sub(r"^    int i;[^\n]*\n", "", new, count=1, flags=re.M)
            new, n = re.subn(r"    if \(!\(sys->ef_flg & 0x4\)\).*?\n    }",
                "    recvx_actor_afterimage_arena();", new, count=1, flags=re.S)
            if n != 1: raise ValueError("bhEff135 arena drift")
            start = new.index("            if ((pp->mdl")
            end = new.index("\n        }", start)
            new = new[:start] + "            recvx_actor_afterimage_reserve(op, pp);" + new[end:]
            new = new.replace("sys->ef.type = op->idx;", "sys->ef.type = (unsigned short)op->idx;")
            new = new.replace("sys->ef.flr_no = op->ct0;", "sys->ef.flr_no = (signed char)op->ct0;")
            new = new.replace("sys->ef.mdlver = op->type;", "sys->ef.mdlver = (unsigned char)op->type;")
        else:
            start = new.index("    ML_WORK* mlwP")
            end = new.index("    switch", start)
            new = new[:start] + "\n" + new[end:]
            start = new.index("        pwp = (BH_PWORK*)op->lkwkp;")
            end = new.index("        op->ct0 = 5;", start)
            new = new[:start] + ("        pwp = recvx_actor_afterimage_parent(op);\n"
                "        recvx_actor_afterimage_capture(op, pwp);\n\n") + new[end:]
            start = new.index("            if ((((sys->stg_no")
            end = new.index("            op->ct0--;", start)
            new = new[:start] + "            recvx_actor_afterimage_enqueue(op);\n\n" + new[end:]
        spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
            source=old[a:b], generated=new[c:d])
            for tag,a,b,c,d in actor_opcodes(old, new)
            if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a, b = span["generated_start"], span["generated_end"]
            if inverse[a:b] != span["generated"]: raise ValueError(name + " inverse drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError(name + " source drift")
        record(name, old, new)
        receipts[-1].update({"complete": True, "source_file": "src/ps2/veronica/prog/effsub1b.c",
            "classification": "complete-source-production-wired", "inverse_matches_source": True,
            "adaptation_spans": spans, "caller": "shared Effect scan, RM7070 record0 and spawned 136",
            "owner": "source effect O_WRK, room-owned vertex copies, existing actor model and texture",
            "remaining": "native material and lighting parity, natural scene and other linked domains"})
    old = extract(ufo_source, "bhEff137"); new = old
    replacements = [
        ("cam.", "(*recvx_actor_monitor_camera())."),
        ("bhSetCut(op->type, 1);", "recvx_actor_monitor_set_cut(op->type, 1);"),
        ("sys->st_flg |= 0x4;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0u, 4u);"),
        ("sys->st_flg |= 0x1;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0u, 1u);"),
        ("sys->cb_flg |= 0x44;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_CB, 0u, 0x44u);"),
        ("op->func = (void*)bhDraw137;", "op->func = recvx_actor_monitor_draw_callback;"),
        ("sys->ef_fnc[sys->ef_fncn++] = op;", "recvx_actor_ufo_enqueue(op);"),
    ]
    for flag in (65, 66, 72):
        replacements.append(("sys->ev_flg, " + str(flag),
            "recvx_actor_player_event_flags(" + str(flag) + "u), " + str(flag)))
    for number in (0x204, 0x208, 0x209):
        replacements.append(("CallSystemSe(0, 0x80000" + format(number, "03X") + ");",
            "recvx_actor_system_sound(0, (int)0x80000" + format(number, "03X") + "u);"))
    for before,after in replacements:
        if before not in new: raise ValueError("Monitor137 operand drift: " + before)
        new=new.replace(before,after)
    spans=[]
    for tag,a0,a1,b0,b1 in actor_opcodes(old, new):
        if tag!="equal": spans.append(dict(source_start=a0,source_end=a1,generated_start=b0,
            generated_end=b1,source=old[a0:a1],generated=new[b0:b1]))
    inverse=new
    for span in reversed(spans):
        a,b=span["generated_start"],span["generated_end"]
        if inverse[a:b]!=span["generated"]:raise ValueError("Monitor137 inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=old:raise ValueError("Monitor137 inverse mismatch")
    record("bhEff137",old,new)
    receipts[-1].update(complete=True,inverse_matches_source=True,adaptation_spans=spans,
        source_file="src/ps2/veronica/prog/effsub1b.c",replacements=replacements,
        caller="shared ascending512 Effect table owner",owner="same O_WRK, borrowed live CAM_WORK/SYS/events/custom queue")
    # Hydraulic control shares the modal SYS and custom-draw services with 134/137.
    old = extract(ufo_source, "bhEff138")
    if hashlib.sha256(old.encode()).hexdigest() != "b4c98a6fb247b9588ae8a10abae9ddcd7d486112548369dc1583b5202cb133e7":
        raise ValueError("Hydraulic controller source drift")
    replacements = [
        ("sys->st_flg |= 0x4;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 0u, 4u);"),
        ("op->ct2 = sys->pt_flg;", "op->ct2 = (int32_t)recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_PT);"),
        ("op->ct3 = sys->sp_flg;", "op->ct3 = (int32_t)recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_SP);"),
        ("sys->pt_flg = 0;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_PT, UINT32_MAX, 0u);"),
        ("sys->pt_flg |= 0x10;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_PT, 0u, 0x10u);"),
        ("sys->sp_flg = 0;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, UINT32_MAX, 0u);"),
        ("sys->sp_flg |= 0x28;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, 0u, 0x28u);"),
        ("op->mtn_no = rom->bak_col;\n        \n        rom->bak_col = 0;\n        \n        sys->bcl_ct = 0;",
         "op->mtn_no = recvx_actor_hydraulic_background(0u);"),
        ("sys->gm_flg |= 0x8000;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_GM, 0u, 0x8000u);"),
        ("op->func = (void*)bhDraw138;", "op->func = recvx_actor_hydraulic_draw_callback;"),
        ("op->aspd = (op->aspd + 2048) & 0x7FFF;", "op->aspd = (int)(((unsigned)op->aspd + 2048u) & 0x7FFFu);"),
        ("op->ct1++;", "op->ct1 = recvx_actor_ufo_increment(op->ct1);"),
        ("op->hide[op->ct0 + 1] = op->ct1 & 0x3;", "op->hide[op->ct0 + 1] = (char)(op->ct1 & 0x3);"),
        *[(f"op->hide[{i}] = op->ct1 & 0x3;", f"op->hide[{i}] = (char)(op->ct1 & 0x3);") for i in (1, 2, 3)],
        *[(f"op->gp{axis} = op->clp_jno[{i}];", f"op->gp{axis} = (float)op->clp_jno[{i}];") for i, axis in enumerate("xyz")],
        ("sys->ef_fnc[sys->ef_fncn++] = op;", "recvx_actor_ufo_enqueue(op);"),
        ("CallSystemSe(", "recvx_actor_system_sound("),
        *[(f"0x8000020{i}", f"(int32_t)0x8000020{i}u") for i in (2, 3, 5)],
        ("StopSystemSe();", "recvx_actor_ufo_stop_sound();"),
        ("bhSetScreenFade(", "recvx_actor_ufo_fade("),
        ("0xFF000000, 10.0f", "0xFF000000u, 10.0f"),
        ("sys->fade_pbk", "recvx_actor_ufo_fade_color()"),
        ("sys->cb_flg & 0x2", "recvx_actor_ufo_flags_get(RECVX_ACTOR_UFO_CB) & 0x2u"),
        ("bhStFlg(sys->ev_flg, 64);", "bhStFlg(recvx_actor_player_event_flags(64u), 64);"),
        ("bhStandPlayerMotion();", "recvx_actor_ufo_stand();"),
        ("sys->gm_flg |= 0x800;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_GM, 0u, 0x800u);"),
        ("sys->st_flg &= ~0x1;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 1u, 0u);"),
        ("sys->cb_flg &= ~0x44;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_CB, 0x44u, 0u);"),
        ("sys->pt_flg = op->ct2;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_PT, UINT32_MAX, (unsigned)op->ct2);"),
        ("sys->sp_flg = op->ct3;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_SP, UINT32_MAX, (unsigned)op->ct3);"),
        ("rom->bak_col = op->mtn_no;\n        \n        sys->bcl_ct = 0;",
         "(void)recvx_actor_hydraulic_background(op->mtn_no);"),
        ("*(int*)&op->mode0 = 0;", "op->mode0 = op->mode1 = op->mode2 = op->mode3 = 0;"),
        ("sys->st_flg &= ~0x4;", "recvx_actor_ufo_flags(RECVX_ACTOR_UFO_ST, 4u, 0u);"),
    ]
    new = old
    for before, after in replacements:
        if before not in new:
            raise ValueError("Hydraulic controller operand drift: " + before)
        new = new.replace(before, after)
    spans = []
    for tag, a0, a1, b0, b1 in actor_opcodes(old, new):
        if tag != "equal":
            spans.append(dict(source_start=a0, source_end=a1, generated_start=b0, generated_end=b1,
                              source=old[a0:a1], generated=new[b0:b1]))
    inverse = new
    for span in reversed(spans):
        a, b = span["generated_start"], span["generated_end"]
        if inverse[a:b] != span["generated"]:
            raise ValueError("Hydraulic controller inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("Hydraulic controller inverse mismatch")
    record("bhEff138", old, new)
    receipts[-1].update(complete=True, inverse_matches_source=True, adaptation_spans=spans,
        source_file="src/ps2/veronica/prog/effsub1b.c", replacements=replacements,
        caller="RM8000 effect record1 -> shared Effect scan -> ef_fnc",
        owner="room effect O_WRK, live SYS modal/point/fade/input owners and event flag64")
    # Reuse the already adopted verbatim item-aspd slice on source.items. This
    # is not another complete function or partial-source ledger increment.
    control = function(source("src/ps2/veronica/prog/objitm.c"), "bhControlObjItm")
    pulse_start = control.index("                    if (op->aspd != 0)")
    pulse_end = control.index("                    if ((op->flg & 0x200000))", pulse_start)
    pulse = control[pulse_start:pulse_end].rstrip()
    pulse_replacements = [
        ("rand()", "recvx_actor_source_rand()"),
        ("op->ct1++;", "op->ct1 = recvx_actor_item_pulse_add(op->ct1, 1);"),
        ("op->ayp += 8192;", "op->ayp = recvx_actor_item_pulse_add(op->ayp, 8192);"),
        ("(op->ct1 + 1)", "recvx_actor_item_pulse_add(op->ct1, 1)"),
    ]
    pulse_adapted = pulse
    for before, after in pulse_replacements:
        if pulse_adapted.count(before) != 1: raise ValueError("Item pulse source operand drift: " + before)
        pulse_adapted = pulse_adapted.replace(before, after, 1)
    inverse = pulse_adapted
    for before, after in reversed(pulse_replacements): inverse = before.join(inverse.rsplit(after, 1))
    if inverse != pulse: raise ValueError("Item pulse inverse drift")
    parts.append("void recvx_actor_raw_item_pulse(O_WRK* op)\n{\n" + pulse_adapted + "\n}")
    receipts.append({"function": "bhControlObjItm:item-aspd", "complete": False,
        "classification": "existing-source-slice-owner-rewire-not-new-body",
        "source_file": "src/ps2/veronica/prog/objitm.c",
        "original_sha256": hashlib.sha256(pulse.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(pulse_adapted.encode()).hexdigest(),
        "generated_symbol": "recvx_actor_raw_item_pulse", "replacements": pulse_replacements,
        "inverse_matches_source": True, "caller": "Monitor adopted item pulse phase",
        "owner": "actual room actor source.items with field-delta room publication; same live SYS RNG",
        "remaining": "complete ObjItm order/list/model and pre-tail draw"})
    diffs.extend(difflib.unified_diff(pulse.splitlines(True),pulse_adapted.splitlines(True),
        "bhControlObjItm.item-aspd.original","bhControlObjItm.item-aspd.actor-owner"))
    # Exact item subloop: not the complete bhControlObjItm or another ledger body.
    item_control = function(source("src/ps2/veronica/prog/objitm.c"), "bhControlObjItm")
    if hashlib.sha256(item_control.encode()).hexdigest() != '0ccde80d28515d5213bc0595930a6a0c1275654ceece09db3d9fdd6e5311e92a':
        raise ValueError("Item ordered caller body drift")
    item_start = item_control.index("            for (i = 0; i < rom->itm_n; i++, op++)")
    item_brace = item_control.index("{", item_start)
    item_depth, item_end = 1, item_brace + 1
    while item_depth:
        item_depth += (item_control[item_end] == "{") - (item_control[item_end] == "}")
        item_end += 1
    item_loop = item_control[item_start:item_end]
    if hashlib.sha256(item_loop.encode()).hexdigest() != 'cd8f5c6352bc56d547104c9edf3cfd35c3c73826fa4371964dc017f0cd0d8f11':
        raise ValueError("Item ordered source range drift")
    item_replacements = [('for (i = 0; i < rom->itm_n; i++, op++)', 'for (i = 0; i < rom->itm_n; i++)'), ('            {\n                if ((!(op->stflg', '            {\n                op = &recvx_actor_source_active->items[i];\n                if ((!(op->stflg'), ('rand()', 'recvx_actor_source_rand()'), ('op->ct1++;', 'op->ct1 = recvx_actor_item_pulse_add(op->ct1, 1);'), ('op->ayp += 8192;', 'op->ayp = recvx_actor_item_pulse_add(op->ayp, 8192);'), ('(op->ct1 + 1)', 'recvx_actor_item_pulse_add(op->ct1, 1)'), ('bhControlAlphaFadeObject(op);', 'recvx_actor_item_service(op,0u);'), ('bhCalcModel((BH_PWORK*)op);', 'recvx_actor_item_service(op,1u);')]
    item_adapted = item_loop
    for before, after in item_replacements:
        if item_adapted.count(before) != 1: raise ValueError("Item ordered operand drift: " + before)
        item_adapted = item_adapted.replace(before, after, 1)
    item_spans = []
    for tag, a0, a1, b0, b1 in actor_opcodes(item_loop, item_adapted):
        if tag != "equal": item_spans.append({"source_start":a0,"source_end":a1,
            "generated_start":b0,"generated_end":b1,"source":item_loop[a0:a1],"generated":item_adapted[b0:b1]})
    item_inverse = item_adapted
    for span in reversed(item_spans):
        a, b = span["generated_start"], span["generated_end"]
        if item_inverse[a:b] != span["generated"]: raise ValueError("Item ordered inverse span drift")
        item_inverse = item_inverse[:a] + span["source"] + item_inverse[b:]
    if item_inverse != item_loop: raise ValueError("Item ordered inverse differs")
    parts.append("void recvx_actor_raw_items_ordered(void)\n{\n    O_WRK *op;\n    int i;\n" + item_adapted + "\n}")
    receipts.append({"function": "bhControlObjItm:item-loop", "complete": False,
        "classification": "existing-caller-subloop-not-complete-body-or-new-ledger-identity",
        "source_file": "src/ps2/veronica/prog/objitm.c",
        "original_sha256": hashlib.sha256(item_loop.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(item_adapted.encode()).hexdigest(),
        "caller_body_sha256": hashlib.sha256(item_control.encode()).hexdigest(),
        "source_range": [item_start, item_end], "generated_symbol": "recvx_actor_raw_items_ordered",
        "replacements": item_replacements, "adaptation_spans":item_spans,"inverse_matches_source": True,
        "caller": "Monitor one entered item pass after object services, original sp4/cb gates",
        "owner": "actual source.items backup/pv/scalar plus reached typed room model/material services",
        "remaining": "complete object caller/equipment/stored32/source draw and runtime parity"})
    diffs.extend(difflib.unified_diff(item_loop.splitlines(True), item_adapted.splitlines(True),
        "bhControlObjItm.item-loop.original", "bhControlObjItm.item-loop.actor-owner"))
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "actor_source_types.h").write_text(notice + types_prefix + "\n".join(layouts) + "\n", encoding="utf-8", newline="\n")
    (out / "actor_source_family.c").write_text(notice + "\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    # Mode4's complete reset retains the same prepared BH_PWORK and EXP0.
    # Hair/egg dependencies refuse only at their original reached service.
    reset_source = source("src/ps2/veronica/prog/player.c")
    info = re.search(r"const float PlyInfo\[4\]\[2\].*?};", reset_source, re.S)
    if not info: raise ValueError("Reset PlyInfo source drift")
    reset_parts = [info[0].replace("const float PlyInfo", "static const float reset_PlyInfo")]
    reset_rows, reset_patches = [], []
    for name in ("bhCheckMothEgg", "bhResetPlayer"):
        old = extract(reset_source,name)
        replacements = [("void " + name + "()", "static int source_" + name + "(PlayerResetContext *ctx)")]
        if name == "bhResetPlayer":
            replacements += [
                # This entire identical bhSetPlayer/bhResetPlayer case0 range
                # already has one session owner in player_resource. Do not
                # follow its bridge with writes into unused source shadow[2].
                (old[old.index("        bhSetObject(lkmtab, 2, (unsigned char*)plp);"):old.index("        break;", old.index("        bhSetObject(lkmtab, 2, (unsigned char*)plp);"))],
                 "        if (player_reset_attachment(ctx)) return RECVX_ROOM_REQUIRED;\n"),
                (old[old.index("        bhSetObject(&lkmtab[1], 2, (unsigned char*)plp);"):old.index("        break;", old.index("        bhSetObject(&lkmtab[1], 2, (unsigned char*)plp);"))],
                 "        if (player_reset_attachment(ctx) != RECVX_ROOM_OK) return RECVX_ROOM_REQUIRED;\n"),
                ("bhCheckMothEgg();", "if (source_bhCheckMothEgg(ctx)) return RECVX_ROOM_REQUIRED;"),
                ("bhCheckSubPack();", "if (player_reset_subpack(ctx)) return RECVX_ROOM_REQUIRED;"),
                ("plp->mlwP->owP[7].flg  |= 0x8;", "if (player_reset_arm(ctx,7u)) return RECVX_ROOM_REQUIRED;"),
                ("plp->mlwP->owP[11].flg |= 0x8;", "if (player_reset_arm(ctx,11u)) return RECVX_ROOM_REQUIRED;"),
                ("PlyInfo", "reset_PlyInfo"), ("sys->ply_id", "ctx->player_id"),
                ("sys->ply_stflg", "ctx->saved_status"), ("sys->ply_hp", "ctx->saved_hp"),
                ("epp = ene;", "epp = ctx->owner->source.actors;"),
            ]
        else:
            replacements += [("bhSetEnemy(&egg, 0);", "if (player_reset_spawn_egg(ctx,&egg)) return RECVX_ROOM_REQUIRED;")]
        replacements += [("plp->", "ctx->player->")]
        new = old
        for before,after in replacements:
            if before not in new: raise ValueError(name + " reset dependency drift: " + before)
            new = new.replace(before,after)
        last = new.rfind("}")
        new = new[:last] + "    return RECVX_ROOM_OK;\n" + new[last:]
        inverse = new.replace("    return RECVX_ROOM_OK;\n", "")
        for before,after in reversed(replacements): inverse = inverse.replace(after,before)
        if inverse != old: raise ValueError(name + " reset full-body inverse drift")
        reset_parts.append(new)
        reset_rows.append({"function":name,"source_file":"src/ps2/veronica/prog/player.c",
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
            "complete":True,"inverse_matches_source":True,"replacements":replacements,
            "caller":"Monitor mode4 case5 after READEND -> reset -> existing complete stand",
            "owner":"prepared destination BH_PWORK/live EXP0 and installed native body O_WORK",
            "remaining":"profile0 ponytail and profile3 glasses install through the same session object2 owner; runtime parity remains open"})
        reset_patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="player.c:"+name,tofile="player_reset.inc:source_"+name))
    (out/"player_reset.inc").write_text(notice+"\n\n".join(reset_parts)+"\n",encoding="utf-8",newline="\n")
    (out/"player_reset.json").write_text(json.dumps({"upstream":PIN,"functions":reset_rows,
        "table_source_sha256":hashlib.sha256(info[0].encode()).hexdigest()},indent=2)+"\n",encoding="utf-8",newline="\n")
    (out/"player_reset.patch").write_text("".join(reset_patches),encoding="utf-8",newline="\n")
    # The complete pure-C dispatcher is shared by actor and weapon hosts.
    # Axis rotation services retain their existing backend and rejection owners.
    rotation_original = function(source("src/ps2/veronica/prog/ps2_NaMatrix.c"), "njRotateXYZ")
    rotation_replacements = [
        ("NJS_MATRIX *m", "RECVX_ROTATE_MATRIX *m"),
        ("Angle ", "int "),
        ("pNaMatMatrixStuckPtr", "RECVX_ROTATE_CURRENT_MATRIX"),
    ]
    rotation = rotation_original
    for before, after in rotation_replacements:
        if before not in rotation:
            raise ValueError("Matrix dispatcher source drift: " + before)
        rotation = rotation.replace(before, after)
    inverse = rotation
    for before, after in reversed(rotation_replacements):
        inverse = inverse.replace(after, before)
    if inverse != rotation_original:
        raise ValueError("Matrix dispatcher complete-body inverse drift")
    (out / "matrix_rotate_xyz.inc").write_text(notice + rotation, encoding="utf-8", newline="\n")
    rotation_row = {
        "function": "njRotateXYZ", "source_file": "src/ps2/veronica/prog/ps2_NaMatrix.c",
        "complete": True, "original_sha256": hashlib.sha256(rotation_original.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(rotation.encode()).hexdigest(),
        "replacements": rotation_replacements, "inverse_matches_source": True,
        "consumers": [
            {"file": "native/src/versions/ps2/runtime/actor_graph_host.c", "symbol": "njRotateXYZ",
             "matrix_type": "NJS_MATRIX", "current_owner": "&recvx_actor_source_active->current_matrix",
             "callers": ["bhCalcModel", "bhCalcFixOffset", "bhCalcLinkModel", "bhEff302"]},
            {"file": "native/src/versions/ps2/runtime/weapon_fire_source_host.c", "symbol": "recvx_weapon_rotate_xyz",
             "matrix_type": "void", "current_owner": "(void *)current",
             "callers": ["bhSetGunFire", "bhDrawWeaponEffect", "njRotateEx"]},
        ],
        "boundary": "Complete source NULL selection and Z/Y/X dispatch only; existing per-axis numeric backend and caller storage admission retained; weather deferred-angle adapter excluded",
    }
    (out / "matrix_rotate_xyz.json").write_text(json.dumps({"upstream": PIN, "functions": [rotation_row]}, indent=2) + "\n", encoding="utf-8", newline="\n")
    (out / "matrix_rotate_xyz.patch").write_text("".join(difflib.unified_diff(
        rotation_original.splitlines(True), rotation.splitlines(True),
        fromfile="ps2_NaMatrix.c:njRotateXYZ", tofile="matrix_rotate_xyz.inc:njRotateXYZ")), encoding="utf-8", newline="\n")
    evidence = WORKSPACE / "source/build/reports/data/actor_source_family"
    evidence.mkdir(parents=True, exist_ok=True)
    (evidence / "source.json").write_text(json.dumps({"upstream": PIN, "functions": receipts,
        "PS2_BH_PWORK_size": 1408, "PS2_pool_count": 128,
        "headshot_family": {"effect_ids": [356, 362, 363, 370, 371, 372, 373],
                            "test_default": True, "test_source_weapons": [3, 4, 5],
                            "test_kills": {"zombie": "headshot", "Cerberus": 1, "Gulp Worm": 3,
                                           "Bandersnatch": 1, "Bat": 1, "Albinoid Infant": 1, "Albinoid Adult": 1, "Tentacle": 1},
                            "albinoid_adult_test_source_weapons": [3, 4, 5, 6, 7],
                            "tentacle_test_source_weapons": [3, 4, 5, 6, 7],
                            "configuration": "handgun_kills.all overrides per-species switches; defaults true/false",
                            "future_species": "registered policy only; original controller/damage owner remains required",
                            "test_patches": ["bhEne01_DmgCheckType00/weapon-eligibility",
                                             "bhEne01_CheckExpHead/optional-test"],
                            "head_visibility": "optional native presentation sidecar; not original CutHead mesh behavior"},
        "scope": "source family consumed by validation and the production room actor graph: pool/control/event-motion, full zombie initializer, shared original damage calculation with ID-owned tables, complete Cerberus controller/init/move/brain/grab/damage/death family with checked native collision pointer sidecars, player ordinary stair interaction/scripted entry/up/down/paired retirement with original motion and foot anchors, collision/model services, idle child controllers, Move/Nage/Damage/Die dispatch spine, contact/steering/search/blood/frame effects, original sprite-particle allocation/update and push collision over checked native owners; unsupported services remain REQUIRED",
        "zombie_expansion": {"scalar_bytes": 176, "child_pointer_offsets": list(range(0, 36, 4)),
                             "reinit_preserves_children": 7, "reinit_preserves_scalar_offsets": [36],
                             "full_initializer_original_sha256": hashlib.sha256(init.encode()).hexdigest()}}, indent=2) + "\n", encoding="utf-8", newline="\n")
    (evidence / "portability.diff").write_text("\n".join(diffs), encoding="utf-8", newline="\n")
    # Full-source receipt includes consumers outside the compiled prefix. It
    # deliberately does not claim that later controller pointer casts work.
    inventory = {}
    for filename in ("en01.c", "en01sub.c"):
        text = source("src/ps2/veronica/prog/" + filename)
        inventory[filename] = [{"line": number, "source": line.strip()}
            for number, line in enumerate(text.splitlines(), 1)
            if re.search(r"exp0|(?:EXP0|[A-Z]+_EXP0)_", line)]
    (evidence / "expansion_accesses.json").write_text(json.dumps({
        "upstream": PIN, "scope": "source inventory, not completed controller adaptation",
        "body_child_pointer_offsets": list(range(0, 36, 4)),
        "native_body_ATR_pointer_offsets": [112, 116],
        "deferred_body_ATR_pointer_offsets": [],
        "child_layouts": "en01sub has separate 112/32-byte allocations and object/work pointer slots; do not use ID1 layout",
        "files": inventory}, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"Generated actor source family: {len(receipts)} bodies/blocks; upstream unchanged")


if __name__ == "__main__":
    main()
