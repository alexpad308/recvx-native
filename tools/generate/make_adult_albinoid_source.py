"""Adopt the pinned PS2 adult Albinoid and its electric effects."""

from actor_diff import actor_opcodes
import re

from make_pad_source import source
from make_title_state import extract


ROOT = "src/ps2/veronica/prog/"


def append_adult_albinoid(parts, layouts, record, receipts):
    def emit(file, name, old, new):
        # Reverse whole line spans, including unchanged whitespace in source context.
        orig, adapted = old.splitlines(True), new.splitlines(True)
        ops = actor_opcodes(orig, adapted)
        spans = [(c, d, orig[a:b], adapted[c:d]) for tag, a, b, c, d in ops if tag != "equal"]
        inverse = adapted.copy()
        for first, last, original, generated in reversed(spans):
            if inverse[first:last] != generated:
                raise ValueError("Adult Albinoid inverse span drift: " + name)
            inverse[first:last] = original
        if "".join(inverse) != old:
            raise ValueError("Adult Albinoid inverse drift: " + name)
        record(name, old, new)
        if name == "bhEne22_DmgChk":
            receipts[-1]["native_test_policy"] = "handgun_kills.albinoid_adult or handgun_kills.all, one accepted hit"
        receipts[-1].update(source_file=ROOT+file,
            generated_symbol="recvx_raw_bhEne22" if name == "bhEne22" else name,
            complete=bool(re.sub(r"\s+", "", old[old.index("{")+1:-1]).removesuffix("return;")),
            inverse_matches_source=True, replacements=spans,
            caller="bhControlEnemy ID22 / original electric effect dispatch",
            owner="room/slot generation, live BH_PWORK, collision, lighting and shared effect pool")

    header = source("include/ps2/veronica/prog/en22.h")
    for name in ("EN22_ATB_WORK", "EN22_MTN_WORK", "EN22_POINT2_XZ", "EN22_WEFF_WORK", "EN22_DEN_WORK"):
        layout = re.search(rf"typedef struct {name}\b.*?\}}[^;]*;", header, re.S)[0]
        layouts.append(re.sub(r"//[^\n]*", "", layout))

    text = source(ROOT+"en22.c")
    names = re.findall(r"^(?:void|int|O_WRK\*|unsigned int\*) (bhEne22\w*)\(", text, re.M)
    if len(names) != 56:
        raise ValueError("Adult Albinoid source inventory drift")
    namespace = re.compile(r"\b(CombWepTbl|CombJointTbl|ply_mtn4[2-5]b_pos)\b")
    tables = text[text.index("const char en22_flipTree"):text.index("void bhEne22_DmmyBrain(")]
    tables = namespace.sub(r"recvx_en22_\1", tables)
    for name in names:
        signature = extract(text, name).split("{", 1)[0].strip()
        if name == "bhEne22":
            signature = signature.replace(name, "recvx_raw_"+name, 1)
        parts.append(signature+";")
    parts.append(tables)
    parts.append(r'''
int recvx_adult_albinoid_remap(const void *table, const char **bytes, size_t *size)
{
    if (table != en22_flipTree) return -1;
    *bytes = en22_flipTree;
    *size = sizeof(en22_flipTree);
    return 0;
}
int recvx_adult_albinoid_damage_tables(COMBWEP_WORK **weapons, size_t *weapon_count,
    COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapons = recvx_en22_CombWepTbl;
    *weapon_count = sizeof(recvx_en22_CombWepTbl) / sizeof(**weapons);
    *joints = recvx_en22_CombJointTbl;
    *joint_count = sizeof(recvx_en22_CombJointTbl) / sizeof(**joints);
    return 0;
}
#define EXP0_I(o) (*(int *)(epw->exp0+(o)))
#define EXP0_F(o) (*(float *)(epw->exp0+(o)))
#define EXP0_UC(o) (*(unsigned char *)(epw->exp0+(o)))
#define EN22_RAD_ANG(a) ((int)((a) * (65536.0f / (3.141592f * 2.0f))))
#define EN22_RANDOM() ((float)recvx_actor_source_rand() / 2147483648.0f)
''')

    zonzon = source(ROOT+"zonzon.c")
    for name in ("bhDGCdirCheck3", "bhEne_CollisionCheckWall"):
        old = extract(zonzon, name)
        new = old.replace(" - rot)", " - (rot & 0xffff))").replace("~0x100;", "~0x100u;")
        emit("zonzon.c", name, old, new)

    for name in names:
        old = extract(text, name)
        new = namespace.sub(r"recvx_en22_\1", old)
        if name == "bhEne22":
            new = new.replace(name+"(", "recvx_raw_"+name+"(", 1)
        if name in {"bhEne22_DmmyBrain", "bhEne22_InitType00", "bhEne22_Nage", "bhEne22_MV03",
                    "bhEne22_MV05", "bhEne22_DG02", "bhEne22_DD01"}:
            new = new.replace("{", "{\n    (void)epw;", 1)
        new = new.replace("rand()", "recvx_actor_source_rand()").replace("njRandom()", "EN22_RANDOM()")
        new = new.replace("NJM_RAD_ANG(", "EN22_RAD_ANG(")
        new = new.replace("bhEne_CallocWork(0xB0, 8)", "recvx_actor_adult_albinoid_allocate(epw)")
        new = new.replace("addr = epw->exp0;", "recvx_actor_adult_albinoid_reset_refs(epw);\n        addr = epw->exp0;")
        new = new.replace("EXP0_ATR(17)", "*recvx_actor_adult_albinoid_wall(epw)")
        new = new.replace("rom->lgtp[2]", "(*recvx_actor_adult_albinoid_light(epw))")
        new = new.replace("rom->lgtp + 2", "recvx_actor_adult_albinoid_light(epw)")
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0 = 1; plp->mode1 = plp->mode2 = plp->mode3 = 0;")
        new = new.replace("RequestEnemySe(sys->enow,", "recvx_actor_request_enemy_sound((unsigned)sys->enow,")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "recvx_actor_adult_albinoid_frames(epw)")
        new = new.replace("NJS_MKEY_F_MOD* mkfP;", "RecvxActorTranslationFrame root;")
        new = new.replace("    MN_WORK* mnwP; // Not from DWARF\n", "")
        new = new.replace("mnwP = &epw->mnwP[epw->mtn_no];\n    mkfP = (NJS_MKEY_F_MOD*)mnwP->md2P->p[0] + frm;",
                          "root = recvx_actor_translation_frame(epw, recvx_actor_translation_motion(epw), frm);")
        new = re.sub(r"mkfP->key\[(\d)\]", r"recvx_actor_translation_read(root, \1)", new)
        new = re.sub(r"(epw|plp|pl)->mlwP->owP(?: \+ (\w+(?:->obj)?))?;",
            lambda m: f"recvx_actor_model_joint_work({m[1]}->mlwP, {m[2] or '0'});", new)
        new = new.replace("owk = recvx_actor_model_joint_work(pl->mlwP, 0);\n            owk += 1;",
                          "owk = recvx_actor_model_joint_work(pl->mlwP, 1);")
        new = re.sub(r"(epw|pl)->mlwP->objP;", r"recvx_actor_model_object(\1->mlwP, 0);", new)
        new = new.replace("epw->mdl[j + 1].objP + 1", "recvx_actor_model_object(&epw->mdl[j + 1], 1)")
        new = re.sub(r"(->(?:flg|stflg) &= ~0x[0-9A-Fa-f]+)(;)", r"\1u\2", new)
        new = new.replace("if (act < 4U)", "if ((unsigned)act < 4u)")
        new = new.replace("mtbl->atb[i].act);", "(int)mtbl->atb[i].act);")
        if name == "bhEne22_SetWaterEffect":
            new = re.sub(r"\beff\b", "ripple", new)
            new = new.replace("    int i;\n", "").replace("        i++;\n", "").replace("    i = 0;\n", "")
        if name == "bhEne22_SetTrgPos":
            new = new.replace("    float x, z;", "    float x = 0.0f, z = 0.0f;")
        if name == "bhEne22_DmgChk":
            before = """        bhEne22_DamageAdd(epw);
        if (epw->mode0 != 1)"""
            after = """        const int handgun_lethal = recvx_actor_adult_albinoid_handgun_damage(epw);
        bhEne22_DamageAdd(epw);
        if ((epw->mode0 != 1) && ((epw->mode0 != 3) || !handgun_lethal))"""
            if new.count(before) != 1:
                raise ValueError("Adult Albinoid damage-consumption drift")
            new = new.replace(before, after, 1)
        if name in {"bhEne22_ChgDmgMode", "bhEne22_MV04"}:
            new = re.sub(r"if \(\(\(\*\(O_WRK\*\*\)\(epw->exp0 \+ 0x4C\)\)->flg != 0\).*?->mode0 = 4;\s*\}",
                         "recvx_actor_adult_albinoid_fade_effect(epw);", new, flags=re.S)
            if name == "bhEne22_ChgDmgMode":
                new = new.replace("wp_tbl += epw->wpnr_no;", '''if ((unsigned)epw->wpnr_no >= sizeof(En22_WpnDamageTbl) / sizeof(*En22_WpnDamageTbl))
        recvx_actor_source_invalid("albinoid22.damage-weapon");
    wp_tbl += epw->wpnr_no;''')
        if name == "bhEne22_SparkEffect":
            new = new.replace("    static unsigned int* ulpMatAdrTbl[6][40][2];\n", "")
            new = new.replace("ulpMatAdrTbl[j][no]", "recvx_actor_adult_albinoid_material_slot(epw, j, no)")
            new = new.replace("= bhEne22_GetDengekiColorAddr(obj,", "= (unsigned char *)bhEne22_GetDengekiColorAddr(obj,")
            new = re.sub(r"\*recvx_actor_adult_albinoid_material_slot\(epw, j, no\)\[(\d)\] = \*argb;",
                         r"recvx_actor_adult_albinoid_color(recvx_actor_adult_albinoid_material_slot(epw, j, no)[\1], *argb);", new)
            new = new.replace("*(O_WRK**)(epw->exp0 + 0x4C) = NULL;", "recvx_actor_adult_albinoid_record_effect(epw, NULL);")
            new = new.replace("*(O_WRK**)(epw->exp0 + 0x4C) = bhEne22_SetElectricLightEffect(epw);",
                              "recvx_actor_adult_albinoid_record_effect(epw, bhEne22_SetElectricLightEffect(epw));")
        if name in {"bhEne22_ChgDengekiColor", "bhEne22_GetDengekiColorAddr"}:
            new = new.replace("plp = objp->model->plist;", "plp = recvx_actor_adult_albinoid_plist(objp, no);")
            new = re.sub(r"\bplp\b", "cursor", new)
            if name == "bhEne22_GetDengekiColorAddr":
                new = new.replace("// no return", 'recvx_actor_source_require("albinoid22.material-address");')
        if name in {"bhEne22_SetElectricLightEffect", "bhEne22_SetDengekiEffect"}:
            new = new.replace("eff[eno].txp[0] = epw->mlwP->texP;",
                              "recvx_actor_adult_albinoid_texture(eno, epw);")
        if name == "bhEne22_SetElectricShockEffect2":
            new = new.replace("op->txp[0] = epw->mlwP->texP;",
                              "recvx_actor_adult_albinoid_texture((int)(op - recvx_actor_source_active->effects), epw);")
        if name == "bhEne22_SetDengekiEffect2":
            # The recovered || would index -1 on the ordinary full-pool sentinel.
            new = new.replace("(eno != -1) || (eno < 512)", "(eno >= 0) && (eno < 512)")
            new = new.replace("eff[eno].txp[0] = eff[eno].mlwP->texP;",
                              "recvx_actor_adult_albinoid_texture(eno, epw);")
        new = new.replace("eff[eno]", "recvx_actor_source_active->effects[eno]")
        if name == "bhEne22_PlyDG01":
            new = new.replace("pos_p = mtn_pos[pl->mtn_no - 30];", "")
            new = new.replace("pos_p += frm;", '''if (pl->mtn_no < 30u || pl->mtn_no > 33u || frm < 0 ||
            frm >= (pl->mtn_no < 32u ? 20 : 50))
            recvx_actor_source_invalid("albinoid22.player-reaction-frame");
        pos_p = &mtn_pos[pl->mtn_no - 30u][frm];''')
        if re.search(r"EXP0_ATR|\+ 0x4C|ulpMatAdrTbl|\bmkfP\b|\brom->lgtp", new):
            raise ValueError("Unadapted adult Albinoid pointer: " + name)
        emit("en22.c", name, old, new)
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC\n#undef EN22_RAD_ANG\n#undef EN22_RANDOM")

    fire = source(ROOT+"effsub4.c")
    for name in ("bhEff_Sub353", "bhEff_Sub354", "bhEff_Sub364"):
        old = extract(fire, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("        op->func = (void*)bhEff_3DSpriteDraw;", "        op->func = recvx_actor_adult_albinoid_sprite;")
        new = new.replace("        op->func = (void*)bhEff_ModelDraw;", "        op->func = recvx_actor_adult_albinoid_model;")
        new = new.replace("owk = &((O_WRK*)op->lkwkp)->mlwP->owP[op->lkono];",
                          "owk = recvx_actor_model_joint_work(((BH_PWORK *)op->lkwkp)->mlwP, op->lkono);")
        emit("effsub4.c", name, old, new)
