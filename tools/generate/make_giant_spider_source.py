"""Port the pinned en23.c controller through the shared spider services."""
from actor_diff import actor_opcodes
import re

from make_pad_source import source
from make_title_state import extract


def append_giant_spider(parts, record, receipts):
    filename = "src/ps2/veronica/prog/en23.c"
    text = source(filename)
    names = re.findall(r"^(?:void|int|unsigned int) (bhEne23\w*)\([^;\n]*\)\s*\{", text, re.M)
    if len(names) != 48:
        raise ValueError(f"Unexpected en23 function count: {len(names)}")
    trivial = {"bhEne23_MV04", "bhEne23_MV07", "bhEne23_MV08", "bhEne23_NG00",
               "bhEne23_DG00", "bhEne23_DG02", "bhEne23_DG05", "bhEne23_DD02"}
    tables = dict(Mode0=6, BrainType=2, MoveMode2=13, NageMode2=1, DamageMode2=8, DeadMode2=4)
    prefix = text[text.index("NJS_POINT3 spl_051"):text.index("/* unused below */")]
    symbols = re.findall(r"^(?:static )?(?:unsigned )?\w+\s+(\w+)\[", prefix, re.M)
    symbols += ["bhEne23_" + name for name in tables]
    symbols += ["BloodParam", "ene23_child"]
    renames = {symbol: "recvx_en23_" + symbol for symbol in symbols}

    def rename(body):
        return re.sub(r"\b\w+\b", lambda m: renames.get(m[0], m[0]), body)

    def signature(body, name):
        if name == "bhEne23":
            body = body.replace("bhEne23(", "recvx_raw_bhEne23(", 1)
        if name in trivial:
            body = body.replace(name + "()", name + "(BH_PWORK *epw)", 1)
        return body

    for name in names:
        parts.append(signature(extract(text, name), name).split("{", 1)[0].strip() + ";")
    parts.append(rename(prefix))

    # Player root translation arrays are shared with the original ID2 family.
    translations = {"cler_042": 20, "cler_043": 20, "cler_045": 51,
                    "cher_060": 20, "cher_061": 20, "cher_063": 50}
    en02 = source("src/ps2/veronica/prog/en02.c")
    bounds = []
    for symbol, count in translations.items():
        definition = re.search(rf"^NJS_POINT3 {symbol}\[{count}\]\s*=\s*\{{.*?\n\}};", en02, re.M | re.S)
        if definition is None:
            raise ValueError(f"Missing en02 translation table {symbol}")
        private = "recvx_en23_" + symbol
        parts.append("static " + definition[0].replace(symbol, private, 1))
        renames[symbol] = private
        bounds.append(f"    if (table == {private}) return {count}u;")
    parts.append("static unsigned recvx_en23_player_track_size(const NJS_POINT3 *table)\n{\n"
                 + "\n".join(bounds) + '\n    recvx_actor_source_require("giant-spider.player-translation");\n}')
    parts.append(r'''
void bhEne_AddNullTrans(BH_PWORK *, NJS_VECTOR *, unsigned);
static void recvx_core53_blood(BH_PWORK *, int, int);

int recvx_giant_spider_tree_byte(const char *p, int *value)
{
    const uintptr_t address = (uintptr_t)p;
    const uintptr_t base = (uintptr_t)recvx_en23_joint_tree;
    if (address < base || address - base >= sizeof(recvx_en23_joint_tree)) return 0;
    *value = *(const signed char *)p;
    return 1;
}

static void recvx_giant_spider_body_translation(BH_PWORK *actor, const NJS_VECTOR *table)
{
    unsigned count = 0;
    if (table == recvx_en23_spl_051) count = sizeof(recvx_en23_spl_051) / sizeof(*table);
    if (table == recvx_en23_spl_052) count = sizeof(recvx_en23_spl_052) / sizeof(*table);
    const unsigned frame = recvx_actor_spider_index(actor->frm_no / 65536,count);
    NJS_VECTOR v;
    NJS_VECTOR input = table[frame];
    njCalcVector(recvx_actor_giant_spider_basis(actor),&input,&v);
    actor->px += v.x;
    actor->pz += v.z;
}

int recvx_giant_spider_remap(const void *table, const char **bytes, size_t *size)
{
    if (table != recvx_en23_flip_tree) return -2;
    *bytes = (const char *)recvx_en23_flip_tree;
    *size = sizeof(recvx_en23_flip_tree);
    return 0;
}

int recvx_giant_spider_damage_tables(COMBWEP_WORK **weapons, size_t *weapon_count,
    COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapons = recvx_en23_CombWepTbl;
    *weapon_count = sizeof(recvx_en23_CombWepTbl) / sizeof(**weapons);
    *joints = recvx_en23_CombJointTbl;
    *joint_count = sizeof(recvx_en23_CombJointTbl) / sizeof(**joints);
    return 0;
}

#define EXP0_C(o) (*(signed char *)recvx_actor_spider_bytes(epw,(o),1))
#define EXP0_I(o) (*(int *)recvx_actor_spider_bytes(epw,(o),4))
#define EXP0_F(o) (*(float *)recvx_actor_spider_bytes(epw,(o),4))
''')
    for name in names:
        old = extract(text, name)
        new = signature(rename(old), name)
        if name in trivial:
            new = new.replace("{", "{\n    (void)epw;", 1)
        new = new.replace("bhEne_CallocWork(", "recvx_actor_spider_allocate(epw, ")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("bhEne_SetBloodEffect5(", "recvx_core53_blood(")
        new = new.replace("bhEne03_SetModelFlg(epw, -4, 0)", "bhEne03_SetModelFlg(epw, ~3u, 0u)")
        new = new.replace("(BH_PWORK**)&EXP0_C(248)", "recvx_actor_spider_children(epw,30)")
        new = new.replace("(BH_PWORK**)&EXP0_C(128)", "recvx_actor_spider_children(epw,0)")
        new = new.replace("*epw2 = bhSetEnemy(&recvx_en23_ene23_child, rom->ene_n);",
                          "*epw2 = bhSetEnemy(&recvx_en23_ene23_child, rom->ene_n);\n"
                          "            recvx_actor_spider_child_created(epw, epw2, *epw2);")
        new = new.replace("((BH_PWORK**)epw->exp0)[32 + EXP0_I(268)] = ep;",
                          "recvx_actor_giant_spider_bind_baby(epw, EXP0_I(268), ep);")
        new = new.replace("ep->mlwP = &epw->mdl[2];", "ep->mlwP = recvx_actor_spider_baby_model(ep, 2);")
        new = new.replace("((BH_PWORK**)epw->exp0)[32 + i]", "recvx_actor_spider_child_pointer(epw, epw2)")
        new = new.replace("((BH_PWORK**)epw->exp0)[62 + i]", "recvx_actor_giant_spider_leg(epw, i)")
        new = new.replace("(*epw2)->", "recvx_actor_spider_child_pointer(epw,epw2)->")
        new = new.replace("(*epw2++)->", "recvx_actor_spider_child_pointer(epw,epw2++)->")
        new = new.replace("eff[sdw].id = 258;", "if (sdw >= 0) recvx_actor_spider_shadow_id(sdw);")
        for offset in (96, 100, 260):
            new = re.sub(r"(?:\*\(ATR_WORK\*\*\)&|\(ATR_WORK\*\))?EXP0_I\(" + str(offset) + r"\)",
                         f"(*recvx_actor_spider_collision(epw,{offset}))", new)
        new = re.sub(r"\(\(unsigned char\*\)epw->exp0\)\[i \+ (25[68])\]", r"(*(unsigned char *)recvx_actor_spider_bytes(epw, i + \1, 1))", new)
        new = new.replace("((char*)epw->exp0)[258 + i]", "EXP0_C(258 + i)")
        new = re.sub(r"\(NJS_MATRIX\*\)epw->exp0", "recvx_actor_giant_spider_basis(epw)", new)
        new = new.replace("((float*)mtxP)[70]", "EXP0_F(280)")
        new = re.sub(r"&epw->mlwP->owP\[(.*?)\](?=;)", r"recvx_actor_model_joint_work(epw->mlwP, \1)", new)
        new = re.sub(r"&epw->mlwP->owP\[(\d+)\]\.mtx", r"recvx_actor_model_joint_matrix(epw->mlwP, \1)", new)
        new = new.replace("&epw->mlwP->owP->mtx", "recvx_actor_model_joint_matrix(epw->mlwP, 0)")
        new = new.replace("epw->mlwP->owP->mtx", "recvx_actor_model_joint_work(epw->mlwP,0)->mtx")
        new = new.replace("epw->mlwP->objP->", "recvx_actor_model_object(epw->mlwP,0)->")
        new = new.replace("objP = epw->mlwP->objP;", "objP = recvx_actor_model_object(epw->mlwP,0);")
        if name == "bhEne23_LegBreak":
            new = new.replace("O_WORK* owk;", "int node;")
            new = new.replace("owk = recvx_actor_model_joint_work(epw->mlwP, ", "node = ")
            new = re.sub(r"(node = .*?)\);", r"\1;", new)
            new = re.sub(r"owk\[(\d)\]\.flg", r"recvx_actor_model_joint_work(epw->mlwP,node+\1)->flg", new)
        if name == "bhEne23_Acid":
            new = new.replace("    O_WORK* owk;", "")
            new = new.replace("    owk = epw->mlwP->owP;", "")
            new = re.sub(r"owk\[(7|22)\]\.mtx", r"recvx_actor_model_joint_work(epw->mlwP,\1)->mtx", new)
            new = new.replace("eff[eno].txp[0] = epw->mdl[6].texP;", "eff[eno].txp[0] = epw->mdl[6].texP;\n"
                              "            recvx_actor_spider_acid_texture(eno,epw);")
        for player in ("epw", "plp"):
            new = re.sub(rf"{player}->mnwP\[([^\]]+)\](?!\])(?=\.frm_num)", rf"(*recvx_actor_spider_motion({player},\1))", new)
        new = new.replace("epw->mnwP[root + mtn[epw->type]].frm_num", "recvx_actor_spider_motion(epw,root+mtn[epw->type])->frm_num")
        new = re.sub(r"NJS_MKEY(?:_A_MOD)?\*\s*(mk[fa]P);", r"RecvxSpiderMotionOperand \1;", new)
        new = re.sub(r"(mk[fa]P)\s*=\s*(?:\(NJS_MKEY(?:_A_MOD)?\*\))?epw->mnwP\[(.+?)\]\.md2P->p\[([01])\];",
                     r"\1 = recvx_actor_spider_track(epw,\2,\3);", new)
        new = re.sub(r"(mk[fa]P) \+= ([^;]+);", r"\1.frame += \2;", new)
        new = re.sub(r"njCalcVector\(([^,]+), epw->mnwP\[epw->mtn_no\]\.md2P->p\[0\], &trans\);",
                     r"njCalcVector(\1, recvx_actor_spider_translation3(recvx_actor_spider_track(epw,epw->mtn_no,0), &trans), &trans);", new)
        new = new.replace("pos = *(NJS_POINT3*)&mkfP->key[0];", "recvx_actor_spider_translation3(mkfP,&pos);")
        new = new.replace("(NJS_POINT3*)mkfP, &pos", "recvx_actor_spider_translation3(mkfP,&pos), &pos")

        def angles(match):
            signs = ["-" if match[i].startswith("-") else "" for i in (2, 3, 4)]
            return ("{\n            const int x = recvx_actor_spider_angle(&mkaP);\n"
                    "            const int y = recvx_actor_spider_angle(&mkaP);\n"
                    "            const int z = recvx_actor_spider_angle(&mkaP);\n"
                    f"            njRotateXYZ({match[1]}, {signs[0]}x, {signs[1]}y, {signs[2]}z);\n        }}")

        new = re.sub(r"njRotateXYZ\(([^,]+), (-?\*mkaP->key\+\+), (-?\*mkaP->key\+\+), (-?\*mkaP->key\+\+)\);", angles, new)
        new = new.replace("*mkaP->key++", "recvx_actor_spider_angle(&mkaP)")
        new = new.replace("bhEne03_AddNullTrans(epw, trans[epw->type]);",
                          "recvx_giant_spider_body_translation(epw, trans[epw->type]);")
        new = re.sub(r"bhEne_AddNullTrans\(plp, (trans\[sys->ply_id\]\[\d\])\);",
                     r"bhEne_AddNullTrans(plp, \1, recvx_en23_player_track_size(\1));", new)
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0 = 1; plp->mode1 = plp->mode2 = plp->mode3 = 0;")
        new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
        new = new.replace("njRotate(", "recvx_actor_spider_rotate(")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        new = re.sub(r"njRotate([XYZ])\(NULL,\s*([^;\n]*recvx_actor_source_rand[^;\n]*)\);", r"njRotate\1(NULL,(int)(\2));", new)
        for suffix, count in tables.items():
            symbol = renames["bhEne23_" + suffix]
            new = re.sub(rf"{symbol}\[([^\]]+)\]", rf"{symbol}[recvx_actor_spider_index(\1,{count})]", new)
        for symbol, index, count in (("BloodTbl", "djnt_no", 37), ("DmgReact", "wpnr_no", 21)):
            new = new.replace(f"{renames[symbol]}[epw->{index}]", f"{renames[symbol]}[recvx_actor_spider_index(epw->{index},{count})]")
        new = new.replace("mtn[epw->type]", "mtn[recvx_actor_spider_index(epw->type,2)]")
        new = new.replace("spd[epw->type]", "spd[recvx_actor_spider_index(epw->type,2)]")
        new = new.replace("trans[epw->type]", "trans[recvx_actor_spider_index(epw->type,2)]")
        if name == "bhEne23_PlayerControl":
            new = new.replace("[sys->ply_id]", "[recvx_actor_spider_index(sys->ply_id,3)]")
            new = new.replace("sys->ply_id", "grab_profile").replace("int mtn[3][8]", "const int grab_profile=recvx_actor_grab_profile(sys->ply_id);\n\tint mtn[3][8]")
        if "md2P->" in new or "->key" in new or "(BH_PWORK**)epw->exp0" in new or "->mnwP[" in new:
            raise ValueError(f"Unadapted en23 pointer operand in {name}")
        spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
                      source=old[a:b], generated=new[c:d])
                 for tag, a, b, c, d in actor_opcodes(old, new)
                 if tag != "equal"]
        restored = new
        for span in reversed(spans):
            start, end = span["generated_start"], span["generated_end"]
            assert restored[start:end] == span["generated"]
            restored = restored[:start] + span["source"] + restored[end:]
        if restored != old:
            raise ValueError(f"en23 adaptation does not invert: {name}")
        record(name, old, new)
        receipts[-1].update(complete=False, source_file=filename,
            generated_symbol="recvx_raw_bhEne23" if name == "bhEne23" else name,
            adaptation_spans=spans, inverse_matches_source=True,
            classification="source-authored-trivial-excluded" if name in trivial else "source-family-adapted-pending-full-closure",
            caller="bhControlEnemy ID23 with live ID24/31 dependents",
            owner="BH_PWORK with 304-byte scalar expansion and generation-checked source borrows")
    parts.append("#undef EXP0_C\n#undef EXP0_I\n#undef EXP0_F")
