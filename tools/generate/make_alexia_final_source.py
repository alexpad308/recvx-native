"""EN13, its EN18/13B children and linked EN14/30 controllers.

Keep PS2 scalar offsets, project the pointer cells into the room owner. No
separate boss scheduler: bhControlEnemy traverses the live source pool.
"""
import hashlib
import re
from make_pad_source import ROOT, source, function


def _private(text, number):
    names = ("DmgReact CombWepTbl CombJointTbl BloodTbl CapColTab SdwTab flip_tree ShapeTbl_Acid_F ShapeTbl_Acid_S HeartBeat "
             "SpawnAttacker Tentacle Tentacle2 Tentacle3 Tentacle4").split()
    return re.sub(r"\b(" + "|".join(names) + r")\b", f"recvx_en{number}_" + r"\1", text)


def _body(text, name):
    if name == "bhEne13_GetChild":
        # The common extractor recognizes arithmetic and void return types.
        return function(text.replace("BH_PWORK** bhEne13_GetChild", "void bhEne13_GetChild"), name).replace(
            "void bhEne13_GetChild", "BH_PWORK** bhEne13_GetChild")
    return function(text, name)


def _prototypes(text):
    return re.findall(r"^(?:int|void|BH_PWORK\*\*) (bhEne\w+)\([^)]*\)\s*\{", text, re.M)


