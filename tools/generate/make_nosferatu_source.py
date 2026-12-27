"""Adopt the pinned Nosferatu controller and reached combat effects."""
from actor_diff import actor_opcodes
import hashlib
import re

from make_pad_source import source
from make_title_state import extract


ROOT = "src/ps2/veronica/prog/en15.c"
ENTRY = ("bhEne15", "Init", "Move", "Stand", "__attack", "CloseTurn", "Chase",
         "__goalAng", "_goalAng", "_goalAng2", "KeepFar", "bhEne15_RotChar",
         "target_direction", "target_distance", "SetMtnSE", "GetRelay", "SetMtn",
         "ReqMtn", "LockLeg")
COMBAT = ("Attack", "Throw", "SetPlyMtn", "bhEne15_AttackPlayerCC",
          "bhEne15_AttackPlayerBC", "AbleToFall", "_DrivePlayer", "DrivePlayer",
          "SlidePlayer", "StandupPlayer", "FallingPlayer", "FallDiePlayer",
          "HoldPlayer", "FlyingPlayer", "DiePlayer", "VacumeToPoint", "SetSmoke")
DAMAGE = ("CheckDamage", "Damage", "Die", "NearestCapsule", "bhEne_SetPoison", "_bhEne_SetPoison")
POISON = ("SpecialAttack", "bhEne15_AttackPlayerSS", "_bhEne_SetPoison2",
          "PoisonAttack", "AddWindForce", "bhEff_E15_Poison")


