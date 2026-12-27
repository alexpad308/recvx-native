"""PS2 enemy 17 with linked arms, axe tracks and impact effects."""
import re
from make_pad_source import function, source


def append_steve(parts, record, receipts):
    path = "src/ps2/veronica/prog/"
    inc = "include/ps2/veronica/prog/"
    actor, arms, effects, math = (source(path+n+".c") for n in ("en17", "en17sub", "effsub4", "ps2_NaMath"))
    header = source(inc+"en17.h")
    parts.append(header[header.index("typedef struct ATB_WORK"):header.index("void bhEne17_DmmyBrain")])
    parts.append("""typedef struct { int keys; int *iparam; float *fparam; } RecvxSteveSpline;
#define EXP0_C(o) (*(signed char *)(epw->exp0+(o)))
#define EXP0_UC(o) (*(unsigned char *)(epw->exp0+(o)))
#define EXP0_I(o) (*(int *)(epw->exp0+(o)))
#define EXP0_F(o) (*(float *)(epw->exp0+(o)))
""")
    def emit(name, old, new, unit):
        record(name, old, new)
        receipts[-1].update(source_file=path+unit+".c", caller="bhControlEnemy -> bhEne17 / linked arms / Effect",
                            owner="room actor slot and generation, shared motion, collision and effect pool")

    for name in ("njFactorial", "njBezierSpline"):
        old = re.search(r"^(?:unsigned int|void)\s+"+name+r"\(.*?^}", math, re.S|re.M)[0]
        new = "static "+old.replace("Float", "float").replace("NJS_SPLINE", "RecvxSteveSpline")
        emit(name, old, new, "ps2_NaMath")

    for name in ("bhEff_SetPtcl1", "bhEff_SetPtcl", "bhEff_SetPtcl2", "bhEff_SetPtcl2V",
                 "bhEff_Sub365", "bhEff_Sub366", "bhEff_Sub369"):
        old = re.search(r"^void "+name+r"\(.*?^}", effects, re.S|re.M)[0]
        new = ("static " if "SetPtcl" in name else "")+old
        new = new.replace("bhEff_AllocOwork();", 'AllocOworkOne();\n        if (!effect) { eff[eff_no].flg=0; return; }')
        new = new.replace("op->txp[0] = epw->mlwP->texP;", "op->txp[0] = epw->mlwP->texP;\n        recvx_actor_effect_texture_actor(eff_no,epw);")
        new = re.sub(r"op->func = \(void\*\)bhEff_\w+;", "/* Source queue projected by ID. */", new)
        new = new.replace("njUnitTransPortion(NULL);", """{
            NJS_MATRIX rotation;
            njGetMatrix(&rotation);
            rotation[12]=rotation[13]=rotation[14]=0.0f;
            njSetMatrix(NULL,&rotation);
        }""")
        new = new.replace("sys->ef_fnc[sys->ef_fncn] = op;", """if (sys->ef_fncn>=512u) recvx_actor_source_require("steve.particle-queue");
        sys->ef_fnc[sys->ef_fncn] = op;""")
        if name == "bhEff_Sub366":
            new = new.replace(".col = -0xC0;", ".col = 0xffffff40u;")
        emit(name, old, new.replace("rand()", "recvx_actor_source_rand()"), "effsub4")

    bodies = []
    for text, unit in ((actor,"en17"), (arms,"en17sub")):
        for name in re.findall(r"^(?:BH_PWORK\*|void|int) (bhEne17\w*)\(", text, re.M):
            if name == "bhEne17_SetLinkWork":
                old = re.search(r"^BH_PWORK\* bhEne17_SetLinkWork\(.*?^}", text, re.S|re.M)[0]
            else:
                old = function(text, name)
            new = ("" if name == "bhEne17" else "static ")+old
            if name in ("bhEne17_DmgChk", "bhEne17_CameraControl"):
                new = new.replace("static int ", "static void ", 1)
            if name in ("bhEne17_DmmyBrain","bhEne17_InitType00","bhEne17_Die","bhEne17_Nage",
                        "bhEne17LArm_Move","bhEne17RArm_Move"):
                if not re.search(r"\{\s*\}$", old):
                    raise ValueError(name)
                new = "static void "+name+"(BH_PWORK* epw) { (void)epw; }"
            if name in ("bhEne17","bhEne17LArm","bhEne17RArm"):
                new = new.replace("{", "{\n    recvx_actor_steve_validate(epw);", 1)
            if name == "bhEne17":
                new = new.replace("    bhEne17_MainLoop(epw);", """    bhEne17_MainLoop(epw);
    (void)recvx_actor_steve_work(epw);""")
                new = new.replace("owk = &((O_WRK*)epw->exp2)->mlwP->owP[1];",
                                  "owk = &recvx_actor_steve_left(epw)->mlwP->owP[1];")
            if name == "bhEne17_CalcEnemy":
                # The last pitched pose survives InitModelSet hiding EN17.
                # Publish a usable height before that handoff, even when
                # the next dispatch already belongs to the escape scene.
                model = "    bhCalcModel(epw);"
                if new.count(model) != 1:
                    raise ValueError("Steve body model drift")
                new = new.replace(model, model + "\n    recvx_steve_settle_body(epw);")
                anchor = "epw->watr.r = 4.0f;"
                if new.count(anchor) != 1:
                    raise ValueError("Steve body capsule drift")
                new = new.replace(anchor, anchor + """
    const RecvxActorChildExpansion *pose = recvx_actor_steve_work(epw);
    if (isfinite(epw->ah) && epw->ah < epw->watr.r &&
        (pose->defeat_tick || pose->down_ticks || epw->ah < 0.0f))
        epw->cah = epw->ah = epw->watr.r;""")
            if name == "bhEne17_MainLoop":
                new = new.replace("    bhEne17_DmgChk(epw);", """    if (recvx_steve_control(epw)) {
        bhEne17_SetMtn(epw);
        return;
    }
    bhEne17_DmgChk(epw);
    if (recvx_steve_fall(epw)) {
        bhEne17_SetMtn(epw);
        return;
    }""")
            if name == "bhEne17_PlayerDGCheck":
                new = new.replace("{", "{\n    if (recvx_steve_follow_contact(epw)) return 1;", 1)
                new = new.replace("pl->djnt_no = 2;", "int prior_hp = pl->hp;\n            pl->djnt_no = 2;")
                new = new.replace("bhEne_SetBlood2(pl, 2U,  &ps, 0);",
                                  "bhEne_SetBlood2(pl, 2U,  &ps, 0);\n            recvx_steve_lethal(epw, prior_hp);")
                if new.count("prior_hp") != 2:
                    raise ValueError("Steve lethal contact drift")
            if name == "bhEne17_SetMtn":
                new = new.replace("armp = (BH_PWORK*)epw->exp2;", "armp = recvx_actor_steve_left(epw);")
            new = new.replace("bhEne_CallocWork(0x54, 8)", "recvx_actor_child_allocate(epw,84,8)")
            new = new.replace("bhEne_CallocWork(0x270, 8)", "(unsigned char *)recvx_actor_steve_work(epw)->axe")
            new = new.replace("*(ATR_WORK**)((char*)ewp->exp0 + 64)", "recvx_actor_steve_work(ewp)->collision")
            new = new.replace("npSetMemoryL((unsigned int*)&lnk_tbl, 9, 0);", "memset(&lnk_tbl,0,sizeof(lnk_tbl));")
            new = new.replace("epp->lkwkp = (unsigned char*)epw;", "recvx_actor_steve_link(epw,epp,mdl_no);\n    epp->lkwkp = (unsigned char*)epw;")
            new = new.replace("owk->mtx);", "&owk->mtx);") if name == "bhEne17" else new
            new = new.replace("epw->mnwP[epw->mtn_no].frm_num", "(int)recvx_actor_spider_motion(epw,(int)epw->mtn_no)->frm_num")
            new = new.replace("wp_tbl = &wp_tbl[epw->comb_wep];", """if ((unsigned)epw->comb_wep>=22u || (unsigned)epw->wpnr_no>=22u)
            recvx_actor_source_invalid("steve.weapon");
        wp_tbl = &wp_tbl[epw->comb_wep];""")
            new = new.replace("wp_tbl += epw->wpnr_no;", """if ((unsigned)epw->wpnr_no>=22u) recvx_actor_source_invalid("steve.reaction");
    wp_tbl += epw->wpnr_no;""")
            new = new.replace("pos_p = mtn_pos[pl->mtn_no - 20];", """if (pl->mtn_no<20 || pl->mtn_no>23 || pl->frm_no<0 ||
            pl->frm_no/65536 >= (pl->mtn_no<22 ? 20 : 51)) recvx_actor_source_invalid("steve.reaction-frame");
        pos_p = mtn_pos[pl->mtn_no - 20];""")
            new = re.sub(r"\*\((?:unsigned )?int\*\)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;", new)
            if name == "bhEne17_PlayerDGCheck":
                new = new.replace("// no return", "return 0;")
            if name == "bhEne17_AfterimageAxEffect":
                new = re.sub(r"if \(eno == -1\) \{.*?\n    \}", "if (eno<0) return;", new, flags=re.S)
                new = new.replace("eff[eno].txp[0] = eff[eno].mlwP->texP;", "recvx_actor_adult_albinoid_texture(eno,epw);")
                new = new.replace("asinf(-mtx[0][2])", "asinf(fmaxf(-1.0f,fminf(1.0f,-mtx[0][2])))")
            new = new.replace("RequestEnemySe(sys->enow,", "bhEne_CallSE(epw,")
            new = new.replace("&(rom->lgtp[2])", "recvx_actor_adult_albinoid_light(epw)")
            new = new.replace("NJS_SPLINE", "RecvxSteveSpline")
            new = new.replace("njRandom()", "((float)rand()/2147483648.0f)").replace("rand()", "recvx_actor_source_rand()")
            new = new.replace("CombWepTbl", "steve_CombWepTbl").replace("CombJointTbl", "steve_CombJointTbl")
            for i, axis in enumerate("xyz"):
                new = new.replace("cam.of"+axis, "(*recvx_actor_worm_camera_axis("+str(i)+"))")
            bodies.append((name,old,new,unit))
    parts.append("\n".join(new.split("{")[0].strip()+";" for _,_,new,_ in bodies))
    tables = actor[actor.index("char En17_SdwTab"):actor.index("void bhEne17_DmmyBrain(")]
    tables = tables.replace("CombWepTbl","steve_CombWepTbl").replace("CombJointTbl","steve_CombJointTbl")
    # Only the two-field SE_WORK pairs have unsigned no. Keep signed frames
    # and the three-field FMTN_WORK sentinels in this same table unchanged.
    start = tables.index("MTBL_WRK en17_mtn_tbl[10]")
    end = tables.index("};", start)
    motion, count = re.subn(r"(\{\s*)-1(?=,\s*0\s*\})", r"\g<1>0xffffffffu", tables[start:end])
    if count != 35:
        raise ValueError("Unexpected en17_mtn_tbl SE_WORK sentinels")
    tables = tables[:start] + motion + tables[end:]
    tables = tables.replace("const char en17_tree", "char en17_tree").replace("255 }","-1 }")
    parts.append(re.sub(r"^(?!static |/\*)(?=[a-zA-Z_]+\s+(?:\w|\(\*))","static ",tables,flags=re.M))
    parts.append(arms[arms.index("typedef void"):arms.index("void bhEne17LArm(")])
    parts.append("""static int recvx_steve_remap(const void *table,const char **bytes,size_t *size)
{
    if(table!=en17_flipTree)return -1;
    *bytes=en17_flipTree;*size=sizeof(en17_flipTree);return 0;
}
static int recvx_steve_damage_tables(COMBWEP_WORK **w,size_t *wc,COMBJOINT_WORK **j,size_t *jc)
{
    *w=steve_CombWepTbl;*wc=21;*j=steve_CombJointTbl;*jc=24;return 0;
}""")
    for args in bodies:
        emit(*args)
    parts.append("#undef EXP0_I\n#undef EXP0_UC\n#undef EXP0_C\n#undef EXP0_F")
