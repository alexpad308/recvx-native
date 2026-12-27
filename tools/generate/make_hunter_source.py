"""Adopt the pinned PS2 Hunter and Sweeper source family."""

import re

from make_pad_source import source
from make_title_state import extract


ROOT = "src/ps2/veronica/prog/"
EMPTY = {"bhEne05_BR01", "bhEne05_MV04", "bhEne05_Nage", "bhEne05_DG01",
         "bhEne05_DustEffect", "bhEne05s_MV00"}
ENTRY = {"bhEne05", "bhEne05s"}


def append_hunter(parts, layouts, record, receipts):
    header = source("include/ps2/veronica/prog/en05.h")
    for name in ("EN05_WE_WORK", "EN05_WATER_EFFECT_WORK", "EN05_SWITCH_WORK"):
        layout = re.search(rf"typedef struct {name}\s*\{{.*?\}}\s*{name};", header, re.S)
        layouts.append(re.sub(r"//[^\n]*", "", layout[0]))

    text = source(ROOT + "en05.c")
    child = source(ROOT + "en05sub.c")
    tables = text[text.index("NJS_VECTOR hu_020"):text.index("// 100% matching!\nvoid bhEne05(")]
    child_tables = child[child.index("typedef void"):child.index("// 100% matching!")]
    symbols = re.findall(r"^(?:static )?(?:unsigned )?\w+ (\w+)(?:\[[^=\n]*\])?\s*=", tables + child_tables, re.M)
    symbols += re.findall(r"^typedef void \(\*(\w+)\)", tables + child_tables, re.M)
    rename = re.compile(r"\b(?:" + "|".join(symbols) + r")\b")

    def names(body):
        return re.findall(r"^(?:void|int) (bhEne05\w*)\(", body, re.M)

    functions = [(filename, name, extract(data, name))
                 for filename, data in (("en05.c", text), ("en05sub.c", child))
                 for name in names(data)]
    if len(functions) != 77:
        raise ValueError("Hunter controller inventory drift")

    def signature(name, body):
        result = re.sub(r"//[^\n]*", "", body.split("{", 1)[0]).strip()
        if name in ENTRY:
            return result.replace(name, "recvx_raw_" + name, 1)
        if name in EMPTY and re.search(r"\((?:void)?\)$", result):
            return re.sub(r"\((?:void)?\)$", "(BH_PWORK* epw)", result)
        return result

    for _, name, body in functions:
        parts.append(signature(name, body) + ";")

    def namespace(body):
        return rename.sub(lambda m: "recvx_en05_" + m[0], body)

    tables = re.sub(r"^NJS_VECTOR hu_", "static NJS_VECTOR hu_", tables, flags=re.M)
    tables = tables.replace("0xFF,", "(-1),").replace("0xFF }", "(-1) }")
    parts.append(namespace(tables))
    parts.append(namespace(child_tables))
    parts.append("""
int recvx_hunter_motion_remap(const void *table, const char **bytes, size_t *size)
{
    if (table != recvx_en05_flip_tree) return -1;
    *bytes = (const char *)recvx_en05_flip_tree;
    *size = sizeof(recvx_en05_flip_tree);
    return 0;
}

int recvx_hunter_damage_tables(COMBWEP_WORK **weapons, size_t *weapon_count,
    COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapons = recvx_en05_CombWepTbl;
    *weapon_count = sizeof(recvx_en05_CombWepTbl) / sizeof(*recvx_en05_CombWepTbl);
    *joints = recvx_en05_CombJointTbl;
    *joint_count = sizeof(recvx_en05_CombJointTbl) / sizeof(*recvx_en05_CombJointTbl);
    return 0;
}

static unsigned hunter_table_index(unsigned index, unsigned count)
{
    if (index >= count) recvx_actor_source_invalid("hunter.table-index");
    return index;
}

static float hunter_random(void)
{
    const float value = (float)recvx_actor_source_rand() / 2147483648.0f;
    return value < 1.0f ? value : 0.99999994f;
}
""")
    parts.append("#define EXP0_I(o) (*(int *)(epw->exp0 + (o)))\n"
                 "#define EXP0_F(o) (*(float *)(epw->exp0 + (o)))\n"
                 "#define EXP0_C(o) (*(signed char *)(epw->exp0 + (o)))\n"
                 "#define EXP0_UC(o) (*(unsigned char *)(epw->exp0 + (o)))\n"
                 "#define EXP0_US(o) (*(unsigned short *)(epw->exp0 + (o)))\n"
                 "#define PEXP0_I(o) (*(int *)(plp->exp0 + (o)))")

    helper = source(ROOT + "zonzon1.c")
    for name in ("bhEne_AddNullTrans", "bhEne_AddNullTransDir"):
        old = extract(helper, name)
        new = old.replace("mtn)", "mtn, unsigned frames)", 1)
        new = new.replace("mtn[epw->frm_no / 65536]", "mtn[hunter_table_index(epw->frm_no / 65536, frames)]")
        record(name, old, new)
        receipts[-1].update(source_file=ROOT + "zonzon1.c", complete=True,
                            caller="Hunter animation displacement tables")
    old = extract(source(ROOT + "hitchkl.c"), "bhCollisionCheckLine3")
    new = old.replace("    ret = NULL;", "    recvx_actor_source_ground_owner(p1);\n"
                      "    recvx_actor_source_ground_owner(p2);\n    ret = NULL;", 1)
    record("bhCollisionCheckLine3", old, new)
    receipts[-1].update(source_file=ROOT + "hitchkl.c", complete=True,
                        caller="Hunter player route line query")

    for filename, name, old in functions:
        new = signature(name, old) + "\n" + old[old.index("{"):]
        if name in EMPTY:
            new = new.replace("{", "{\n    (void)epw;", 1)
            if name == "bhEne05_DustEffect":
                new = new.replace("(void)epw;", "(void)epw;\n    (void)unk;")
        new = new.replace("njRandom()", "hunter_random()").replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("bhEne_CallocWork(132, 8)", "recvx_actor_hunter_allocate(epw)")
        new = new.replace("bhEne_CallocWork(0x60, 8)", "recvx_actor_child_allocate(epw, 96, 8)")
        new = new.replace("EXP0_I(0x7C)", "(*recvx_actor_hunter_foot(epw))")
        new = re.sub(r"\(int\)\(?(joint_tree\[\d+\])\)?", r"\1", new)
        new = new.replace("(char*)(*recvx_actor_hunter_foot(epw))", "(*recvx_actor_hunter_foot(epw))")
        new = new.replace("*(BH_PWORK**)(epw->exp0 + 0x60) = NULL;", "recvx_actor_hunter_set_peer(epw, NULL);")
        new = new.replace("*(BH_PWORK**)(epw->exp0 + 0x60) = ep;", "recvx_actor_hunter_set_peer(epw, ep);")
        new = new.replace("*(BH_PWORK**)(epw->exp0 + 0x60)", "recvx_actor_hunter_peer(epw)")
        new = new.replace("(BH_PWORK*)EXP0_I(0x60)", "recvx_actor_hunter_peer(epw)")
        new = new.replace("*(float*)((recvx_actor_hunter_peer(epw))->exp0)",
                          "recvx_actor_hunter_peer_distance(epw)")
        new = new.replace("*(ATR_WORK**)(epw->exp0 + 0x74)", "(*recvx_actor_hunter_collision(epw))")
        new = new.replace("EXP0_I(0x74) != 0", "(*recvx_actor_hunter_collision(epw)) != NULL")
        for offset, member in (("21", "prm1"), ("22", "prm2"), ("23", "prm3")):
            new = new.replace("*(unsigned char *)(*(int *)(epw->exp0 + 0x74) + 0x" + offset + ")",
                              "recvx_actor_hunter_trigger(epw)->" + member)
        new = re.sub(r"rom->etcp\[([^\]]+)\]\.attr", r"recvx_actor_hunter_room_trigger(\1)->attr", new)
        new = new.replace("(*(BH_PWORK**)(epw->exp0 + 0x64)) = bhSetEnemy(&ene05_child, rom->ene_n);",
                          "BH_PWORK *child = bhSetEnemy(&ene05_child, rom->ene_n);\n"
                          "        recvx_actor_hunter_bind_child(epw, child);")
        new = new.replace("(*(BH_PWORK**)(epw->exp0 + 0x64))", "child")
        new = new.replace("&plp->mlwP->owP[4].mtx", "recvx_actor_model_joint_matrix(plp->mlwP, 4)")
        new = new.replace("O_WORK* owk;\n\n    epw->flg", "\n    epw->flg", 1) if name == "bhEne05_Init" else new
        new = new.replace("owk = plp->mlwP[plp->mdl_no].owP;\n    owk[4].flg &= ~3;\n    owk[5].flg &= ~2;",
                          "recvx_actor_model_joint_work(plp->mlwP, 4)->flg &= ~3u;\n"
                          "    recvx_actor_model_joint_work(plp->mlwP, 5)->flg &= ~2u;")
        new = new.replace("&plp->mlwP->owP[3]", "recvx_actor_model_joint_work(plp->mlwP, 3)")
        new = new.replace("&((BH_PWORK*)epw->lkwkp)->mlwP->owP[epw->ct3]",
                          "recvx_actor_model_joint_work(((BH_PWORK*)epw->lkwkp)->mlwP, epw->ct3)")
        new = new.replace("epw->mlwP->objP[2].ang[0]", "recvx_actor_model_object(epw->mlwP, 2)->ang[0]")
        new = new.replace("(NJS_PVECTOR*)", "(NJS_PLANE*)")
        new = new.replace("NJS_MKEY_F_MOD* mkfP;", "RecvxActorTranslationFrame root;")
        new = new.replace("mkfP = epw->mnwP[epw->mtn_no].md2P->p[0];",
                          "root = recvx_actor_translation_frame(epw, recvx_actor_translation_motion(epw), 0);")
        new = re.sub(r"mkfP->key\[(\d)\]", r"recvx_actor_translation_read(root, \1)", new)
        new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "recvx_actor_hunter_frames(epw)")
        new = re.sub(r"(bhEne_AddNullTrans(?:Dir)?\([^;\n]*,\s*(hu_\d+))\);",
                     r"\1, sizeof(\2) / sizeof(*\2));", new)
        new = re.sub(r"bhEne_GetPartsPos\(epw,\s*(joint_tree\[\d+\]),\s*([^;\n]+)\);",
                     r"recvx_raw_bhEne_GetPartsPos(epw, \1, \2, \1, sizeof(\1));", new)
        new = new.replace("bhCalcFixOffset(epw, (*recvx_actor_hunter_foot(epw)), 0, &ret);",
                          "recvx_raw_bhCalcFixOffset(epw, *recvx_actor_hunter_foot(epw), NULL, &ret,\n"
                          "                                     (const char *)joint_tree, sizeof(joint_tree));")
        new = new.replace("static char model_list[2] = { 3, 255 };", "static char model_list[2] = { 3, -1 };")
        new = new.replace("owk[*parts].flg |= 2;", "recvx_actor_model_joint_work(epw->mlwP, *parts)->flg |= 2u;")
        new = re.sub(r"\b(bhEne05\w+)\[epw->(mode0|mode2|type)\]\(epw\);",
                     r"\1[hunter_table_index(epw->\2, sizeof(\1) / sizeof(*\1))](epw);", new)
        if name == "bhEne05_MV01":
            old_rate = ("if (dist > 0.0f)\n                {\n"
                        "                    rate = 10.0f / dist;\n                }")
            if new.count(old_rate) != 1:
                raise ValueError("Hunter wall steering rate drift")
            # Continue the existing capped response through a zero-distance hit.
            new = new.replace(old_rate, "rate = dist > 0.0f ? 10.0f / dist : 1.0f;", 1)
        if name == "bhEne05_MotionPause":
            new = re.sub(r"\s*O_WORK\* owk;\s*owk = epw->mlwP->owP;", "", new)
        if name == "bhEne05_WaterEffect":
            new = re.sub(r"(?m)^([ \t]*)int i;", r"\1unsigned i;", new)
            new = new.replace("ofp.x = we->ofx;", "ofp.x = we->ofx;\n                    ofp.y = 0.0f;")
        if name == "bhEne05_CheckJump":
            new = new.replace("            dist = 6.0f;\n            break;",
                "            dist = 6.0f;\n            break;\n"
                "        default:\n            recvx_actor_source_invalid(\"hunter.player-damage-level\");")
            new = new.replace("            dist = 20.0f;\n            break;",
                "            dist = 20.0f;\n            break;\n"
                "        default:\n            recvx_actor_source_invalid(\"hunter.player-damage-level\");")
        if name == "bhEne05_HitMark":
            new = new.replace("[epw->djnt_no]", "[hunter_table_index(epw->djnt_no, 28u)]")
            new = new.replace("[epw->wpnr_no]", "[hunter_table_index(epw->wpnr_no, 21u)]")
        # Observe the exact damage write. Brain can change mode2 before dispatch
        # and several attacks enter the same MV16 even on a non-lethal hit.
        damage = {"03": "-= 20", "05": "-= 50", "06": "= -1", "15": "-= 20", "17": "-= 15"}
        if name.startswith("bhEne05_MV") and name[-2:] in damage:
            move = name[-2:]
            hit = "plp->hp " + damage[move] + ";"
            if new.count(hit) != 1:
                raise ValueError("Hunter damage site drift: " + name)
            indent = new[:new.index(hit)].split("\n")[-1]
            new = new.replace(hit, ("{\n" + indent + "    const int prior_hp = plp->hp;\n" +
                indent + "    " + hit + "\n" + indent +
                f"    recvx_actor_hunter_finisher_hit(epw, {int(move)}u, prior_hp);\n" + indent + "}"))
        new = namespace(new)
        if re.search(r"\b(?:mkfP|NJS_PVECTOR|bhEne_CallocWork)\b|\(int\)recvx_en05_joint_tree", new):
            raise ValueError("Unadapted Hunter pointer: " + name)
        if name == "bhEne05_DustEffect":
            # The pinned body is authored empty. The two casts only silence /W4.
            record(name, old, new, replacements=(
                (" // signature different from DWARF\n{", "\n{"),
                ("{", "{\n    (void)epw;\n    (void)unk;"),
            ))
            receipts[-1].update(complete=True, source_file=ROOT + filename,
                generated_symbol=name, classification="complete-source-authored-empty",
                caller="bhEne05_MV01 and Hunter movement/death states",
                owner="authored empty body; no work or effect slot is touched")
            continue
        record(name, old, new)
        receipts[-1].update(source_file=ROOT + filename, complete=name not in EMPTY,
                            caller="bhControlEnemy ID5 and registered ID31 child",
                            owner="room/slot generation and original BH_PWORK")
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_C\n"
                 "#undef EXP0_UC\n#undef EXP0_US\n#undef PEXP0_I")

