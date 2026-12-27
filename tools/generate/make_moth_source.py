"""Adopt the PS2 moth controllers and their scale dust effect."""
from actor_diff import actor_opcodes
import hashlib
import re

from make_pad_source import source
from make_title_state import extract


RAW = {"bhEne06", "bhEne06s", "bhEff_E06_Rinpun"}
EMPTY = {"bhEne06_MV04", "bhEne06_MV06", "bhEne06_MV07", "bhEne06s_Dummy"}
INPUTS = {
    "en06.c": "e094e5a1eec26ccc937d373fbf8fbd95f579a37fe9a5e7532de16422b07c28a6",
    "en06sub.c": "c9ead93125f2bca7493055f10a71ae93a0eb4b2d25a8fb5165e236e220ccc177",
    "effsub2.c": "7b19fadc9e2a5bd2ed8b1b8ed8b2275ec8af3852eaa4164e4476de6cadb5040f",
}


def prototype(body, name):
    head = body.split("{", 1)[0].strip()
    if name in EMPTY:
        head = re.sub(r"\((?:void)?\)", "(BH_PWORK* epw)", head)
    if name in RAW:
        head = head.replace(name + "(", "recvx_raw_" + name + "(", 1)
    return head


def adapt_actor(body, name):
    body = body.replace(body.split("{", 1)[0].strip(), prototype(body, name), 1)
    if name in EMPTY:
        body = body.replace("{", "{\n    (void)epw;", 1)
    body = body.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
    body = body.replace("bhEne_CallocWork(", "recvx_actor_moth_allocate(epw, ")
    body = body.replace("*(int*)epw->exp1", "(*recvx_actor_moth_shared(epw))")
    body = body.replace("njRandom()", "recvx_moth_random()")
    body = body.replace("rand()", "recvx_actor_source_rand()")
    body = body.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
    body = body.replace("(BH_PWORK**)(epw->exp0 + 0x34)", "recvx_actor_moth_children(epw)")
    body = body.replace("epw->exp1 = ep->exp1;", "epw->exp1 = (unsigned char*)recvx_actor_moth_shared(ep);")
    body = body.replace("epw->exp2 = ep->exp2;", "epw->exp2 = (unsigned char*)recvx_actor_moth_leader(ep);\n                    recvx_actor_moth_bind_leader(epw, (BH_PWORK*)epw->exp2);")
    body = body.replace("epw->exp2 = (unsigned char*)ep_leader;", "epw->exp2 = (unsigned char*)ep_leader;\n                    recvx_actor_moth_bind_leader(epw, ep_leader);")
    child = "*epw2 = bhSetEnemy(&recvx_en06_ene06_child, ene_n);"
    if name == "bhEne06_Init" and body.count(child) != 1:
        raise ValueError("Moth child spawn changed")
    body = body.replace(child,
                        "*epw2 = bhSetEnemy(&recvx_en06_ene06_child, ene_n);\n            recvx_actor_moth_bind_child(epw, i, *epw2);")
    body = body.replace("(*epw2)->mtx = &epw->mlwP->owP[recvx_en06_BrokenParts[i]].mtx;",
                        "/* Original BrokenParts has only 12 entries. The final two hidden slots are never activated. */\n            if (i < 12) (*epw2)->mtx = &recvx_actor_model_joint_work(epw->mlwP, recvx_en06_BrokenParts[i])->mtx;")
    body = body.replace("(void (*)(BH_PWORK*))&bhEne06s", "bhEne06s")
    body = body.replace("eff[sdw].mdlver = 1;", "if (sdw < 0) recvx_actor_source_require(\"moth.shadow.allocation\");\n        eff[sdw].mdlver = 1;")
    body = body.replace("*(O_WRK **)((epw->exp0 + 0x84)) = &eff[sdw];", "recvx_actor_moth_bind_shadow(epw, sdw);")
    body = body.replace("((BH_PWORK*)EXP0_I(0x84))", "recvx_actor_moth_shadow(epw)")
    body = body.replace("*(ATR_WORK**)((char *)epw->exp0 + 0x18)", "(*recvx_actor_moth_collision(epw))")
    body = re.sub(r"\(\*\(unsigned char \*\*\)\(\(char \*\)epw->exp0 \+ 0x34 \+ pno \* 4\)\)\[(12|14)\]",
                  lambda m: "recvx_actor_moth_child(epw, pno)->mode" + {"12": "0", "14": "2"}[m[1]], body)
    body = re.sub(r"\*\(char \*\)\(\*\(int \*\)\(epw->exp0 \+ i \* 4 \+ 0x34\) \+ 0x([CE])\)",
                  lambda m: "recvx_actor_moth_child(epw, i)->mode" + {"C": "0", "E": "2"}[m[1]], body)
    if name in {"bhEne06_Init", "bhEne06_DG00", "bhEne06_DG01", "bhEne06_DD03"}:
        body = re.sub(r"^[ \t]*(?:O_WORK\* owk;|owk = epw->mlwP->owP;)\n", "", body, flags=re.M)
    body = body.replace("i++, owk++", "i++")
    body = body.replace("owk->flg &= ~3;", "recvx_actor_model_joint_work(epw->mlwP, i)->flg &= ~3u;")
    body = body.replace("owk[parts[pno]].flg |= 3;", "recvx_actor_model_joint_work(epw->mlwP, parts[pno])->flg |= 3;")
    body = body.replace("owk[recvx_en06_BrokenParts[i]].flg |= 3;", "recvx_actor_model_joint_work(epw->mlwP, recvx_en06_BrokenParts[i])->flg |= 3;")
    body = re.sub(r"epw->mlwP->objP\[([12])\]\.evalflags ([^;]+);", r"recvx_actor_model_object(epw->mlwP,\1)->evalflags \2;\n        recvx_actor_model_flags_publish(epw->mlwP,\1);", body)
    body = body.replace("objP = epw->mlwP->objP;", "objP = recvx_actor_model_object(epw->mlwP,0);")
    body = body.replace("objP  = epw->mlwP->objP;", "objP = recvx_actor_model_object(epw->mlwP,0);")
    body = re.sub(r"&plp->mlwP->owP\[([^\n]+?)\];", r"recvx_actor_model_joint_work(plp->mlwP,\1);", body)
    body = body.replace("plp->mlwP->owP[5].mtx", "recvx_actor_model_joint_work(plp->mlwP,5)->mtx")
    body = body.replace("plp->mnwP = epw->mnwP;", "plp->mnwP = recvx_actor_moth_player_bank(epw);")
    for mode in (1, 4):
        body = body.replace(f"*(int*)&plp->mode0 = {mode};", f"plp->mode0 = {mode}; plp->mode1 = plp->mode2 = plp->mode3 = 0;")
    body = body.replace("epw2->type = (unsigned short)type;", "if (!epw2) recvx_actor_source_require(\"moth.egg.allocation\");\n                epw2->type = (unsigned short)type;")
    body = body.replace("NJS_MKEY* mkfP;", "RecvxSpiderMotionOperand mkfP;")
    body = body.replace("NJS_MKEY_A_MOD* mkaP;", "RecvxSpiderMotionOperand mkaP;")
    body = re.sub(r"(mk[fa]P) = epw->mnwP\[epw->mtn_no\]\.md2P->p\[([01])\];",
                  r"\1 = recvx_actor_spider_track(epw,(int)epw->mtn_no,\2);", body)
    body = re.sub(r"(mk[fa]P) \+= \(?epw->frm_no / 65536\)?;", r"\1.frame += epw->frm_no / 65536;", body)
    body = re.sub(r"trans.x = mkfP->key\[0\];\s*trans.y = mkfP->key\[1\];\s*trans.z = mkfP->key\[2\];",
                  "(void)recvx_actor_spider_translation3(mkfP,&trans);", body)
    body = re.sub(r"mkaP->key\[([012])\]", r"recvx_actor_spider_angle_at(mkaP,\1)", body)
    body = re.sub(r"epw->mnwP\[epw->mtn_no\]\.(\w+)", r"recvx_actor_spider_motion(epw,(int)epw->mtn_no)->\1", body)
    body = body.replace("epw->mnwP->obj_num", "recvx_moth_joint_count(epw)")
    body = body.replace("epw->frm_no = recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num * (32768.0f * recvx_moth_random());",
                        "epw->frm_no = (int)(recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num * (32768.0f * recvx_moth_random()));")
    body = body.replace("i < 12U", "i < 12").replace("float wdist;", "float wdist = 0.0f;")
    body = body.replace("sys->ef.type = flg;", "sys->ef.type = (uint16_t)flg;")
    body = body.replace("eff[eno].tex_id = 1;", "eff[eno].tex_id = 1;\n            recvx_actor_moth_rinpun_bind(epw,eno);")
    body = body.replace("njCalcPoints(", "recvx_moth_calc_points(")
    body = body.replace("EXP0_I(64) * 12", "recvx_moth_index(EXP0_I(64),3) * 12")
    body = re.sub(r"\(\*\(float \*\)\(\(char \*\)epw->exp0 \+ \(\(i\) \* 12\) \+ (0x[89][0-9A-F])\)\)", r"EXP0_F(i * 12 + \1)", body)
    body = re.sub(r"\*\(float \*\)\(\(char \*\)epw->exp0 \+ \(\(i\) \* 12\) \+ (0x[89][0-9A-F])\)", r"EXP0_F(i * 12 + \1)", body)
    body = body.replace("*(int *)((char *)epw->exp0 + ((i) * 4) + 0xA0)", "EXP0_I(i * 4 + 0xA0)")
    body = body.replace("recvx_en06sub_CollisionOffset[epw->lkono]", "recvx_en06sub_CollisionOffset[recvx_moth_index(epw->lkono,4)]")
    for table, index in (("recvx_en06_DmgReact", "epw->wpnr_no"), ("recvx_en06_BloodTbl", "epw->djnt_no")):
        body = body.replace(f"{table}[{index}]", f"{table}[recvx_moth_index({index},sizeof({table})/sizeof(*{table}))]")
    body = re.sub(r"(recvx_en06(?:sub)?_bhEne06s?_(?:Mode0|BrainType|MoveMode2|NageMode2|DamageMode2|DeadMode2))\[([^\]]+)\]",
                  r"\1[recvx_moth_index(\2,sizeof(\1)/sizeof(*\1))]", body)
    body = re.sub(r"[ \t]+(?=\n)", "", body)
    if re.search(r"bhEne_CallocWork\(|EXP0_I\(0x84\)|mk[fa]P->|\*\(int\s*\*\).*exp[012]", body):
        raise ValueError("Unresolved moth operand: " + name)
    return body


