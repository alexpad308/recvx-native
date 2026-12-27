"""Adopt the pinned PS2 tentacle (en29) controller and its damage family."""

from actor_diff import actor_opcodes
import re

from make_pad_source import source
from make_title_state import extract


ROOT = "src/ps2/veronica/prog/"
PARTICLE = ROOT + "effsub3.c"

FUNCTION_COUNT = 34


def append_tentacle(parts, layouts, record, receipts):
    header = source("include/ps2/veronica/prog/en29.h")
    action_header = source("include/ps2/veronica/prog/en19.h")
    action_types = re.compile(r"\b(?:EA_WORK|ACT_TBL_WORK|PAW_WORK)\b")

    def action_layout(text):
        return action_types.sub(lambda match: "EN29_" + match[0], text)

    layouts.append("struct _en29_freework;")
    for name in ("EA_WORK", "ACT_TBL_WORK", "PAW_WORK"):
        layout = re.search(rf"typedef struct {name}\s*\{{.*?\}}\s*{name};", action_header, re.S)
        if not layout:
            raise ValueError("Tentacle action layout drift: " + name)
        adapted = action_layout(re.sub(r"//[^\n]*", "", layout[0]))
        callback = "void (*prgP)(BH_PWORK*, struct _en29_freework*" + (
            ", int);" if name == "EA_WORK" else ");")
        adapted = adapted.replace("void* prgP;", callback)
        adapted = adapted.replace("void (*p_prgP)(BH_PWORK*, void*);",
                                  "void (*p_prgP)(BH_PWORK*, struct _en29_freework*);")
        adapted = adapted.replace("void* p_paramP;", "struct _en29_freework* p_paramP;")
        adapted = adapted.replace("EN29_ACT_TBL_WORK* act_tblP;", "const EN29_ACT_TBL_WORK* act_tblP;")
        layouts.append(adapted)

    def struct_layout(name):
        combined = re.search(rf"typedef struct {name}\s*\{{.*?\}}\s*\w+;", header, re.S)
        if combined:
            return combined[0]
        split = re.search(rf"struct {name}\s*\{{.*?\}};", header, re.S)
        if not split:
            raise ValueError("Tentacle layout drift: " + name)
        return "typedef struct " + name + " " + name[1:] + ";\n" + split[0]

    # en29.h carries the original tc_* action/brain enumerations. They are the
    # only spelling of these states; copy them verbatim ahead of en29_freework.
    for enum in ("TC_ACT_NO", "TC_BR_MODE0", "TC_BR_MODE1", "TC_OBJ_BODY", "TC_PRG_MODE0"):
        body = re.search(rf"typedef enum {enum}\s*\{{.*?\}}\s*{enum};", header, re.S)
        if not body:
            raise ValueError("Tentacle enum drift: " + enum)
        layouts.append(body[0])

    # en29_freework owns e19_dmg_typ/eaw_typ/eaw's PAW_WORK; keep the original
    # declaration order so dependent pointers resolve.
    for name in ("_e19_dmg_typ", "_eaw_typ", "_en29_freework"):
        layout = action_layout(re.sub(r"//[^\n]*", "", struct_layout(name)))
        layouts.append(layout.replace("BH_PWORK*, void*, int", "BH_PWORK*, struct _en29_freework*, int"))
    for name in ("CLL_WORK", "DS_WORK", "DD_WRK", "ET_WORK"):
        layout = re.search(rf"typedef struct {name}\s*\{{.*?\}}\s*{name};", header, re.S)
        if not layout:
            raise ValueError("Tentacle work layout drift: " + name)
        layouts.append(re.sub(r"//[^\n]*", "", layout[0]))

    text = source(ROOT + "en29.c")
    names = re.findall(
        r"^(?:static )?(?:void|int|EA_WORK\s*\*)\s*((?:bhEne29|SetDmgEne|CalcDmgEne|CheckDmgEne)\w*)\(",
        text, re.M)
    if len(names) != FUNCTION_COUNT or len(set(names)) != FUNCTION_COUNT:
        raise ValueError("Tentacle source inventory drift")
    # The two source-empty modes carry no parameters in the recovered text;
    # the native mode table still calls them through void(*)(BH_PWORK*).
    empty = ("bhEne29_Die", "bhEne29_Damage")


    def emit(name, old, new):
        orig, adapted = old.splitlines(True), new.splitlines(True)
        ops = actor_opcodes(orig, adapted)
        spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
                     source=orig[a:b], generated=adapted[c:d])
                 for tag, a, b, c, d in ops if tag != "equal"]
        inverse = adapted.copy()
        for span in reversed(spans):
            first, last = span["generated_start"], span["generated_end"]
            if inverse[first:last] != span["generated"]:
                raise ValueError("Tentacle inverse span drift: " + name)
            inverse[first:last] = span["source"]
        if "".join(inverse) != old:
            raise ValueError("Tentacle inverse drift: " + name)
        new = record(name, old, new)
        receipts[-1].update(
            source_file=ROOT + "en29.c",
            generated_symbol="recvx_raw_bhEne29" if name == "bhEne29" else name,
            # The damage-effect dispatcher now reaches the real RAP blood host
            # (309 for ordinary blood, 311 for type2/3 blood). Admission guards
            # elsewhere refuse malformed live state, they do not stand in for
            # source work.
            complete=True,
            inverse_matches_source=True,
            adaptation_spans=spans,
            replacements=spans,
            caller="bhControlEnemy ID29 (tentacle) original mode/brain/action dispatch",
            owner="room/slot generation, live BH_PWORK, native typed en29_freework, "
                  "source damage-record children and shared effect pool",
        )
        return new

    # Prototypes first: the action/brain tables below reference every body.
    for name in names:
        signature = re.sub(r"//[^\n]*$", "", extract(text, name).split("{", 1)[0]).strip()
        if name == "bhEne29":
            signature = signature.replace(name, "recvx_raw_" + name, 1)
        if name in empty:
            signature = signature.replace("()", "(BH_PWORK* ewP)", 1)
        parts.append(action_layout(signature).replace("EN29_ACT_TBL_WORK* act_tblP",
                     "const EN29_ACT_TBL_WORK* act_tblP") + ";")

    tables = text[text.index("static void (*bhEne29_Mode0"):
                  text.index("// 100% matching!\nvoid bhEne29(")]
    for table in ("bhEne29_Mode0", "bhEne29_BrainType", "En29ActTbl", "En29CombWepTbl",
                  "En29CombJointTbl", "TypPrm", "E29EffTbl", "En29FlpTbl",
                  "Ene29CapColTbl", "En29PlyActTbl", "En29DmgDat", "E29DmgSet"):
        if table not in tables:
            raise ValueError("Tentacle table drift: " + table)
    # The original callbacks share en29_freework, separate from Tyrant FW_WORK.
    tables = re.sub(r"\(void\*\)(bhEne29_(?:Mv|PlyDmg)\w+)", r"\1", tables)
    parts.append(action_layout(tables))
    parts.append('''
int recvx_tentacle_damage_tables(COMBWEP_WORK **weapons, size_t *weapon_count,
    COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapons = En29CombWepTbl;
    *weapon_count = sizeof(En29CombWepTbl) / sizeof(**weapons);
    *joints = En29CombJointTbl;
    *joint_count = sizeof(En29CombJointTbl) / sizeof(**joints);
    return 0;
}
int recvx_tentacle_motion_remap(const void *table, const char **bytes, size_t *size)
{
    if (table != En29FlpTbl) return -1;
    *bytes = En29FlpTbl;
    *size = sizeof(En29FlpTbl);
    return 0;
}
''')

    # rySetShadow: the original enemy-generic type304 allocator. Joint fields
    # stay node ordinals; the shared draw resolves them against the parent.
    particle = source(PARTICLE)
    old = extract(particle, "rySetShadow")
    new = old.replace("O_WRK* rySetShadow(", "static O_WRK *recvx_actor_tentacle_shadow_source(", 1)
    new = new.replace("    O_WORK* owP;\n", "")
    new = new.replace("        owP = ewP->mlwP->owP;\n", "")
    for field, node in (("ct0", "obj0"), ("ct1", "obj1"), ("ct2", "obj2")):
        pattern = r"        oP->" + field + r" = \(int\)&owP\[" + node + r"\]\.mtx\[12\];[^\n]*"
        replacement = ("        oP->" + field +
                       " = " + node + "; /* native joint ordinal; parent generation owns storage */")
        if len(re.findall(pattern, new)) != 1:
            raise ValueError("Tentacle shadow operand drift: " + field)
        new = re.sub(pattern, replacement, new)
    if "owP" in new:
        raise ValueError("Tentacle shadow owner drift")
    emit("rySetShadow", old, new)
    receipts[-1].update(source_file=PARTICLE,
        generated_symbol="recvx_actor_tentacle_shadow_source",
        caller="bhEne29_Init original type304 shadow allocation",
        owner="shared512 O_WRK pool, native joint ordinals, parent slot generation",
        complete=True)
    parts.append('''
static O_WRK *recvx_actor_tentacle_shadow(BH_PWORK *actor, int a, int b, int c,
    float off_a, float off_b)
{
    O_WRK *effect = recvx_actor_tentacle_shadow_source(actor, a, b, c, off_a, off_b);
    if (effect) recvx_actor_particle_link_record(effect, actor);
    return effect;
}
''')
    parts.append("#define lcmat (&recvx_actor_source_active->local_matrix)\n")

    for name in names:
        old = extract(text, name)
        new = action_layout(old)
        new = new.replace("EN29_ACT_TBL_WORK* act_tblP", "const EN29_ACT_TBL_WORK* act_tblP")
        new = new.replace("EN29_ACT_TBL_WORK* paP;", "const EN29_ACT_TBL_WORK* paP;")
        if name == "bhEne29":
            new = new.replace("void bhEne29(", "void recvx_raw_bhEne29(", 1)
        if name in empty:
            new = new.replace(name + "()", name + "(BH_PWORK* ewP)", 1)
            new = new.replace("{", "{\n    (void)ewP;", 1)
        if name == "bhEne29_Init":
            reset = "npSetMemory((unsigned char*)&fwP->status, 252, 0);"
            if new.count(reset) != 1:
                raise ValueError("Tentacle reset tail drift")
            new = new.replace("    ATR_WORK* htP;      ", "    ATR_WORK* initial_wall;", 1)
            new = new.replace(reset, "npSetMemory((unsigned char*)&fwP->status, "
                              "sizeof(*fwP) - offsetof(en29_freework, status), 0);", 1)
            if new.count("ewP->exp0 = bhEne_CallocWork(sizeof(en29_freework), 32);") != 1:
                raise ValueError("Tentacle allocation drift")
            new = new.replace("ewP->exp0 = bhEne_CallocWork(sizeof(en29_freework), 32);",
                              "ewP->exp0 = recvx_actor_tentacle_allocate(ewP);")
            if new.count("        htP = &sys->mwalp[sys->mwal_n++];") != 1:
                raise ValueError("Tentacle collision-work drift")
            new = new.replace("        htP = &sys->mwalp[sys->mwal_n++];",
                              "        if (sys->mwal_n < 0 || sys->mwal_n >= 64 || !sys->mwalp)\n"
                              '            recvx_actor_source_require("tentacle.dynamic-wall-owner");\n'
                              "        initial_wall = &sys->mwalp[sys->mwal_n++];")
            allocation = new.index("        initial_wall =")
            end = new.index("        fwP = (en29_freework*)ewP->exp0;", allocation)
            new = new[:allocation] + new[allocation:end].replace("htP", "initial_wall") + new[end:]
            if new.count("oP = rySetShadow(ewP, 1, 3, 5, 2.0f, 2.0f);") != 1:
                raise ValueError("Tentacle shadow call drift")
            new = new.replace("oP = rySetShadow(ewP, 1, 3, 5, 2.0f, 2.0f);",
                              "oP = recvx_actor_tentacle_shadow(ewP, 1, 3, 5, 2.0f, 2.0f);")
            if new.count("        fwP->sdw_owkP = oP;") != 1:
                raise ValueError("Tentacle shadow owner drift")
            new = new.replace("        fwP->sdw_owkP = oP;",
                              "        fwP->sdw_owkP = oP;\n"
                              "        if (fwP->sdw_owkP == NULL)\n"
                              '            recvx_actor_source_require("tentacle.shadow-owner");')
        if name == "bhEne29_Move":
            reload = "    en29_freework* fwP; // no fucking clue\n\n    fwP = (en29_freework*)ewP->exp0;"
            if new.count(reload) != 1:
                raise ValueError("Tentacle move work view drift")
            new = new.replace(reload, "    fwP = (en29_freework*)ewP->exp0;", 1)
        if name in {"bhEne29_Mv00", "bhEne29_Mv01", "bhEne29_Mv02", "bhEne29_Mv03",
                    "bhEne29_Mv04", "bhEne29_Mv20", "bhEne29_PlyDmg118"}:
            body = new[new.index("{"):]
            ignored = ["    (void)" + name + ";" for name in ("ewP", "plP", "fwP", "count")
                       if re.search(r"\b" + name + r"\b", new[:new.index("{")]) and
                       not re.search(r"\b" + name + r"\b", body)]
            if ignored:
                new = new.replace("{", "{\n" + "\n".join(ignored), 1)
        if name == "bhEne29_DmgCheck":
            if new.count("        ewP->hp -= ewP->total_dam;") != 1:
                raise ValueError("Tentacle damage consumption drift")
            if new.count("            ddP = (DD_WRK*)&DmgDat[ewP->comb_wep];") != 1:
                raise ValueError("Tentacle damage weapon operand drift")
            new = new.replace("            ddP = (DD_WRK*)&DmgDat[ewP->comb_wep];",
                              "            if ((unsigned)ewP->comb_wep >= 21u)\n"
                              '                recvx_actor_source_invalid("tentacle.damage-weapon");\n'
                              "            ddP = (DD_WRK*)&DmgDat[ewP->comb_wep];")
        if name == "bhEne29_ActionSearch":
            if new.count("        val = eaP[middle].label;") != 1:
                raise ValueError("Tentacle action search operand drift")
            new = new.replace("        val = eaP[middle].label;",
                              "        if (middle < 0 || middle >= eawP->tbl_num)\n"
                              '            recvx_actor_source_invalid("tentacle.action.search-range");\n'
                              "        val = eaP[middle].label;")
        if name == "bhEne29_ActionChange":
            if new.count("njMemCopy4(&eawP->b_act_flg, &eawP->act_flg, 7);") != 1:
                raise ValueError("Tentacle action copy drift")
            fields = ("act_flg", "prgP", "act_frm", "act_now", "mtn_rte", "chg_rte", "act_cnt")
            new = new.replace("njMemCopy4(&eawP->b_act_flg, &eawP->act_flg, 7);",
                              "\n        ".join(f"eawP->b_{field} = eawP->{field};" for field in fields))
        if name == "bhEne29_ActionMain":
            divisor = "    eawP->mtn_rte = ewP->frm_no / (ewP->mnwP[ewP->mtn_no].frm_num - 1);"
            if new.count(divisor) != 1:
                raise ValueError("Tentacle action divisor drift")
            new = new.replace(divisor,
                              "    if (!ewP->mnwP || ewP->mnwP[ewP->mtn_no].frm_num <= 1u)\n"
                              '        recvx_actor_source_invalid("tentacle.action.motion-divisor");\n' + divisor)
            if new.count("        eawP->prgP(ewP, ewP->exp0, eawP->act_cnt++);") != 1:
                raise ValueError("Tentacle action program operand drift")
            new = new.replace("        eawP->prgP(ewP, ewP->exp0, eawP->act_cnt++);",
                              "        eawP->prgP(ewP, (en29_freework*)ewP->exp0, eawP->act_cnt++);")
        if name == "bhEne29_PlyActionMain":
            divisor = "    pawP->p_mtn_rte = plP->frm_no / (pawP->p_frm_num - 1);"
            if new.count(divisor) != 1:
                raise ValueError("Tentacle player-action divisor drift")
            new = new.replace(divisor,
                              "    /* Knockback can run before a player action is selected. */\n"
                              "    if (pawP->p_frm_num <= 1 &&\n"
                              "        (pawP->p_frm_num != 0 || pawP->p_act_now != -1 || plP->frm_no == INT32_MIN))\n"
                              '        recvx_actor_source_invalid("tentacle.player-action.motion-divisor");\n' + divisor)
        if name == "bhEne29_PlyActionInit":
            new = new.replace("pawP->p_paramP = ewP->exp0;", "pawP->p_paramP = (en29_freework*)ewP->exp0;")
        if name == "bhEne29_PlyActionChange":
            if new.count("    paP = &pawP->act_tblP[act_no];") != 1:
                raise ValueError("Tentacle player-action index drift")
            new = new.replace("    paP = &pawP->act_tblP[act_no];",
                              "    if (act_no < 0 || act_no >= pawP->tbl_num)\n"
                              '        recvx_actor_source_invalid("tentacle.player-action.index");\n'
                              "    paP = &pawP->act_tblP[act_no];")
        if name == "bhEne29_SetDmgEffect":
            if new.count("    effP = E29EffTbl[eff_typ];") != 1:
                raise ValueError("Tentacle damage effect selector drift")
            new = new.replace("    effP = E29EffTbl[eff_typ];",
                              "    if ((unsigned)eff_typ >= sizeof(E29EffTbl) / sizeof(*E29EffTbl))\n"
                              '        recvx_actor_source_invalid("tentacle.damage-effect-index");\n'
                              "    effP = E29EffTbl[eff_typ];")
        if name == "CheckDmgEne":
            for before, after in (
                    ("    dmgP = NULL;", "    dmgP = NULL;\n    unsigned handgun_hit = 0;"),
                    ("            enP->flg &= ~0x4;",
                     "            enP->flg &= ~0x4;\n"
                     "            const unsigned proxy_hit = recvx_actor_tentacle_take_handgun_hit(enP);"),
                    ("                dmgP = enP;", "                dmgP = enP;\n                handgun_hit = proxy_hit;"),
                    ("            ewP->comb_flg |= dmgP->comb_flg & 0x70;",
                     "            ewP->comb_flg |= dmgP->comb_flg & 0x70;\n"
                     "            recvx_actor_tentacle_import_handgun_hit(ewP, handgun_hit);")):
                if new.count(before) != 1:
                    raise ValueError("Tentacle damage-record selection drift: " + before)
                new = new.replace(before, after, 1)
        if name == "SetDmgEne":
            new = new.replace("{", "{\n    (void)ewP;", 1)
            # The recovery declares a block-local ewP that hides the parameter;
            # name it after what the original call returns.
            for before, after in (
                    ("        BH_PWORK* ewP;", "        BH_PWORK* dmgP;"),
                    ("        ewP = bhSetEnemy(&En29DmgDat, 0);",
                     "        ETTY_WORK entry = En29DmgDat;\n"
                     "        dmgP = bhSetEnemy(&entry, 0);\n"
                     '        if (!dmgP) recvx_actor_source_require("tentacle.damage-proxy-pool");'),
                    ("        ewP->flg2 |= dsP->or_flg2;", "        dmgP->flg2 |= dsP->or_flg2;"),
                    ("        edP->ewP = ewP;", "        edP->ewP = dmgP;")):
                if new.count(before) != 1:
                    raise ValueError("Tentacle damage-record operand drift: " + before)
                new = new.replace(before, after, 1)
        new = new.replace("bhSetMotion(ewP,", "recvx_actor_source_set_motion(ewP,")
        new = new.replace("RequestEnemySe(sys->enow,", "recvx_actor_request_enemy_sound((unsigned)sys->enow,")
        new = new.replace("ChechPlayEnemySe(sys->enow,", "recvx_actor_enemy_sound_check((unsigned)sys->enow,")
        new = new.replace("rySetEffBlood2(&ewP->mlwP->owP[ewP->djnt_no].mtx, (NJS_POINT3*)&ewP->dpx, &dir, effP[1]);",
                          "recvx_rap_blood_set2(recvx_actor_model_joint_matrix(ewP->mlwP, ewP->djnt_no), (NJS_POINT3*)&ewP->dpx, &dir, effP[1]);")
        new = new.replace("rySetEffBlood(&ewP->mlwP->owP[ewP->djnt_no].mtx, (NJS_POINT3*)&ewP->dpx, &dir, effP[1]);",
                          "recvx_rap_blood_set(recvx_actor_model_joint_matrix(ewP->mlwP, ewP->djnt_no), (NJS_POINT3*)&ewP->dpx, &dir, effP[1]);")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        if re.search(r"bhEne_CallocWork|rySetShadow|rySetEffBlood|njMemCopy4|(?<!source_)rand\(\)", new):
            raise ValueError("Unadapted tentacle operand: " + name)
        emit(name, old, new)

    parts.append("#undef lcmat\n")
