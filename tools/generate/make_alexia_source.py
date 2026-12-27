"""PS2 ID12 and its fire effects. Keep PS2 scalar offsets and native pointers separate."""
import hashlib
import re

from make_pad_source import source, function


def append_alexia(parts, record, receipts):
    path = "src/ps2/veronica/prog/"
    actor = source(path + "en12.c")
    effects = source(path + "effsub2.c")
    hdr = source("include/ps2/veronica/prog/en12.h")
    parts.append(hdr[hdr.index("typedef struct EN12_WORK"):hdr.index("void bhEne12(")])
    prototypes = re.findall(r"^(?:void|int) bhEne12\w*\([^)]*\);", hdr, re.M)
    if len(prototypes) != 32:
        raise ValueError("ID12 controller inventory")
    parts.append("\n".join(("static " if "_" in proto.split("(")[0] else "") +
                           proto.replace("MV05()", "MV05(BH_PWORK* epw)") for proto in prototypes))
    original = actor[actor.index("NJS_POINT3 vm1_013"):actor.index("void bhEne12(")]
    private = ("vm1_013 vm1_014 flip_tree SdwTab joint_tree DmgReact CombWepTbl CombJointTbl "
               "BloodTbl CapColTab pc_eff_tab alex_eff_tab ShapeTbl_Acid").split()

    def qualify(text):
        return re.sub(r"\b(" + "|".join(private) + r")\b", r"recvx_en12_\1", text)

    tables = re.sub(r"^(NJS_POINT3 |EN12_WORK |void\(\*)", r"static \1", original, flags=re.M)
    tables = tables.replace("= {};", "= {0};").replace("0xFF", "-1")
    parts.append(qualify(tables))
    parts.append("""
static int recvx_alexia_remap(const void *table,const char **bytes,size_t *size)
{
    if(table!=recvx_en12_flip_tree)return -1;
    *bytes=(const char *)recvx_en12_flip_tree;*size=sizeof(recvx_en12_flip_tree);return 0;
}
static int recvx_alexia_damage_tables(COMBWEP_WORK **w,size_t *wc,COMBJOINT_WORK **j,size_t *jc)
{
    *w=recvx_en12_CombWepTbl;*wc=21;*j=recvx_en12_CombJointTbl;*jc=33;return 0;
}
#define EXP0_I(o) (*(int *)(epw->exp0+(o)))
#define lcmat (recvx_actor_source_active->alexia_matrix)
#define njRotate(m,v,a) recvx_actor_spider_rotate(m,v,a)
""")
    for proto in prototypes:
        name = proto.split("(")[0].split()[-1]
        old = function(actor, name)
        new = old if name == "bhEne12" else "static " + old
        if name == "bhEne12":
            new = new.replace("    if (epw->mode0 != 5)", """    recvx_actor_alexia_validate(epw);
    if (epw->mode0 != 5)""")
            new = new.replace("    bhEne12_CallSE(epw);", """    (void)recvx_actor_alexia_work(epw);
    bhEne12_CallSE(epw);""")
            # The protected rescue takes the same MV07 transition without
            # reading a nonexistent impact joint or producing a fake hit.
            hit = "if (epw->flg & 4) {"
            if new.count(hit)!=1:raise ValueError("Alexia rescue gate drift")
            new = new.replace(hit, """if ((epw->flg & 4) || (epw->mode0==5 && epw->mnwP==sys->rmthp &&
            epw->mtn_no==1u && (epw->flg&0x20u) && plp->mode0==1u && (sys->sp_flg&0x40u) &&
            !(sys->rm_flg&1u) &&
            sys->stg_no==9 && sys->rom_no==30 && recvx_actor_source_active->effect_room_case==1u &&
            recvx_actor_player_protected())) {""")
            new = new.replace("            epw->flg &= ~4;","            const int struck=(epw->flg&4)!=0;\n            epw->flg &= ~4;")
            new = new.replace("            bhEne12_HitMark(epw);","            if(struck)bhEne12_HitMark(epw);")
        if name == "bhEne12_AvoidWall":
            new = new.replace("return (int)hp;", "return hp != NULL;")
        if name == "bhEne12_LookPlayaer":
            # Unit-vector products can round just outside the inverse sine domain.
            new = re.sub(r"asinf\(([^()]+)\)", r"asinf(fmaxf(-1.0f,fminf(1.0f,\1)))", new)
        if name == "bhEne12_NG00":
            new = new.replace("            njCalcPoint(NULL, &pos[plp->mode2]", """            if (plp->mode2>1u) recvx_actor_source_invalid("alexia.grab-pose");
            njCalcPoint(NULL, &pos[plp->mode2]""")
        if name == "bhEne12_MV05":
            new = "static void bhEne12_MV05(BH_PWORK* epw) { (void)epw; }"
        if name == "bhEne12_MV04":
            # DWARF reconstruction only assigns targets for moving players.
            # The stationary case has zero lead, aim at the current player.
            new = new.replace("    static float dist;", "").replace("dist = 0;", "angx = plp->px;\n            angz = plp->pz;")
        if name == "bhEne12_BR00":
            new = new.replace("(int)(16.0f * ((float)-rand() / -2147483648.0f))",
                              "recvx_actor_spider_index((int)(16.0f * ((float)-rand() / -2147483648.0f)),16)")
        if name == "bhEne12_HitMark":
            new = new.replace("    blp = &BloodTbl", """    if ((unsigned)epw->wpnr_no>=21u || (unsigned)epw->djnt_no>=22u)
        recvx_actor_source_invalid("alexia.hit-index");
    blp = &BloodTbl""")
        new = new.replace("bhEne_CallocWork(", "recvx_actor_child_allocate(epw, ")
        new = new.replace("EXP0_I(0x20) = (int)&eff[eno];", "recvx_actor_alexia_bind(epw,0,eno);")
        new = new.replace("eff[eno].exp1 = (unsigned char*)EXP0_I(32);", "recvx_actor_alexia_parent(eno,recvx_actor_alexia_work(epw)->fire[0]);")
        new = new.replace("((O_WRK**)(epw->exp0))[i + 10] = &eff[eno];", "recvx_actor_alexia_bind(epw,i+1,eno);")
        new = new.replace("((O_WRK**)(epw->exp0))[i + 10]->", "eff[eno].")
        new = new.replace("op = ((O_WRK**)(epw->exp0))[i + 10];", "op = recvx_actor_alexia_link(epw,i+1);")
        new = new.replace("EXP0_I(24)", "recvx_actor_alexia_work(epw)->leg")
        new = new.replace("(int)(&joint_tree", "(&joint_tree")
        new = new.replace("bhEne_GetShapeCnt(ShapeTbl_Acid,", "recvx_actor_worm_shape(ShapeTbl_Acid,6,")
        new = new.replace("vm1_013);", "vm1_013,57);").replace("vm1_014);", "vm1_014,150);")
        new = new.replace("eff[eno].txp[0] = epw->mdl[2].texP;", "eff[eno].txp[0] = epw->mdl[2].texP;\n            recvx_actor_spider_acid_texture(eno,epw);")
        new = new.replace("NJS_MKEY_A_MOD* mkaP;", "short alexia_angles[3];")
        new = re.sub(r"mkaP = epw->mnwP\[epw->mtn_no\].md2P(\[5\])?->?p\[1\];\s*mkaP \+= \(epw->frm_no / 65536\);",
                     "recvx_actor_alexia_angles(epw,0,alexia_angles);", new)
        new = re.sub(r"mkaP = epw->mnwP\[epw->mtn_no\].md2P\[5\].p\[1\];\s*mkaP \+= \(epw->frm_no / 65536\);",
                     "recvx_actor_alexia_angles(epw,5,alexia_angles);", new)
        new = new.replace("mkaP->key", "alexia_angles")
        for obj in ("epw", "plp"):
            new = new.replace(f"{obj}->mnwP[{obj}->mtn_no].frm_num", f"(int)recvx_actor_spider_motion({obj},(int){obj}->mtn_no)->frm_num")
        new = new.replace("(void*)epw->mlwP;  // Hack", "")
        new = new.replace("*(unsigned int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        new = new.replace("plp->mnwP= epw->mnwPb;", "plp->mnwP= plp->mnwPb; /* Return the borrowed motion bank. */")
        if name == "bhEne12_NG00":
            # Original whole body followed by node zero of each weapon hand.
            for part, operand in enumerate(("plp->mlwP->objP, plp->mlwP->obj_num",
                                            "sys->obwp->mlwP->objP, 1U",
                                            "sys->obwp[1].mlwP->objP, 1U")):
                call = f"npSetAllMatColor({operand}, 0xFF402020);"
                if new.count(call) != 1:
                    raise ValueError("EN12 grab material operand drift")
                new = new.replace(call, f"recvx_actor_player_material({part}u, 0xFF402020u);")
        new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        record(name, old, qualify(new))
        receipts[-1].update(source_file=path+"en12.c", table_sha256=hashlib.sha256(original.encode()).hexdigest(),
                            caller="bhControlEnemy -> bhEne12", owner="ID12 generation, player motion and shared effect pool")
    parts.append("#undef EXP0_I\n#undef lcmat\n#undef njRotate")

    parts.append("#define PEXP0_F(o) (*(float *)(plp->exp0+(o)))\n#define cam (recvx_actor_source_active->effect_camera)")
    for suffix in ("FireManager", "Fire", "FireSpark", "FrameLiquid", "Fire2", "Fire3", "BintaEffControl"):
        name = "bhEff_E12_" + suffix
        old = function(effects, name)
        new = old.replace("rand()", "recvx_actor_source_rand()")
        # Host projects these source queues after control, never stores a PS2 code pointer.
        new = re.sub(r"op->func = \(void\*\)bhEff_\w+;", "/* Draw by source queue and ID. */", new)
        new = re.sub(r"op->(ct[023]) << 24", r"(unsigned)op->\1 << 24", new)
        new = new.replace("sys->ef_tn[4] + ", "/* selector 4, local animation */ ")
        new = new.replace("bhSetExtraEffectWork()", "AllocOworkOne()")
        new = new.replace("pp = (P_WRK*)op->exp0;", "pp = recvx_actor_worm_particle_work(op);")
        new = new.replace("eff[eno].exp1 = op->exp1;", "recvx_actor_alexia_parent(eno,recvx_actor_alexia_manager(op));")
        new = new.replace("ep = (BH_PWORK*)op->lkwkp;", """ep = (BH_PWORK*)op->lkwkp;
    if (ep && op->mode1 >= 1 && op->mode1 <= 3) (void)recvx_actor_alexia_work(ep);""")
        if suffix == "FireManager":
            new = new.replace("op->exp0 = (unsigned char*)AllocOworkOne();",
                              "op->exp0 = (unsigned char*)AllocOworkOne();\n            if (!op->exp0) recvx_actor_source_require(\"alexia.fire-list\");")
        if suffix == "Fire":
            new = re.sub(r"O_WRK\* fireman, \*\*ent;.*?O_WRK\* temp;[^\n]*", "O_WRK* temp;", new, flags=re.S)
            new = new.replace("cam.mtx[0][", "cam.mtx[").replace("njCalcVector(cam.mtx,", "njCalcVector(&cam.mtx,")
            new = re.sub(r"fireman = \(O_WRK\*\)rom->lgtp;.*?lp = \(LGT_WORK\*\)&fireman->mbp;",
                         'lp = rom->lgtp;\n            if (!lp) recvx_actor_source_require("alexia.fire-light");', new, flags=re.S)
            new = new.replace("if (ln < (1.5f + plp->ar))",
                              "if (!recvx_actor_player_invincible() && ln > 0.0f && ln < (1.5f + plp->ar))")
            new = new.replace("exp0 = (char*)temp->exp0;", "(void)recvx_actor_alexia_manager(op);")
            new = new.replace("((int*)&exp0[4])[temp->ct0] = (int)op;", "recvx_actor_alexia_enqueue(temp,op);")
        if suffix == "Fire3":
            new = new.replace("bhEff_SetBaseColor(op, -1);", "bhEff_SetBaseColor(op, 0xffffffffu);")
        if suffix == "FireSpark":
            new = new.replace("col[(int)(3.0f * (-recvx_actor_source_rand() / -2.1474836E9f))]",
                              "col[recvx_actor_spider_index((int)(3.0f * (-recvx_actor_source_rand() / -2.1474836E9f)),3)]")
        if suffix in ("Fire", "Fire2", "Fire3"):
            limit = {"Fire": "(op->mtn_no==0 ? 9 : 8)", "Fire2": "10", "Fire3": "20"}[suffix]
            new = new.replace("    uvp = &uvtble", f"""    if (op->mtn_no >= sizeof(uvtble)/sizeof(*uvtble) || op->frm_no<0 || op->frm_no>={limit})
        recvx_actor_source_invalid("alexia.fire-uv");
    uvp = &uvtble""")
        record(name, old, new)
        receipts[-1].update(source_file=path+"effsub2.c", owner="source effect claim, active frame queue, original player",
                            caller="bhEne12 / room effect -> Effect")
    parts.append("#undef cam\n#undef PEXP0_F")

    # The PS2 float alias at O_WRK.px stores the bit pattern 16 in P_WRK.num.
    old = function(source(path + "effsub6.c"), "bhEff143")
    new = old.replace("rand()", "recvx_actor_source_rand()")
    new = new.replace("bhSetExtraEffectWork()", "AllocOworkOne()")
    new = new.replace("owp->px = 2.2e-44f;", "((P_WRK*)owp)->num = 16;")
    new = new.replace("op->func = (void*)bhEff143_sub;", "/* Draw the reserved particles from ef_fnc. */")
    new = new.replace("pp = (P_WRK*)op->exp0;", "pp = recvx_actor_worm_particle_work(op);")
    new = new.replace("op->ct2 << 24", "(unsigned)op->ct2 << 24")
    new = new.replace("sys->ef_tn[4] + ", "/* selector 4, local animation */ ")
    new = new.replace("col[(int)(3.0f * (-recvx_actor_source_rand() / -2.1474836E9f))]",
                      "col[recvx_actor_spider_index((int)(3.0f * (-recvx_actor_source_rand() / -2.1474836E9f)),3)]")
    if "owp->px" in new or "bhEff143_sub" in new or new.count("recvx_actor_worm_particle_work") != 2:
        raise ValueError("bhEff143 adapter drift")
    record("bhEff143", old, new)
    receipts[-1].update(source_file=path+"effsub6.c", owner="room effect O_WRK / reserved P_WRK",
                        caller="bhEffModeSet -> Effect -> bhEff143")

    # Scripted attached flames share selector 80 and the E12 spark child.
    old = function(source(path + "effsub6.c"), "bhEff149")
    new = old.replace("rand()", "recvx_actor_source_rand()")
    new = new.replace("op->func = (void*)bhEff_Draw3DSprite;",
                      "/* Project ef_fnc via the room sprite pass. */")
    new = new.replace("op->ct3 << 24", "(unsigned)op->ct3 << 24")
    new = new.replace("    uvp = &uvtble[op->frm_no];",
                      '    if (op->frm_no < 0 || op->frm_no >= 9) recvx_actor_source_invalid("effect149.uv");\n'
                      '    uvp = &uvtble[op->frm_no];')
    if "effect149.uv" not in new or "bhEff_Draw3DSprite" in new:
        raise ValueError("bhEff149 adapter drift")
    record("bhEff149", old, new)
    receipts[-1].update(source_file=path+"effsub6.c", owner="room effect O_WRK / ef_fnc",
                        caller="bhEffModeSet -> Effect -> bhEff149 -> bhEff_E12_FireSpark")