def adapt_rinpun(body):
    body = body.replace("void bhEff_E06_Rinpun(", "void recvx_raw_bhEff_E06_Rinpun(", 1)
    body = body.replace("bhSetExtraEffectWork()", "AllocOworkOne()")
    body = body.replace("op->exp0 = (unsigned char*)pp;", "op->exp0 = (unsigned char*)pp;\n        recvx_actor_moth_rinpun_reserve(op);")
    body = body.replace("rand()", "recvx_actor_source_rand()")
    body = body.replace("float px, py, pz; // not from DWARF", "float px = 0.0f, py = 0.0f, pz = 0.0f;")
    body = body.replace("op->ct0 = 30.0f + (30.0f * (-recvx_actor_source_rand() / -2.1474836E9f));",
                        "op->ct0 = (int)(30.0f + (30.0f * (-recvx_actor_source_rand() / -2.1474836E9f)));")
    body = body.replace("(int)(4.0f * (-recvx_actor_source_rand() / -2.1474836E9f))", "(int)(4.0f * recvx_moth_random())")
    body = body.replace("(int)(3.0f * (-recvx_actor_source_rand() / -2.1474836E9f))", "(int)(3.0f * recvx_moth_random())")
    body = body.replace("op->func = (void*)bhEff_E00_DrawParticleSpr;", "op->func = NULL; /* The ef_fnc consumer projects the original sprite operands. */")
    body = body.replace("pp = (P_WRK*)op->exp0;", "pp = recvx_actor_moth_rinpun_work(op);")
    body = body.replace("int i;\n            O_WRK* pp;", "int slot;\n            O_WRK* other;")
    body = body.replace("*(int*)&plp->mode0 = 2;", "plp->mode0 = 2; plp->mode1 = plp->mode2 = plp->mode3 = 0;")
    body = body.replace("pp = eff;", "other = eff;").replace("for (i = 0; i < 512; i++, pp++)", "for (slot = 0; slot < 512; slot++, other++)")
    body = body.replace("((pp->flg & 0x1)) && (pp->id == op->id)", "((other->flg & 0x1)) && (other->id == op->id)").replace("pp->ct1 = 0;", "other->ct1 = 0;")
    body = body.replace("pp->col |= op->ct2 << 24;", "pp->col |= (uint32_t)op->ct2 << 24;")
    return re.sub(r"[ \t]+(?=\n)", "", body)