def append_nosferatu(parts, record, receipts):
    original = source(ROOT)
    if hashlib.sha256(original.encode()).hexdigest() != "f7fe4cc3134e58b88c15c606e9c095141ab0a1fcba5e81180b7be129b062c541":
        raise ValueError("Nosferatu pinned source drift")

    header = source("include/ps2/veronica/prog/en15.h")
    if hashlib.sha256(header.encode()).hexdigest() != "b0b5fa5f3c7c5a8a7b3a89619e39cd368201b560a8530289f15345d329b09dfb":
        raise ValueError("Nosferatu pinned layout drift")
    types = ("MTN_RELAY", "MTN_RELAY_RELAY", "MTN_SE_TBL", "LEGLOCK_LIST", "LEGLOCK_TAB", "ATTACK_COL", "ATTACK_COL_TBL",
             "UVINFO", "EFF_INFO", "WPNDG_TBL", "COMBO_EFF")
    tables = ("SdwTab", "rfoot_joint_tree", "lfoot_joint_tree", "lrl_walk", "lrl_a1",
              "lrl_a2", "lrl_fldmg", "lrl_bldmg", "lrl_crdmg", "lrl_dummy", "leglock_tab",
              "CapColTab", "flip_tree", "mtn_relay", "mtn_relay_relay",
              "attack1_col_joint", "attack2_col_joint", "attack3_col_joint", "attack_col_tab",
              "Mode_func", "Move_func", "Ply_func", "uvinfo1_1", "uvinfo1_2",
              "uvinfo1_3", "uvinfo2_1", "uvinfo2_2", "eff_info",
              "WpnDamageTbl", "CombWepTbl", "CombJointTbl", "Combo_Eff", "prt_blood_tbl")
    local_names = (*ENTRY, *COMBAT, *POISON[:-1], *DAMAGE, *types, *tables)
    rename = re.compile(r"\b(?:" + "|".join(local_names) + r")\b")

    def namespaced(body):
        return rename.sub(lambda m: ("recvx_raw_bhEne15" if m[0] == "bhEne15"
                                      else "recvx_en15_" + m[0]), body)

    def record_body(name, old, body, complete=True):
        new = re.sub(r"[ \t]+(?=\n)", "", namespaced(body))
        if name == "ReqMtn":
            replacements = (("ReqMtn(", "recvx_en15_ReqMtn("),
                            ("EXP0_S(0x58) = mtn_no;", "EXP0_S(0x58) = (short)mtn_no;"))
            record("en15/" + name, old, new, replacements=replacements)
            # Keep the portability diff label and index the complete body by its source identifier.
            receipts[-1].update(function=name, source_file=ROOT, complete=complete,
                                generated_symbol="recvx_en15_ReqMtn",
                                classification="complete-source-production-wired",
                                caller="Nosferatu movement, attack and damage modes; consumed by SetMtn",
                                owner="Live Nosferatu BH_PWORK expansion motion request at offset 0x58")
            return
        record("en15/" + name, old, new)
        receipts[-1].update(source_file=ROOT, complete=complete,
                            classification=("complete-source-production-wired" if complete
                                            else "source-partial-required"),
                            caller="bhControlEnemy ID15 -> bhEne15",
                            owner="Live BH_PWORK and current room model, motion and sound services")

    for name in types:
        declaration = re.search(r"typedef (?:struct|union) \w+\s*(\{[^}]*\}\s*" + name + r");", header)[1]
        declaration = re.sub(r"[ \t]*(?://[^\n]*)?(?=\n)", "", declaration)
        kind = "union" if name == "ATTACK_COL" else "struct"
        if name == "EFF_INFO":
            declaration = declaration.replace("UVINFO*", "const UVINFO*")
        parts.append(namespaced("typedef " + kind + " " + declaration + ";"))
    parts.append("static void recvx_actor_player_clear_flag(unsigned int *flg, unsigned int bit);")
    parts.append("static void recvx_actor_player_set_flag(unsigned int *flg, unsigned int bit);")
    parts.append("void npDistanceP2C(NJS_POINT3 *position, NJS_CAPSULE *capsule, NJS_POINT3 *hit);")
    parts.append("void CallPlayerVoice(int number);")
    for name in (*ENTRY, *COMBAT, *POISON, *DAMAGE):
        signature = extract(original, name).split("{", 1)[0].split("//", 1)[0].strip()
        if name in ("bhEne15_RotChar", "bhEne15_AttackPlayerCC", "bhEne15_AttackPlayerBC",
                    "bhEne15_AttackPlayerSS", "bhEne_SetPoison"):
            signature = "static " + signature
        if name == "bhEne_SetPoison":
            signature = signature.replace("BT_WORK* bt", "const BT_WORK* bt")
        parts.append(namespaced(signature + ";"))
    collision_path = "src/ps2/veronica/prog/ps2_NaColi.c"
    for name in ("njCheckPlane4IncludePoint", "njCollisionCheckBC2"):
        old = extract(source(collision_path), name)
        new = "static " + old
        new = new.replace("int " + name + "(", "int recvx_en15_" + name + "(")
        new = new.replace("&& (njCheckPlane4IncludePoint(", "&& (recvx_en15_njCheckPlane4IncludePoint(")
        new = re.sub(r"[ \t]+(?=\n)", "", new)
        record("en15-collision/" + name, old, new)
        receipts[-1].update(source_file=collision_path, complete=True, caller="Nosferatu melee box/capsule",
                            owner="original quadrilateral tests and shared capsule collision")
    parts.append("""static void recvx_en15_player_blood(BH_PWORK *player)
{
    recvx_core53_blood(player, 0, 1);
}
static const RecvxWindState *recvx_en15_poison_wind(void)
{
    const RecvxWindState *wind=recvx_actor_source_active->effect_wind;
    if(!wind)recvx_actor_source_require("nosferatu.poison.wind-owner");
    if(!isfinite(wind->strength) || !isfinite(wind->previous_strength))
        recvx_actor_source_invalid("nosferatu.poison.wind-nonfinite");
    return wind;
}
""")

    for name in tables:
        table = re.search(r"^static [^\n]*\b" + name + r"\[[^\n]*?=.*?};", original, re.M | re.S)[0]
        if name.startswith("uvinfo") or name in ("eff_info", "WpnDamageTbl", "Combo_Eff", "prt_blood_tbl"):
            table = table.replace("static ", "static const ", 1)
        parts.append(re.sub(r"[ \t]+(?=\n)", "", namespaced(table)))
    parts.append('''
int recvx_nosferatu_motion_remap(const void *table, const char **bytes, size_t *size)
{
    if (table != recvx_en15_flip_tree) return -1;
    *bytes = (const char *)recvx_en15_flip_tree;
    *size = sizeof(recvx_en15_flip_tree);
    return 0;
}

int recvx_nosferatu_damage_tables(COMBWEP_WORK **weapons, size_t *weapon_count,
    COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapons = recvx_en15_CombWepTbl;
    *weapon_count = sizeof(recvx_en15_CombWepTbl) / sizeof(*recvx_en15_CombWepTbl);
    *joints = recvx_en15_CombJointTbl;
    *joint_count = sizeof(recvx_en15_CombJointTbl) / sizeof(*recvx_en15_CombJointTbl);
    return 0;
}

#define EXP0_I(o) (*(int *)(epw->exp0 + (o)))
#define EXP0_S(o) (*(short *)(epw->exp0 + (o)))
#define MTN_NO_CHECK(p) ((p)->mtn_no == 2u ? 0 : (p)->mtn_no == 3u ? 1 : 2)
#define poison_attack_wait (recvx_actor_source_active->nosferatu_poison_attack_wait)
#define poison_eff_wait (recvx_actor_source_active->nosferatu_poison_effect_wait)
''')

    for name in (*ENTRY, *COMBAT):
        old = extract(original, name)
        new = old
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = re.sub(r"epw->mlwP->owP\[(\d+)\]\.mtx", r"recvx_actor_model_joint_work(epw->mlwP, \1)->mtx", new)
        if name not in ("HoldPlayer", "FlyingPlayer"):
            new = re.sub(r"\bowk\[(\d+)\]\.mtx", r"recvx_actor_model_joint_work(epw->mlwP, \1)->mtx", new)
            if new != old and not re.search(r"\bowk\[", new):
                new = re.sub(r"(?m)^[ \t]*(?:O_WORK\* owk;|owk = epw->mlwP->owP;)\n", "", new)
        new = new.replace("~0x2000000", "~0x2000000u").replace("~6;", "~6u;")
        new = new.replace("epw->mdflg &= ~4;", "epw->mdflg &= ~4u;").replace("epw->mdflg &= ~2;", "epw->mdflg &= ~2u;")
        if name == "bhEne15":
            new = new.replace("Mode_func[epw->mode0](epw);",
                              'Mode_func[recvx_actor_nosferatu_mode(epw->mode0, 6u)](epw);')
            new = new.replace("Ply_func[epw->mode3](epw);",
                              "Ply_func[recvx_actor_nosferatu_mode(epw->mode3, 8u)](epw);")
        elif name == "Init":
            clear_flag = "bhCrFlg(sys->ev_flg, 57);"
            if new.count(clear_flag) != 1:
                raise ValueError("Nosferatu event flag operand drift")
            new = new.replace(clear_flag,
                              "recvx_actor_player_clear_flag(recvx_actor_player_event_flags(57u), 57u);")
            start = new.index("        epw->exp0 = bhGetFreeMemory")
            end = new.index("\n    }", start)
            new = new[:start] + "        epw->exp0 = recvx_actor_nosferatu_allocate(epw);" + new[end:]
            new = new.replace("epw->mtn_no = -1;", "epw->mtn_no = UINT32_MAX;")
            new = new.replace("epw->mtn_no = EXP0_S(0x58);", "epw->mtn_no = (unsigned short)EXP0_S(0x58);")
        elif name == "Move":
            new = new.replace("Move_func[epw->mode1](epw);",
                              "Move_func[recvx_actor_nosferatu_mode(epw->mode1, 5u)](epw);")
        elif name == "SetMtnSE":
            new = new.replace("static MTN_SE_TBL", "static const MTN_SE_TBL")
            new = new.replace("{  -1,", "{  UINT32_MAX,").replace("!= -1;", "!= UINT32_MAX;")
            new = new.replace("RequestEnemySe(GetLocalEneNo(epw), (NJS_POINT3*)&epw->px, mtn_se_tbl[i].seno);",
                              "recvx_actor_request_enemy_sound((unsigned)sys->enow, (NJS_POINT3*)&epw->px, mtn_se_tbl[i].seno);")
        elif name == "__attack":
            new = new.replace("case 47 ... 54:", "\n".join(f"        case {i}:" for i in range(47, 55)).lstrip())
            new = new.replace("(0 <= target_distance(epw))", "(0.0f <= target_distance(epw))")
        elif name == "bhEne15_RotChar":
            new = new.replace("void bhEne15_RotChar", "static void bhEne15_RotChar")
            new = new.replace("add_ang & 0x80000000", "(unsigned)add_ang & 0x80000000u")
        elif name == "GetRelay":
            new = new.replace("epw->mnwP[epw->mtn_no].frm_num",
                              "recvx_actor_nosferatu_motion_frames(epw)")
            new = new.replace("found = FALSE;", "found = 0;").replace("found = TRUE;", "found = 1;")
        elif name == "SetMtn":
            new = new.replace("epw->mtn_no  = relay->next_mtn_no;", "epw->mtn_no  = (unsigned short)relay->next_mtn_no;")
            new = new.replace("epw->mtn_no  = EXP0_S(88);", "epw->mtn_no  = (unsigned short)EXP0_S(88);")
        elif name == "ReqMtn":
            new = new.replace("= mtn_no;", "= (short)mtn_no;")
        if name in COMBAT:
            new = new.replace("bhSetMotion(plp,", "recvx_actor_source_set_motion(plp,")
            new = new.replace("njRotate(", "recvx_actor_spider_rotate(")
            new = new.replace("njCollisionCheckBC2(", "recvx_en15_njCollisionCheckBC2(")
            new = new.replace("bhEne_SetBloodEffect(plp, 1, -1)", "recvx_en15_player_blood(plp)")
            new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
            new = new.replace("RequestEnemySe(GetLocalEneNo(epw),", "recvx_actor_request_enemy_sound((unsigned)sys->enow,")
            new = re.sub(r"\brand\(\)", "recvx_actor_source_rand()", new)
            new = new.replace("njRandom()", "((float)recvx_actor_source_rand() / 2147483648.0f)")
            new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "recvx_actor_nosferatu_motion_frames(epw)")
            new = new.replace("plp->mnwP[plp->mtn_no].frm_num", "recvx_actor_nosferatu_player_motion_frames()")
            new = re.sub(r"rom->posp\[(\d)\]\.p([xz])", lambda m:
                         f"recvx_actor_object_path_position({m[1]}, {0 if m[2] == 'x' else 2}u)", new)
            new = re.sub(r"&epw->mlwP->owP\[(attack_col_tab[^;]+?\])\]\.mtx",
                         r"recvx_actor_model_joint_matrix(epw->mlwP, \1)", new)
            new = re.sub(r"&recvx_actor_model_joint_work\(epw->mlwP, (\d+)\)->mtx",
                         r"recvx_actor_model_joint_matrix(epw->mlwP, \1)", new)
            new = re.sub(r"plp->mlwP->owP\[(j|1)\]\.mtx",
                         r"recvx_actor_model_joint_work(plp->mlwP, \1)->mtx", new)
            new = new.replace("&pp->mlwP->owP[1]", "recvx_actor_model_joint_work(pp->mlwP, 1)")
            new = re.sub(r"(owk = )(epw|plp)->mlwP->owP;", r"\1recvx_actor_model_joint_work(\2->mlwP, 1);", new)
            new = new.replace("owk[1].mtx", "owk->mtx")
            if name in ("bhEne15_AttackPlayerCC", "bhEne15_AttackPlayerBC"):
                guard = re.compile(r"(?m)^([ \t]+)for \(j = 0;")
                new, count = guard.subn(
                    lambda m: m[1] + 'if (plp->mlwP->obj_num > 64u)\n' +
                    m[1] + '    recvx_actor_source_invalid("nosferatu.player.damage-joint-count");\n' +
                    m[0], new)
                if count != 1:
                    raise ValueError("Nosferatu player damage joint loop drift")
            if name == "HoldPlayer":
                new = new.replace("NJS_VECTOR _v;\n        NJS_POINT3 pos;", "NJS_POINT3 pos;")
            new = new.replace("recvx_actor_model_joint_work(plp->mlwP, j)",
                              "recvx_actor_model_joint_work(plp->mlwP, (int)j)")
            new = re.sub(r"(&= ~0x[0-9a-fA-F]+);", r"\1u;", new)
            new = new.replace("sys->ts_flg |= 0x4000;", "recvx_actor_nosferatu_gameover();")
            new = new.replace("int _mtnno;", "int _mtnno = -1;")
            new = new.replace("SetPlyMtn(_mtnno);", "SetPlyMtn(recvx_actor_nosferatu_reaction_motion(_mtnno));")
            new = new.replace("float latest;", "float latest = 0.0f;").replace("int kno;", "int kno = 0;")
            new = new.replace("int j;", "unsigned j;").replace("plp->djnt_no = kno;", "plp->djnt_no = (short)kno;").replace("kno = j;", "kno = (int)j;")
            if name in ("bhEne15_AttackPlayerCC", "bhEne15_AttackPlayerBC"):
                new = "static " + new
            new = new.replace("plp->spd = plp->spd;", "")
            new = re.sub(r"\n[ \t]*\n[ \t]*\n", "\n\n", new)
        record_body(name, old, new)
        if name in COMBAT:
            adapted = re.sub(r"[ \t]+(?=\n)", "", namespaced(new))
            spans = [(a,b,c,d,old[a:b]) for tag,a,b,c,d in
                     actor_opcodes(old, adapted) if tag != "equal"]
            inverse = adapted
            for a,b,c,d,original_span in reversed(spans):
                inverse = inverse[:c] + original_span + inverse[d:]
            if inverse != old:
                raise ValueError("Nosferatu combat inverse drift: " + name)
            receipts[-1].update(inverse_matches_source=True, inverse_span_count=len(spans))

    for name in DAMAGE:
        old = extract(original, name)
        new = re.sub(r"epw->mlwP->owP\[([^\[\]]+)\]\.mtx",
                     r"recvx_actor_model_joint_work(epw->mlwP, \1)->mtx", old)
        new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "recvx_actor_nosferatu_motion_frames(epw)")
        new = re.sub(r"(&= ~0x[0-9A-Fa-f]+);", r"\1u;", new)
        new = new.replace("-rand() / -2147483648.0f", "(float)recvx_actor_source_rand() / 2147483648.0f")
        new = new.replace("njRandom()", "((float)recvx_actor_source_rand() / 2147483648.0f)")
        if name == "CheckDamage":
            new = new.replace("FALSE", "0").replace("TRUE", "1")
            new = new.replace("bhStFlg(sys->ev_flg, 57);", "recvx_actor_player_set_flag(recvx_actor_player_event_flags(57u), 57u);")
            new = new.replace("bhEne_SetBloodEffect5(", "recvx_core53_blood(")
            new = new.replace("epw->total_dam *= 20;", "recvx_actor_nosferatu_multiply_damage(epw, 20);")
            new = new.replace("epw->total_dam *= 5;", "recvx_actor_nosferatu_multiply_damage(epw, 5);")
            new = new.replace("epw->hp -= epw->total_dam;", """if ((int64_t)epw->hp - epw->total_dam < INT32_MIN ||
        (int64_t)epw->hp - epw->total_dam > INT32_MAX)
        recvx_actor_source_invalid("nosferatu.damage.hp-overflow");
    epw->hp -= epw->total_dam;""")
            new = new.replace("        NearestCapsule(epw, (NJS_POINT3*)&epw->dpx, &cap, &jnt);",
                              '        if (!NearestCapsule(epw, (NJS_POINT3*)&epw->dpx, &cap, &jnt))\n'
                              '            recvx_actor_source_require("nosferatu.damage.nearest-capsule");')
        elif name == "NearestCapsule":
            new = new.replace("    while ((ctab->jnt_a != 0) && (ctab->jnt_b != 0) && (ctab->cap_r != 0))\n    {",
                              "    for (;;)\n    {\n        recvx_actor_cpcl_row(epw, ctab);\n"
                              "        if (!ctab->jnt_a || !ctab->jnt_b || !ctab->cap_r) break;")
            new = new.replace("            ctab++;\n", "            ctab++;\n            recvx_actor_cpcl_row(epw, ctab);\n", 1)
            new = new.replace("NJS_CAPSULE top;", "NJS_CAPSULE top = {0};")
            new = new.replace("short topjnt;", "short topjnt = 0;").replace("float topdis;", "float topdis = 0.0f;")
            new = new.replace("    *dest = top;", "    if (notop) return 0;\n    *dest = top;")
        elif name == "bhEne_SetPoison":
            new = "static " + new.replace("BT_WORK* bt)", "const BT_WORK* bt)")
            new = new.replace("BT_WORK* btp;", "const BT_WORK* btp;")
            new = new.replace("owk = &epw->mlwP->owP[epw->djnt_no];", "owk = recvx_actor_model_joint_work(epw->mlwP, epw->djnt_no);")
            new = new.replace("            btp = &bt[epw->djnt_no];",
                              '            if ((unsigned)epw->djnt_no >= sizeof(prt_blood_tbl) / sizeof(*prt_blood_tbl))\n'
                              '                recvx_actor_source_invalid("nosferatu.poison.blood-joint");\n'
                              '            btp = &bt[epw->djnt_no];')
            new = new.replace("epw->djnt_no = btp->lnk_obj;", "epw->djnt_no = (short)btp->lnk_obj;")
            new = new.replace("lcmat", "(&recvx_actor_source_active->local_matrix)")
            new = new.replace("plp->way);", "(short)plp->way);")
        elif name == "_bhEne_SetPoison":
            bind = "        eff[eno].exp0 = (unsigned char*)epw;"
            if new.count(bind) != 3:
                raise ValueError("Nosferatu linked poison emitter drift")
            new = new.replace(bind, bind + "\n        recvx_actor_nosferatu_poison_bind(eno, epw);")
        record_body(name, old, new)
        adapted = re.sub(r"[ \t]+(?=\n)", "", namespaced(new))
        inverse = adapted
        spans = [(a, b, c, d) for tag, a, b, c, d in
                 actor_opcodes(old, adapted) if tag != "equal"]
        for a, b, c, d in reversed(spans):
            inverse = inverse[:c] + old[a:b] + inverse[d:]
        if inverse != old:
            raise ValueError("Nosferatu damage inverse drift: " + name)
        receipts[-1].update(inverse_matches_source=True, inverse_span_count=len(spans))

    for name in POISON:
        old = extract(original, name)
        new = old
        new = new.replace("njRandom()", "((float)recvx_actor_source_rand() / 2147483648.0f)")
        new = new.replace("-rand() / -2147483648.0f", "(float)recvx_actor_source_rand() / 2147483648.0f")
        if name == "SpecialAttack":
            new = new.replace("&epw->mlwP->owP[10].mtx",
                              "recvx_actor_model_joint_matrix(epw->mlwP, 10)")
            new = new.replace("*(NJS_POINT3*)&eff[eno].xn = *splash_v;",
                              "*(NJS_POINT3*)&eff[eno].xn = *splash_v;\n"
                              "            recvx_actor_nosferatu_poison_bind(eno, epw);")
        elif name == "bhEne15_AttackPlayerSS":
            new = "static " + new
            new = new.replace("NJS_SPHERE plcol;", "NJS_SPHERE plcol;\n"
                              "    const O_WORK *joint = recvx_actor_model_joint_work(plp->mlwP, 5);")
            new = new.replace("plp->mlwP->owP[5].mtx", "joint->mtx")
            new = re.sub(r"NJM_RAD_ANG\((atan2f\([^)]*\))\)", r"(int)(\1 * (65536.0f / (2.0f * 3.141592f)))", new)
        elif name == "_bhEne_SetPoison2":
            new = new.replace("int eno;", "int eno;\n    BH_PWORK *emitter = recvx_actor_nosferatu_poison_parent(op);")
            new = new.replace("sys->ef.type = type;", "sys->ef.type = (unsigned short)type;")
            new = new.replace("*(NJS_VECTOR*)&eff[eno].xn = *(NJS_VECTOR*)&op->xn;",
                              "*(NJS_VECTOR*)&eff[eno].xn = *(NJS_VECTOR*)&op->xn;\n"
                              "        recvx_actor_nosferatu_poison_bind(eno, emitter);")
        elif name == "PoisonAttack":
            new = new.replace("    NJS_VECTOR attack_v;", "    NJS_VECTOR attack_v;\n    short *work;")
            new = new.replace("    if (*(short*)(*(unsigned char**)(op->exp0 + 0x2F0) + 0x5A) & 1)",
                              "    work = (short *)recvx_actor_nosferatu_poison_parent(op)->exp0;\n"
                              "    if (work[0x5A / sizeof(*work)] & 1)")
            for expr in (
                    "*(short *)(*(int *)(op->exp0 + 0x2F0) + 0x5C)",
                    "(*(short *)(*(int *)(op->exp0 + 0x2F0) + 0x5C))"):
                new = new.replace(expr, "work[0x5C / sizeof(*work)]")
        elif name == "AddWindForce":
            new, count = re.subn(
                r"(?m)^[ \t]*NJS_VECTOR vec2;",
                "    NJS_VECTOR vec2;\n    const RecvxWindState *wind = recvx_en15_poison_wind();", new)
            if count != 1:
                raise ValueError("Nosferatu wind declaration drift")
        elif name == "bhEff_E15_Poison":
            new = new.replace("UVINFO* uvp;", "const UVINFO* uvp;")
            new = new.replace(" = -1;", " = UINT32_MAX;")
            new = new.replace("RequestEnemySe(GetLocalEneNo((BH_PWORK*)op->exp0), (NJS_POINT3*)&op->px, 74505);",
                              "recvx_actor_nosferatu_poison_sound(op);")
            new = new.replace("                op->xn = (0.03f", "                const RecvxWindState *wind = recvx_en15_poison_wind();\n"
                              "                op->xn = (0.03f")
            new = new.replace("((0xFF - (op->ct0 * 17)) << 24) | 0xFFFFFF",
                              "((uint32_t)(0xFF - (op->ct0 * 17)) << 24) | 0xFFFFFFu")
        for before, after in (("windsb", "previous_strength"), ("windrb", "previous_angle"),
                              ("winds", "strength"), ("windr", "angle")):
            new = new.replace("sys->" + before, "wind->" + after)
        if any(word in new for word in ("0x2F0", "NJM_RAD_ANG", "GetLocalEneNo", "sys->wind")):
            raise ValueError("Nosferatu poison operand drift: " + name)
        adapted = re.sub(r"[ \t]+(?=\n)", "", namespaced(new))
        edits = [(a,b,c,d,old[a:b]) for tag,a,b,c,d in
                 actor_opcodes(old, adapted) if tag != "equal"]
        inverse = adapted
        for a,b,c,d,original_span in reversed(edits):
            inverse = inverse[:c] + original_span + inverse[d:]
        if inverse != old:
            raise ValueError("Nosferatu poison inverse drift: " + name)
        record_body(name, old, new)
        receipts[-1].update(caller="bhEne15 Attack -> shared effect ID397 (types 4, 2 and 3)",
                            owner="Shared source effect pool, ID15 expansion and model texture, live player and SYS wind/RNG",
                            inverse_matches_source=True, inverse_span_count=len(edits))

    parts.append("#undef MTN_NO_CHECK\n#undef poison_eff_wait\n#undef poison_attack_wait\n#undef EXP0_S\n#undef EXP0_I")

    effect_path = "src/ps2/veronica/prog/effsub5.c"
    effect_source = source(effect_path)
    effect_header = source("include/ps2/veronica/prog/effsub5.h")
    uv = re.search(r"typedef struct EFF5UVWHUC\s*(\{[^}]*\}\s*EFF5UVWHUC);", effect_header)[1]
    uv = re.sub(r"[ \t]*(?://[^\n]*)?(?=\n)", "", uv)
    parts.append("typedef struct " + uv.replace("EFF5UVWHUC", "RecvxEff225Uv") + ";")
    for name in ("bhEff224", "bhEff225"):
        old = extract(effect_source, name)
        new = old.replace("EFF5UVWHUC", "RecvxEff225Uv")
        new = new.replace("pEffect->type = (op->type - 1) % 4;",
                          "pEffect->type = (unsigned short)((op->type - 1) % 4);")
        new = new.replace("op->flg &= ~0x1000000;", "op->flg &= ~0x1000000u;")
        new = new.replace("op->tv[3].col = -1;", "op->tv[3].col = UINT32_MAX;")
        new = re.sub(r"[ \t]+(?=\n)", "", new)
        record("effsub5/" + name, old, new)
        receipts[-1].update(source_file=effect_path, complete=True,
                            classification="complete-source-production-wired",
                            caller="RM6100 event24 EffTypeSet -> bhControlEffect",
                            owner="Live linked room effect slot and shared transparent queue")
