"""Pinned PS2 Gulp Worm/children; PS2 pointer slots use native sidecars."""
from actor_diff import actor_opcodes
import re
from make_pad_source import source
from make_title_state import extract


def append_gulp_worm(parts, layouts, record, receipts):
    for filename, names in (("types.h", ("BLOOD_TBL", "DMG_REACT")),
                            ("zonzon1.h", ("P_WORK",)),
                            ("en02.h", ("EN02_WE_WORK", "EN02_SANDEFFECTTBL_WORK")),
                            ("effsub6.h", ("P_WRK",))):
        header = source("include/ps2/veronica/prog/" + filename)
        for name in names:
            decl = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", header, re.S)[0]
            layouts.append(re.sub(r"//[^\n]*", "", decl))
    parts.append("#define FALSE 0\nunsigned char bhEne_AttackHitCheck(BH_PWORK *,NJS_POINT3 *,float);\nvoid bhEff_SetAlign(O_WRK *,unsigned);")
    for name,filename in (("bhEff_SetAlign","effsub2.c"),("bhEne_AttackHitCheck","zonzon1.c")):
        old=extract(source("src/ps2/veronica/prog/"+filename),name)
        new=old
        if name=="bhEne_AttackHitCheck":
            new=new.replace("vec.x = pos->x", '(void)recvx_actor_model_joint_matrix(pl->mlwP,i);\n            vec.x = pos->x')
        record(name,old,new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/"+filename,complete=True,caller="Gulp Worm original attack/dust",owner="same live player model / O_WRK")
    parts.append("_Static_assert(sizeof(P_WRK)<=sizeof(O_WRK),\"worm particle workspace\");")
    for filename, entry in (("en02.c", "bhEne02"), ("en02sub.c", "bhEne02sub")):
        text = source("src/ps2/veronica/prog/" + filename)
        names = re.findall(r"^(?:void|int|float) (bhEne02\w*)\([^;\n]*\)\s*\{", text, re.M)
        prefix = text[text.index("typedef void (*"):text.index("// 100% matching!\nvoid " + entry + "(")]
        symbols = re.findall(r"^typedef void \(\*(\w+)\)", prefix, re.M)
        symbols += re.findall(r"^(?:static |const )*\w+ (\w+)(?:\[|\s*=)", prefix, re.M)
        def rename(body):
            for symbol in symbols:
                body = re.sub(r"\b" + symbol + r"\b", "recvx_" + filename[:-2] + "_" + symbol, body)
            return body
        empty = ("bhEne02_Nage", "bhEne02_DG00", "bhEne02sub_MV00")
        for name in names:
            proto = extract(text, name).split("{", 1)[0].strip()
            if name in empty:
                proto = proto.replace("()", "(BH_PWORK *epw)")
            if name in ("bhEne02", "bhEne02sub"):
                proto = proto.replace(name + "(", "recvx_raw_" + name + "(")
            parts.append(proto + ";")
        # Function tables use guarded host entry points for controller identities.
        parts.append(rename(prefix))
        parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float*)(epw->exp0+(o)))")
        for name in names:
            old = extract(text, name)
            new = rename(old)
            if name in empty:
                new = new.replace("()", "(BH_PWORK *epw)").replace("{", "{\n    (void)epw;", 1)
            if name in ("bhEne02", "bhEne02sub"):
                new = new.replace(name + "(", "recvx_raw_" + name + "(", 1)
            new = new.replace("ChechPlayEnemySe(", "recvx_actor_enemy_sound_check(")
            new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
            new = new.replace("rand()", "recvx_actor_source_rand()")
            new = new.replace("bhEne_CallocWork(144, 8)", "recvx_actor_worm_allocate(epw)")
            # Both source spellings denote the same four-byte PS2 slots.
            new = re.sub(r"\*\(BH_PWORK\*\*\)\(epw->exp0 \+ (40|44)\)",
                         lambda m: "(*recvx_actor_worm_child(epw," + str((int(m[1])-40)//4) + "))", new)
            new = re.sub(r"\*\(BH_PWORK\*\*\)\(\(epw->exp0 \+ 48\) \+ \(i \* 4\)\)",
                         "(*recvx_actor_worm_child(epw,2+i))", new)
            new = re.sub(r"\*\(BH_PWORK\*\*\)&epw->exp0\[(40|44)\]",
                         lambda m: "(*recvx_actor_worm_child(epw," + str((int(m[1])-40)//4) + "))", new)
            new = re.sub(r"\*\(ATR_WORK\*\*\)(?:\(epw->exp0 \+ (116|124)\)|&epw->exp0\[(116|124)\])",
                         lambda m: "(*recvx_actor_worm_collision(epw," + (m[1] or m[2]) + "))", new)
            new = new.replace("EXP0_I(116) = 0;", "*recvx_actor_worm_collision(epw,116)=NULL;")
            new = new.replace("bhSetEnemy(&recvx_en02_child, rom->ene_n)", "recvx_actor_worm_spawn(epw,&recvx_en02_child)")
            new = new.replace("&sys->mwalp[sys->mwal_n]", "recvx_actor_worm_wall_slot()")
            new = new.replace("cam.ofx", "(*recvx_actor_worm_camera_axis(0))").replace("cam.ofy", "(*recvx_actor_worm_camera_axis(1))").replace("cam.ofz", "(*recvx_actor_worm_camera_axis(2))")
            new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1;plp->mode1=plp->mode2=plp->mode3=0;")
            new = new.replace("bhEne_AddNullTransDir(plp, plp->ayp, trans[sys->ply_id][0]);", "recvx_actor_worm_trans(plp,plp->ayp,trans[sys->ply_id][0],20);")
            new = new.replace("bhEne_AddNullTransDir(plp, plp->ayp, trans[sys->ply_id][1]);", "recvx_actor_worm_trans(plp,plp->ayp,trans[sys->ply_id][1],20);")
            new = new.replace("bhEne_AddNullTrans(plp, trans[sys->ply_id][2]);", "recvx_actor_worm_trans(plp,plp->ay,trans[sys->ply_id][2],sys->ply_id?50:51);")
            if name == "bhEne02_DD00":
                if new.count("bhCheckWall(&dmy_ene);") != 1:
                    raise ValueError("worm death stack wall-query drift")
                new = new.replace("bhCheckWall(&dmy_ene);", "recvx_actor_worm_wall_query(epw,&dmy_ene);")
            if name == "bhEne02_PlayerControl":
                new = new.replace("if (plp->mode0 == 4)", 'if(sys->ply_id<0 || sys->ply_id>=3)recvx_actor_source_invalid("worm.player-index");\n\tif (plp->mode0 == 4)')
                new = new.replace("sys->ply_id", "grab_profile").replace("if(grab_profile<0", "const int grab_profile=recvx_actor_grab_profile(sys->ply_id);\n\tif(grab_profile<0")
            if name == "bhEne02_HitMark":
                new = new.replace("blp =", 'if(epw->djnt_no<0 || epw->djnt_no>=24 || epw->wpnr_no<0 || epw->wpnr_no>=21)recvx_actor_source_invalid("worm.hitmark-index");\n    blp =', 1)
            if name == "bhEne02_SetSandParticle":
                new = new.replace("sys->ef.id = 254;", 'if(type<0 || type>=6)recvx_actor_source_invalid("worm.particle-type");\n\tsys->ef.id = 254;')
            if name == "bhEne02_SetSandEffectEV":
                new = new.replace("bhEne02_SetSandEffectMain(", 'recvx_actor_worm_event_slot(eno);\n\tbhEne02_SetSandEffectMain(', 1)
            if name == "bhEne02_SetSandEffectMain":
                # SLUS_201.84 case8 keeps caller s3; the Event chain leaves
                # the outer saved zero intact (original-sand/case8 evidence).
                # Other call routes still require their own register witness.
                new = new.replace("int ang;", "int ang = 0;")
                start=new.index("    case 8:");end=new.index("    case 9:",start)
                case8=new[start:end].replace("            bhEne02_SetSandSpr", "            ang=recvx_actor_worm_sand_event_angle();\n            bhEne02_SetSandSpr")
                new=new[:start]+case8+new[end:]
            if filename == "en02sub.c":
                new = new.replace("bhEne_GetShapeCnt(Open, epw->ct0)", "recvx_actor_worm_shape(recvx_en02sub_Open,4,epw->ct0)")
                new = new.replace("bhEne_GetShapeCnt(Close, epw->ct0)", "recvx_actor_worm_shape(recvx_en02sub_Close,3,epw->ct0)")
                # rename already happened above.
                new = new.replace("bhEne_GetShapeCnt(recvx_en02sub_Open, epw->ct0)", "recvx_actor_worm_shape(recvx_en02sub_Open,4,epw->ct0)")
                new = new.replace("bhEne_GetShapeCnt(recvx_en02sub_Close, epw->ct0)", "recvx_actor_worm_shape(recvx_en02sub_Close,3,epw->ct0)")
            for table, field, bound in (("bhEne02_Mode0", "mode0", 6), ("bhEne02_MoveMode2", "mode2", 6), ("bhEne02_DamageMode2", "mode2", 2), ("bhEne02_DeadMode2", "mode2", 2), ("bhEne02sub_Mode0", "mode0", 2), ("bhEne02sub_MoveMode2", "mode2", 5)):
                call = rename(table) + "[epw->" + field + "](epw);"
                new = new.replace(call, 'if(epw->' + field + '>=' + str(bound) + ')recvx_actor_source_invalid("worm.dispatch-index");\n    ' + call)
            new = record(name, old, new)
            spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d, source=old[a:b], generated=new[c:d])
                     for tag, a, b, c, d in actor_opcodes(old, new) if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b=span["generated_start"],span["generated_end"]
                assert inverse[a:b]==span["generated"]
                inverse=inverse[:a]+span["source"]+inverse[b:]
            assert inverse==old
            receipts[-1].update(complete=name not in empty and name!="bhEne02_SetSandEffectMain", source_file="src/ps2/veronica/prog/"+filename,
                inverse_matches_source=True, adaptation_spans=spans,
                classification="source-authored-empty-excluded" if name in empty else "production-source-adapted",
                caller="bhControlEnemy ID2 / original child ID31 and shared512", owner="live BH_PWORK; 144-byte scalar and generation-owned native references")
        parts.append("#undef EXP0_I\n#undef EXP0_F")
    parts.append("void bhEne02_SetSandEffect(BH_PWORK *,NJS_POINT3 *,int);")
    old = extract(source("src/ps2/veronica/prog/event.c"), "bhEffectSandSet")
    new = old.replace("bhEffectSandSet()", "recvx_raw_bhEffectSandSet(void)")
    record("bhEffectSandSet", old, new)
    receipts[-1].update(source_file="src/ps2/veronica/prog/event.c", complete=True,
        caller="bhScenarioJmpT opcode0x98", owner="room enemy record to live pool position; shared512 effect/RNG owner")
    old = extract(source("src/ps2/veronica/prog/event.c"), "bhMotionPosSetEnePly")
    new = old.replace("bhMotionPosSetEnePly()", "recvx_raw_bhMotionPosSetEnePly(void)")
    new = new.replace("e_workp->mlwP->owP->mtx[12]", "(*recvx_actor_model_joint_matrix(e_workp->mlwP,0))[12]")
    new = new.replace("e_workp->mlwP->owP->mtx[14]", "(*recvx_actor_model_joint_matrix(e_workp->mlwP,0))[14]")
    new = new.replace("((float*)plp->exp0)[18]", "recvx_actor_worm_player_expansion()->spx")
    new = new.replace("((float*)plp->exp0)[20]", "recvx_actor_worm_player_expansion()->spz")
    for node in range(5):
        new = new.replace(f"e_workp->mdl->objP[{node}].ang[1]", f"recvx_actor_model_object(e_workp->mdl,{node})->ang[1]")
    new = new.replace("plp->mdl->objP->ang[1]", "recvx_actor_model_object(plp->mdl,0)->ang[1]")
    new = new.replace("ay = e_workp", "ay = e_workp")
    record("bhMotionPosSetEnePly", old, new)
    receipts[-1].update(source_file="src/ps2/veronica/prog/event.c", complete=True,
        caller="bhScenarioJmpT opcode0x7d", owner="live player EXP0/root/model and generation-checked enemy work")
    parts.append("""int recvx_worm_damage_tables(COMBWEP_WORK **w,size_t *wn,COMBJOINT_WORK **j,size_t *jn) {
        *w=recvx_en02_CombWepTbl;*wn=sizeof(recvx_en02_CombWepTbl)/sizeof(**w);
        *j=recvx_en02_CombJointTbl;*jn=sizeof(recvx_en02_CombJointTbl)/sizeof(**j);return 0;
    }""")
    for name in ("bhEff_E02_SandDust", "bhEff_E02_SandParticle"):
        old=extract(source("src/ps2/veronica/prog/effsub2.c"),name)
        new=old.replace("rand()","recvx_actor_source_rand()")
        new=new.replace("bhSetExtraEffectWork()", "AllocOworkOne()")
        new=new.replace("op->func = (void*)bhEff_E00_DrawParticlePly;", "op->func = NULL; /* ID254 checked native polygon consumer. */")
        if name.endswith("SandDust"):
            new=new.replace("uvp = &uvtble", 'if(op->mdlver>1 || op->type>2 || op->ct1<0 || op->ct1>=(int)(sizeof(BH_UVTAB0)/sizeof(*BH_UVTAB0)) + 4)recvx_actor_source_invalid("worm.dust-index");\n        uvp = &uvtble')
            new=new.replace("uvp = &uvtble[op->type + (op->mdlver * 3)][op->ct1];", 'static const int limits[6]={12,15,16,15,15,11};\n        if(op->ct1>=limits[op->type+op->mdlver*3])recvx_actor_source_invalid("worm.dust-frame");\n        uvp = &uvtble[op->type + (op->mdlver * 3)][op->ct1];')
        else:
            new=new.replace("switch (op->mode0)", 'if(op->type>2)recvx_actor_source_invalid("worm.particle-color");\n    switch (op->mode0)')
            new=new.replace("pp = (P_WRK*)op->exp0;", "pp = recvx_actor_worm_particle_work(op);")
        record(name,old,new)
        receipts[-1].update(source_file="src/ps2/veronica/prog/effsub2.c",complete=True,caller="shared512 ID253/254",owner="same O_WRK and reserved shared512 workspace")


    # The cemetery and cave use these room-table emitters in addition to the
    # worm's own sand actors. Share the same effect reservations and queues.
    cave_path = "src/ps2/veronica/prog/effsub0.c"
    cemetery_path = "src/ps2/veronica/prog/effsub5.c"
    header = source("include/ps2/veronica/prog/effsub5.h")
    uv = re.search(r"typedef struct EFF5UVWH\s*(\{[^}]*\}\s*EFF5UVWH);", header)[1]
    parts.append("typedef struct " + uv.replace("EFF5UVWH", "RecvxCemeteryUv") + ";")
    for path, names in (
        (cave_path, ("setentry", "effinit", "effset", "bhEff160", "bhEff161", "bhEff170", "bhEff171")),
        (cemetery_path, ("bhEff215", "bhEff216", "bhEff217")),
    ):
        for name in names:
            original = extract(source(path), name)
            adapted = re.sub(r"\b(setentry|effinit|effset)\b", r"recvx_cave_\1", original)
            if name in ("setentry", "effinit", "effset"):
                adapted = "static " + adapted
            if name == "effinit":
                adapted = adapted.replace("= -1U;", "= UINT32_MAX;")
            adapted = adapted.replace("sys->ef_pbkb[op->tex_id]", "recvx_actor_effect_palette_bank(op->tex_id)")
            adapted = adapted.replace("0xA1U, (unsigned short) op->type - 1", "161u, (unsigned short)(op->type - 1u)")
            adapted = adapted.replace("op->spd * op->ct1", "op->spd * (float)op->ct1")
            adapted = adapted.replace("op->flg &= ~0x1000000;", "op->flg &= ~0x1000000u;")
            adapted = adapted.replace("op->type = (op->type - 1) % 9;", "op->type = (unsigned short)((op->type - 1u) % 9u);")
            adapted = adapted.replace("pEffect->type = op->type - 6;", "pEffect->type = (unsigned short)(op->type - 6u);")
            adapted = adapted.replace("pEffect->flg = 1;", "pEffect->flg = 1u;")
            adapted = adapted.replace("EFF5UVWH", "RecvxCemeteryUv")
            adapted = adapted.replace("op->ani_ct = (op->type / 3) % 2;", "op->ani_ct = (int)((op->type / 3u) % 2u);")
            adapted = adapted.replace("op->ct0 = (unsigned short)op->type * 2;", "op->ct0 = (int)op->type * 2;")
            adapted = adapted.replace("op->spd = op->type / 500.0f;", "op->spd = (float)op->type / 500.0f;")
            adapted = adapted.replace("sys->ef_trs[sys->ef_trsn++] = op;",
                'if (sys->ef_trsn >= 512u) recvx_actor_source_require("cave.dust.transparent-queue");\n'
                '        sys->ef_trs[sys->ef_trsn++] = op;')
            if name == "bhEff217":
                adapted = adapted.replace("bhSetExtraEffectWork()", "AllocOworkOne()")
                adapted = adapted.replace("pp = (P_WRK*)op->exp0;", "pp = recvx_actor_worm_particle_work(op);")
                adapted = adapted.replace("(-rand() / -2.1474836E9f)",
                    "((float)recvx_actor_source_rand() / 2147483648.0f)")
                for axis in ("y", "x"):
                    old = (f"njRotate{axis.upper()}(NULL, (op->a{axis} + (((short)"
                           "(fAngleDev * ((float)recvx_actor_source_rand() / 2147483648.0f)))))"
                           " - (fAngleDev / 2.0f));")
                    new = (f"const int spread_{axis} = (short)(int)(fAngleDev * "
                           "((float)recvx_actor_source_rand() / 2147483648.0f));\n"
                           f"            njRotate{axis.upper()}(NULL, "
                           f"(int)((float)(op->a{axis} + spread_{axis}) - (fAngleDev / 2.0f)));")
                    if adapted.count(old) != 1:
                        raise ValueError("Cemetery particle angle source drift: " + axis)
                    adapted = adapted.replace(old, new, 1)
                adapted = adapted.replace(
                    "op->ct0 = 10.0f + (10.0f * ((float)recvx_actor_source_rand() / 2147483648.0f));",
                    "op->ct0 = (int)(10.0f + (10.0f * ((float)recvx_actor_source_rand() / 2147483648.0f)));")
                adapted = adapted.replace("op->func = (void*)bhEff_E00_DrawParticlePly;",
                    "op->func = NULL; /* Shared source polygon presenter. */")
            adapted = re.sub(r"[ \t]+(?=\n)", "", adapted)
            record("room-dust/" + name, original, adapted)
            receipts[-1].update(source_file=path, complete=True,
                classification="complete-source-production-wired",
                caller=("RM7230/1 room effect ID160/170 -> bhControlEffect" if path == cave_path else
                    "bhEff215 -> bhControlEffect; no RM7220/1 mode1..6 caller" if name == "bhEff216" else
                    "RM7220/1 effect record mode7 -> bhControlEffect"),
                owner="Live room effect slots, shared512 reservations and original sprite/polygon queues")