def append_moth(parts, record, receipts):
    parts.append(r'''
static unsigned recvx_moth_index(int value,size_t count)
{
    if (value < 0 || (size_t)value >= count) recvx_actor_source_invalid("moth.source-index");
    return (unsigned)value;
}
static int recvx_moth_joint_count(BH_PWORK *actor)
{
    const unsigned count=recvx_actor_spider_motion(actor,0)->obj_num;
    if (count>64u) recvx_actor_source_invalid("moth.motion.joint-count");
    return (int)count;
}
static float recvx_moth_random(void)
{
    const float value = (float)recvx_actor_source_rand()/2147483648.0f;
    /* Rounding the top RNG values to 1.0 would index past PS2 source tables. */
    return value < 1.0f ? value : 0.999999940395355224609375f;
}
static void recvx_moth_calc_points(NJS_MATRIX *matrix,const NJS_POINT3 *source,
    NJS_POINT3 *destination,int count)
{
    for (int i=0;i<count;++i) njCalcPoint(matrix,&source[i],&destination[i]);
}
#define EXP0_C(o) (*(signed char*)recvx_actor_moth_bytes(epw,(o),1))
#define EXP0_US(o) (*(unsigned short*)recvx_actor_moth_bytes(epw,(o),2))
#define EXP0_I(o) (*(int*)recvx_actor_moth_bytes(epw,(o),4))
#define EXP0_F(o) (*(float*)recvx_actor_moth_bytes(epw,(o),4))
#define njRotate(m,v,a) recvx_actor_spider_rotate(m,v,a)
#define njArcSin(v) recvx_actor_spider_asin(v)
''')
    for filename, digest in INPUTS.items():
        path = "src/ps2/veronica/prog/" + filename
        original = source(path)
        if hashlib.sha256(original.encode()).hexdigest() != digest:
            raise ValueError("Moth source drift: " + path)
        if filename == "effsub2.c":
            names = ["bhEff_E06_Rinpun"]
            symbols = []
            prefix = ""
        else:
            names = re.findall(r"^(?:void|int) (bhEne06\w*)\([^;\n]*\)\s*\{", original, re.M)
            start = "static int ENE06_HITPOINT" if filename == "en06.c" else "typedef void (*Mode0_proc)"
            prefix = original[original.index(start):original.index(extract(original, names[0]))]
            prefix = re.sub(r"STRIPPED_DOUBLE_CODE\(\);[^\n]*", "", prefix)
            symbols = re.findall(r"^(?:static )?\w+\s+(\w+)(?:\[[^;=]*\])?\s*=", prefix, re.M)
            symbols += re.findall(r"^typedef void \(\*(\w+)\)", prefix, re.M)
        def namespace(body):
            for symbol in symbols:
                body = re.sub(r"\b" + symbol + r"\b", "recvx_" + filename[:-2] + "_" + symbol, body)
            return body
        parts.extend(prototype(extract(original, name), name) + ";" for name in names)
        prefix = namespace(prefix).replace("{ 0x00, 0xFF", "{ 0x00, -1")
        parts.append(re.sub(r"[ \t]+(?=\n)", "", prefix))
        for name in names:
            old = extract(original, name)
            new = adapt_rinpun(old) if filename == "effsub2.c" else adapt_actor(namespace(old), name)
            spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
                          source=old[a:b], generated=new[c:d])
                     for tag,a,b,c,d in actor_opcodes(old, new)
                     if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["generated_start"],span["generated_end"]
                if inverse[a:b] != span["generated"]:
                    raise ValueError("Moth inverse span drift: " + name)
                inverse = inverse[:a] + span["source"] + inverse[b:]
            if inverse != old:
                raise ValueError("Moth inverse body drift: " + name)
            record(name,old,new)
            receipts[-1].update(complete=False, source_file=path, adaptation_spans=spans,
                inverse_matches_source=True, generated_symbol="recvx_raw_" + name if name in RAW else name,
                classification="source-authored-trivial-excluded" if name in EMPTY else "source-family-adapted-pending-full-closure",
                caller="bhControlEnemy ID6/31; bhControlEffect ID260",
                owner="Original BH_PWORK and room-scoped expansion or shared effect pool",
                remaining="ID27 egg family, uncovered combat branches and runtime verification")
    parts.append("\n".join("#undef " + name for name in ("EXP0_C", "EXP0_US", "EXP0_I", "EXP0_F", "njRotate", "njArcSin")))