def _parent(new, name):
    new = new.replace("bhEne_CallocWork(992, 8)", "final_allocate(epw)")
    new = new.replace("*((BH_PWORK**)epw->exp0 + (EXP0_I(108) + 11)) = ep;",
                      "if ((unsigned)EXP0_I(108)>=12u) recvx_actor_source_invalid(\"alexia.final.baby-capacity\");\n"
                      "            final_bind(epw,11u+(unsigned)EXP0_I(108),ep);")
    new = new.replace("*(BH_PWORK**)&epw->exp0[112] = ep;", "final_bind(epw,23u,ep);")
    new = new.replace("return (BH_PWORK**)&epw->exp0[44];", """if ((unsigned)*num>12u) recvx_actor_source_invalid("alexia.final.baby-count");
    for(int i=0;i<*num;++i) (void)final_link(11u+(unsigned)i);
    return &FINAL_WORK.links[11];""")
    new = new.replace("((BH_PWORK**)epw->exp0)[i + 5]", "final_link(i + 5)")
    new = re.sub(r"\*\(BH_PWORK\*\*\)\(&epw->exp0\[(\d+)\](?: \+ \(4 \* ([ij])\))?\)",
                 lambda m: "final_link(" + str(int(m[1]) // 4) + (" + " + m[2] if m[2] else "") + ")", new)
    new = re.sub(r"\*\(BH_PWORK\*\*\)&epw->exp0\[(\d+)\]",
                 lambda m: "final_link(%d)" % (24 if m[1] == "976" else 23 if m[1] == "112" else int(m[1]) // 4), new)
    # The original advances from EN18 type1 in a contiguous pool. The three
    # already-bound references are authoritative even with a sparse free list.
    new = new.replace("final_link(2) + EXP0_I(128)", "final_link(2u + recvx_actor_spider_index(EXP0_I(128),3))")
    new = re.sub(r"final_link\(([^)]+)\) = bhSetEnemy\(&([a-zA-Z0-9]+), rom->ene_n\);",
                 r"final_spawn(epw,\1,&\2);", new)
    new = re.sub(r"\*\(NJS_CNK_OBJECT\*\*\)&epw->exp0\[(\d+)\]",
                 lambda m: f"FINAL_WORK.roots[{(int(m[1])-92)//4}]", new)
    new = new.replace("(NJS_VECTOR**)&epw->exp0[732]", "FINAL_WORK.vertices")
    new = new.replace("(*(unsigned short**)&epw->exp0[976])[3] = no;", "final_link(24)->type = (unsigned short)no;")
    for i in range(4):
        new = new.replace(f"(*(unsigned char**)&epw->exp0[976])[{12+i}]", f"final_link(24)->mode{i}")
        new = re.sub(r"\(\(unsigned char\*\*\)epw->exp0\)\[([15]) \+ i\]\[" + str(12+i) + r"\]",
                     rf"final_link(\1 + i)->mode{i}", new)
    new = new.replace("NJS_POINT4", "RecvxActorLaserPoint4").replace("HDR_PS", "RecvxFinalHeader")
    new = new.replace("bhEne_CallocWork(nVtx * 32, 64)", "final_backup(no,(unsigned)nVtx)")
    if name in ("bhEne13_StoreObject", "bhEne13_RestoreObject"):
        new = new.replace("    pObj = epw->mlwP->objP;", """    if ((unsigned)no>50u || (unsigned)epw->mlwP->obj_num>50u-(unsigned)no)
        recvx_actor_source_invalid("alexia.final.object-count");
    pObj = epw->mlwP->objP;""")
    if name == "bhEne13_RestoreObject":
        new = new.replace("nVtx = pHdr->usIndexMax;", """nVtx = (int)final_vertex_count(pModel);
            if (!ps || (unsigned)nVtx!=FINAL_WORK.vertex_count[no])
                recvx_actor_source_require("alexia.final.vertex-restore");""")
    new = new.replace("nVtx = pHdr->usIndexMax;", "nVtx = (int)final_vertex_count(" +
                      ("pObj->model" if name == "bhEne13_ScaleModel" else "pModel") + ");")
    new = new.replace("0xFFFFE000", "-8192")
    new = new.replace("j = 3.0f * njRandom();", "j = (int)recvx_actor_spider_index((int)(3.0f * njRandom()),3);")
    for i, axis in enumerate("xyz"):
        new = new.replace("cam.of" + axis, f"(*recvx_actor_worm_camera_axis({i}))")
    new = re.sub(r"\b(cher_06[013]|cler_04[235])\b", r"recvx_en23_\1", new)
    new = re.sub(r"(bhEne_AddNullTrans(?:Dir)?\(plp, (?:plp->ayp, )?)(trans\[sys->ply_id\]\[\d\])\);",
                 r"\1\2, recvx_en23_player_track_size(\2));", new)
    new = new.replace("[sys->ply_id]", "[recvx_actor_spider_index(sys->ply_id,3)]")
    new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
    for obj in ("epw", "plp"):
        new = new.replace(f"{obj}->mnwP[{obj}->mtn_no].frm_num",
                          f"(int)recvx_actor_spider_motion({obj},(int){obj}->mtn_no)->frm_num")
    new = new.replace("    bhEne13_Mode0[", "    final_parent(epw);\n    bhEne13_Mode0[")
    if name == "bhEne13_InitDamage":
        # PS2 only assigns these on a strictly positive hit. Guard their
        # consumption rather than manufacturing damage for an unresolved hit.
        new = new.replace("int wep_no;", "int wep_no = -1;").replace("int dflg, flg;", "int dflg = 0, flg;")
        new = new.replace("switch (wep_no)", "if (wep_no<0) recvx_actor_source_required_damage();\n        switch (wep_no)")
        new = new.replace("recvx_actor_source_required_damage()", 'recvx_actor_source_require("alexia.final.damage-selection")')
    if name == "bhEne13_PutAttacker":
        new = new.replace("    for (i = 0; i < EXP0_I(108); i++)", """    if ((unsigned)no>=3u) recvx_actor_source_invalid("alexia.final.spawn-index");
    for (i = 0; i < EXP0_I(108); i++)""")
    if re.search(r"\*\*\).*?exp0|exp0\[(?:976|732|44)\]|bhEne_CallocWork", new):
        raise ValueError("EN13 pointer adaptation drift " + name)
    return new


def _tentacle(new):
    new = new.replace("    bhEne18_Mode0[", "    final_child(epw,0);\n    bhEne18_Mode0[")
    new = new.replace("bhEne_CallocWork(0x18, 8)", "FINAL_WORK.tentacles[epw->type].raw")
    for i, offset in enumerate(["4", "8", "C"]):
        new = new.replace(f"*(NJS_CNK_OBJECT **)(epw->exp0 + 0x{offset})", f"FINAL_WORK.shapes[epw->type][{i}]")
    new = new.replace("*(ATR_WORK **)(epw->exp0 + 0x14) = &sys->mwalp[sys->mwal_n];",
                      "FINAL_WORK.walls[epw->type] = recvx_actor_worm_wall_slot();")
    new = new.replace("*(ATR_WORK **)(epw->exp0 + 0x14)", "final_wall(epw->type)")
    new = new.replace("pos[epw->ct1]", "pos[recvx_actor_spider_index(epw->ct1,3)]")
    new = new.replace("effoff[(int)(blp->num * (-rand() / -2.1474836e9f))]",
                      "effoff[recvx_actor_spider_index((int)(blp->num * (-rand() / -2.1474836e9f)),(unsigned)blp->num)]")
    new = re.sub(r"bhEne_GetShapeCnt\((\w+), epw->ct0\)",
                 r"recvx_actor_worm_shape(\1,sizeof(\1)/sizeof(*\1),epw->ct0)", new)
    return _private(new, "18")


def _arm(new):
    new = new.replace("    bhEne13B_Mode0[", "    final_child(epw,1);\n    bhEne13B_Mode0[")
    new = new.replace("bhEne_CallocWork(520, 8)", "FINAL_WORK.arm.raw")
    new = new.replace("EXP0_ATR(i) = &sys->mwalp[sys->mwal_n];", "FINAL_WORK.walls[10+i] = recvx_actor_worm_wall_slot();")
    new = new.replace("EXP0_ATR(i)", "final_wall(10u+(unsigned)i)")
    new = new.replace("EXP0_P3(i)", "((NJS_POINT3*)(epw->exp0+132+i*12))")
    return new.replace("        int i;\n", "")

def append_final(parts, record, receipts):
    path = "src/ps2/veronica/prog/"
    inc = "include/ps2/veronica/prog/"
    texts = {k: source(path + "en" + k + ".c") for k in ("13", "13sub", "18", "14", "30")}
    hdr = source(inc + "en18.h")
    parts.append(hdr[hdr.index("typedef struct ENE18_EO"):hdr.index("void bhEne18(")])
    hdr = source(inc + "njplus.h")
    parts.append(hdr[hdr.index("typedef struct HDR_PS"):hdr.index("} HDR_PS;")+len("} HDR_PS;")].replace("HDR_PS", "RecvxFinalHeader"))
    parts.append('_Static_assert(sizeof(RecvxFinalHeader)==64 && sizeof(RecvxActorLaserPoint4)==16,"Alexia vertex layout");')
    bodies = []
    for number, text in texts.items():
        names = _prototypes(text)
        if not names:
            raise ValueError("missing EN" + number)
        for name in names:
            old = _body(text, name)
            decl = old.split("{")[0].strip()
            visibility = "" if name in ("bhEne13", "bhEne18", "bhEne14", "bhEne30") else "static "
            if decl.endswith("()"):
                decl = decl[:-2] + "(BH_PWORK* epw)"
                if old.split("{", 1)[1].strip() != "}":
                    raise ValueError("EN13 nonempty no-arg callback: " + name)
                new = visibility + decl + " { (void)epw; }"
            else:
                new = visibility + old
            parts.append(visibility + decl + ";")
            bodies.append((number, name, old, new))
    parts.append((ROOT / "native/src/versions/ps2/runtime/actor_alexia_final.inc").read_text(encoding="ascii"))
    parts.append("#define EXP0_I(o) (*(int *)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float *)(epw->exp0+(o)))")
    for number, begin, end in (
        ("13", "static ETTY_WORK ene18", "void bhEne13("),
        ("13sub", "Mode0_proc bhEne13B_Mode0", "void bhEne13B("),
        ("18", "static DMG_REACT DmgReact", "void bhEne18("),
        ("14", "static unsigned char flip_tree", "STRIPPED_DOUBLE_CODE()"),
        ("30", "static int ENE30_HITPOINT", "STRIPPED_DOUBLE_CODE()")
    ):
        text = texts[number]
        tables = text[text.index(begin):text.index(end)]
        tables = re.sub(r"^(?:Mode0_proc|MoveMode2_proc) (bhEne\w+)\[(\d+)\]", r"static void (*\1[\2])(BH_PWORK*)", tables, flags=re.M)
        tables = re.sub(r"^(void ?\(\*|ENE18_EO )", r"static \1", tables, flags=re.M)
        parts.append(_private(tables.replace("0x4, 0xFF", "0x4, -1"), number))
    parts.append("""#define lcmat (recvx_actor_source_active->alexia_matrix)
static int recvx_final_remap(const void *table,const char **bytes,size_t *size)
{
    if (table != recvx_en14_flip_tree) return -1;
    *bytes=(const char *)recvx_en14_flip_tree;
    *size=sizeof(recvx_en14_flip_tree);
    return 0;
}
static int recvx_final_damage_tables(unsigned id, COMBWEP_WORK **weapons,
    size_t *weapon_count, COMBJOINT_WORK **joints, size_t *joint_count)
{
    *weapon_count = 21;
    if (id == 18u) {
        *weapons = recvx_en18_CombWepTbl;
        *joints = recvx_en18_CombJointTbl;
        *joint_count = 14;
    } else if (id == 14u) {
        *weapons = recvx_en14_CombWepTbl;
        *joints = recvx_en14_CombJointTbl;
        *joint_count = 22;
    } else return -1;
    return 0;
}""")
    for number, name, old, new in bodies:
        if number == "13":
            new = _parent(new, name)
        elif number == "13sub":
            new = _arm(new)
        elif number == "18":
            new = _tentacle(new)
        elif number == "14":
            new = _flying(new)
            if name == "bhEne14_TailSwing":
                # NULL pushes the current matrix. Pop one after the inverse point transform.
                if new.count("njPushMatrix(NULL);") != 1 or new.count("njPopMatrix(1);") != 1:
                    raise ValueError("EN14 tail matrix pair drift")
                new = new.replace("njPushMatrix(NULL);", "njPushMatrixEx();")
                new = new.replace("njPopMatrix(1);", "njPopMatrixEx();")
        else:
            new = _baby(new)
        new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "(int)recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num")
        if name in ("bhEne14_HitMark", "bhEne18_HitMark"):
            count = 14 if number == "18" else 22
            new = new.replace("    blp = &", f"""    if ((unsigned)epw->wpnr_no>=21u || (unsigned)epw->djnt_no>={count}u)
        recvx_actor_source_invalid("alexia.final.hit-index");
    blp = &""")
        new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
        new = new.replace("njRandom()", "((float)-rand() / -2147483648.0f)").replace("rand()", "recvx_actor_source_rand()")
        record(name, old, new)
        receipts[-1].update(complete=False, source_file=path+"en"+number+".c",
            source_file_sha256=hashlib.sha256(texts[number].encode()).hexdigest(),
            caller="bhControlEnemy -> bhEne13 / bhEne14 / bhEne30 / bhEne18 / dynamic bhEne13B",
            owner="room and enemy generation, native pointer cells, source scalar exp0 and SYS.mwalp")
    fluid = function(source(path + "effsub2.c"), "bhEff_E13_Fluid")
    new = fluid.replace("rand()", "recvx_actor_source_rand()").replace("bhEff_SetBaseColor(op, -1);", "bhEff_SetBaseColor(op, UINT_MAX);")
    new = new.replace("uvtble[op->mtn_no][op->frm_no]", "uvtble[recvx_actor_spider_index((int)op->mtn_no,4)][recvx_actor_spider_index(op->frm_no,9)]")
    record("bhEff_E13_Fluid", fluid, new)
    receipts[-1].update(complete=False, source_file=path+"effsub2.c", caller="bhEne30_SetFluidEffect -> bhJumpEffect2[17]", owner="source O_WRK, shared 512 slots and TRS")
    parts.append("#define cam (recvx_actor_source_active->effect_camera)")
    effects = source(path + "effsub2.c")
    for name, caller in (("bhEff_E14_Fire", "bhEff_E03_Acid(type 6) -> bhJumpEffect2[19]"),
                         ("bhEff_E14_Mucus", "bhSetEffectTb -> bhEffModeSet -> bhJumpEffect2[23]")):
        old = function(effects, name)
        new = old
        def once(before, after):
            nonlocal new
            if new.count(before) != 1:
                raise ValueError(f"{name} source drift: {before}")
            new = new.replace(before, after)
        if name.endswith("_Fire"):
            new = new.replace("rand()", "recvx_actor_source_rand()").replace("cam.mtx[0][", "cam.mtx[")
            once("op->func   = (void*)bhEff_Draw3DSprite;", "/* Draw via the source ef_fnc queue. */")
            once("op->ct3 << 24", "(unsigned)op->ct3 << 24")
            once("lp = &rom->lgtp[1];", """if (!rom->lgtp || recvx_actor_source_active->effect_light_count < 2u)
                recvx_actor_source_require("alexia.final.fire-light");
            lp = &rom->lgtp[1];
            if ((lp->flg & 1u) && (lp->lkono < 0 || lp->lkono == INT_MAX))
                recvx_actor_source_invalid("alexia.final.fire-light-count");""")
            once("if ((njSqrt((px * px)", "if (!recvx_actor_player_invincible() && (njSqrt((px * px)")
            once("uvp = &uvtble[op->mtn_no][op->frm_no];", """if (op->mtn_no > 1u || (unsigned)op->frm_no >= (op->mtn_no ? 8u : 9u))
        recvx_actor_source_invalid("alexia.final.fire-uv");
    uvp = &uvtble[op->mtn_no][op->frm_no];""")
        else:
            once("op->func   = (void*)bhEff_E14_MucusDraw;", "/* Host projects world vertices once from ef_fnc. */")
            once("bhEff_SetBaseColor(op, -1);", "bhEff_SetBaseColor(op, UINT_MAX);")
            once("op->lkwkp = (unsigned char*)ep;", """op->lkwkp = (unsigned char*)ep;
                recvx_actor_particle_link_record(op, ep);""")
            once("case 3:\n        return;", """case 3:
        return;
    default:
        recvx_actor_source_invalid("alexia.final.mucus-mode");""")
            once("O_WRK* opp;", "BH_PWORK* opp;")
            once("opp = (O_WRK*)op->lkwkp;", "opp = recvx_actor_mucus_parent(op);")
            once("&opp->mlwP->owP[op->lkono].mtx", "recvx_actor_model_joint_matrix(opp->mlwP,op->lkono)")
            once("uvp = &uvtble[i][op->frm_no];", """if ((unsigned)i >= 3u || (unsigned)op->frm_no >= (i == 0 ? 8u : i == 1 ? 12u : 20u))
            recvx_actor_source_invalid("alexia.final.mucus-uv");
        uvp = &uvtble[i][op->frm_no];""")
        record(name, old, new)
        receipts[-1].update(complete=False, source_file=path+"effsub2.c", caller=caller,
            owner="source O_WRK, shared ef_fnc and room generation")
    parts.append("#undef cam")
    parts.append("#undef lcmat\n#undef FINAL_WORK\n#undef EXP0_I\n#undef EXP0_F")

def _flying(new):
    new = new.replace("    bhEne14_Mode0[", "    final_flying(epw);\n    bhEne14_Mode0[")
    new = new.replace("bhEne_CallocWork(584, 8)", "FINAL_WORK.flying.raw")
    new = new.replace("*(O_WRK **)(epw->exp0 + 0x244) = NULL;", "FINAL_WORK.rocket_epoch=0;")
    new = new.replace("*(O_WRK **)(epw->exp0 + 0x244) = op;", """FINAL_WORK.rocket_slot=(unsigned)i;
            FINAL_WORK.rocket_epoch=recvx_actor_source_active->effect_epoch[i];
            if (!FINAL_WORK.rocket_epoch) recvx_actor_source_require("alexia.final.launcher-owner");""")
    new = new.replace("*(int *)(epw->exp0 + 0x244) != 0", "final_rocket() != NULL")
    for offset, field in zip(("10", "14", "18", "64", "68", "6C"), ("px", "py", "pz", "lox", "loy", "loz")):
        new = new.replace(f"*(float *)(*(int *)(epw->exp0 + 0x244) + 0x{offset})", f"final_rocket()->{field}")
    new = new.replace("NJS_MKEY_A_MOD* mkaP;", "short angles[3];")
    new = re.sub(r"mkaP = epw->mnwP\[epw->mtn_no\].md2P\[6\].p\[1\];\s*mkaP \+= \(epw->frm_no / 65536\);",
                 "recvx_actor_alexia_angles(epw,6,angles);", new)
    new = re.sub(r"mkaP = \(NJS_MKEY_A_MOD\*\)epw->mnwP\[epw->mtn_no\].md2P\[(obj_list(?:_f)?\[i\])\].p\[1\] \+ \(epw->frm_no / 65536\);",
                 r"recvx_actor_alexia_angles(epw,(unsigned)\1,angles);", new)
    new = new.replace("mkaP->key", "angles")
    new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
    new = new.replace("njTranslateEx((NJS_POINT3 *)objp->pos);", "njTranslate(NULL,objp->pos[0],objp->pos[1],objp->pos[2]);")
    new = new.replace("njRotateEx(objp->ang, 0);", "njRotateZ(NULL,objp->ang[2]); njRotateY(NULL,objp->ang[1]); njRotateX(NULL,objp->ang[0]);")
    new = new.replace("njRotate(", "recvx_actor_spider_rotate(")
    new = new.replace("eff[eno].txp[0] = epw->mdl[2].texP;", "eff[eno].txp[0] = epw->mdl[2].texP;\n            recvx_actor_spider_acid_texture(eno,epw);")
    new = re.sub(r"asinf\(([^()]+)\)", r"asinf(fmaxf(-1.0f,fminf(1.0f,\1)))", new)
    new = re.sub(r"bhEne_GetShapeCnt\((\w+), fno\)", r"recvx_actor_worm_shape(\1,sizeof(\1)/sizeof(*\1),fno)", new)
    if "0x244" in new or "mkaP" in new:
        raise ValueError("EN14 pointer adaptation drift")
    return _private(new, "14")


def _baby(new):
    new = new.replace("    bhEne30_Mode0[", "    final_baby(epw);\n    bhEne30_Mode0[")
    new = new.replace("bhEne_CallocWork(252, 8)", "final_baby_work(epw)")
    new = new.replace("bhEne_SetBloodEffect5(", "recvx_core53_blood(")
    new = new.replace("mtn[epw->ct1]", "mtn[recvx_actor_spider_index(epw->ct1,3)]")
    new = re.sub(r"ENE30_HITPOINT\[(.+?)\];", r"ENE30_HITPOINT[recvx_actor_spider_index(\1,16)];", new)
    new = re.sub(r"mtn\[(\(\(\(.*rand\(\).*?)\];", r"mtn[recvx_actor_spider_index(\1,3)];", new)
    return _private(new, "30")