def append_moth_egg(parts, record, receipts):
    path = "src/ps2/veronica/prog/en27.c"
    original = source(path)
    empty = {"bhEne27_MV00", "bhEne27_Nage", "bhEne27_Damage", "bhEne27_Die"}
    names = re.findall(r"^void (bhEne27\w*)\([^;\n]*\)\s*\{", original, re.M)
    def head(body, name):
        value = body.split("{", 1)[0].strip()
        if name in empty: value = re.sub(r"\((?:void)?\)", "(BH_PWORK *epw)", value)
        if name == "bhEne27": value = value.replace("bhEne27(", "recvx_raw_bhEne27(")
        return value
    prefix = original[original.index("typedef void (*bhEne27_Mode0_proc"):original.index(extract(original, names[0]))]
    prefix = re.sub(r"STRIPPED_DOUBLE_CODE\(\);[^\n]*", "", prefix)
    parts.extend(head(extract(original, name), name) + ";" for name in names)
    parts.append(prefix)
    for name in names:
        old = extract(original, name)
        new = old.replace(old.split("{", 1)[0].strip(), head(old, name), 1)
        if name in empty: new = new.replace("{", "{\n    (void)epw;", 1)
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
        new = new.replace("epw->mnwP = (MN_WORK*)sys->plmthp;", "epw->mnwP = recvx_actor_egg_bank(epw);")
        new = re.sub(r"&plp->mdl\[([67])\]", r"recvx_actor_egg_model(epw,\1)", new)
        new = new.replace("epw->ct2 = (unsigned int)(", "epw->ct2 = (int)(")
        new = new.replace("NJS_MKEY_F_MOD* mkfP;", "RecvxSpiderMotionOperand mkfP;")
        new = new.replace("mkfP = epw->mnwP[epw->mtn_no].md2P->p[0];", "mkfP = recvx_actor_spider_track(epw,(int)epw->mtn_no,0);")
        for axis in range(3): new = new.replace("mkfP->key["+str(axis)+"]", "recvx_actor_spider_translation(&mkfP)")
        new = re.sub(r"epw->mnwP\[epw->mtn_no\]\.frm_num", "recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num", new)
        new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0 = 1; plp->mode1 = plp->mode2 = plp->mode3 = 0;")
        new = new.replace("owk = epw->mlwP->owP;", "owk = recvx_actor_model_joint_work(epw->mlwP,0);")
        new = new.replace("(NJS_POINT3*)&epw->mlwP->owP->mtx[12]", "(NJS_POINT3*)&recvx_actor_model_joint_work(epw->mlwP,0)->mtx[12]")
        new = new.replace("char NullTree[2] = { 0, 0xFF };", "char NullTree[2] = { 0, -1 };")
        new = new.replace("bhEne_GetPartsPos(epw, NullTree, &pos);", "recvx_raw_bhEne_GetPartsPos(epw, NullTree, &pos, NullTree, sizeof(NullTree));")
        if name == "bhEne27": new = new.replace("bhEne27_Mode0[epw->mode0]", "bhEne27_Mode0[recvx_egg_index(epw->mode0,6)]")
        new = new.replace("bhEne27_MoveMode2[epw->mode2]", "bhEne27_MoveMode2[recvx_egg_index(epw->mode2,3)]")
        new = re.sub(r"[ \t]+(?=\n)", "", new)
        spans = [dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d])
                 for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
        inverse=new
        for span in reversed(spans):
            a,b=span["generated_start"],span["generated_end"]
            assert inverse[a:b]==span["generated"]
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse!=old: raise ValueError("Egg inverse drift: "+name)
        record(name,old,new)
        receipts[-1].update(complete=False,source_file=path,adaptation_spans=spans,inverse_matches_source=True,
            generated_symbol="recvx_raw_bhEne27" if name=="bhEne27" else name,
            classification="source-authored-trivial-excluded" if name in empty else "source-family-adapted-pending-runtime",
            caller="ID6 Nage frame29 / player reset -> same-scan ID27",owner="same BH_PWORK; current player models6/7 and motion bank; shared effects",
            remaining="natural incubation/escape/drop, room return and profile parity runtime")
