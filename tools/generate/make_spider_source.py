"""Pinned ID3/31/24 family, appended by the existing actor generator.

Only text extraction/adaptation runs here. Pointer slots and physical motion
operands use the same source work and checked native facades, never a C parser.
"""
from actor_diff import actor_opcodes
import hashlib
import re
from make_pad_source import source
from make_title_state import extract


def append_spider(parts, layouts, record, receipts):
    files = {name: source("src/ps2/veronica/prog/" + name)
             for name in ("en03.c", "en03sub.c", "en24.c", "zonzon1.c", "effsub2.c")}
    expected = {"en03.c": "e153d45e03db562cb385ba91821d182415f8361dcdac9b884af230b1a4a6f335",
                "en03sub.c": "b5fd89832b0daeb494af6bdaab360d8e72e830b98dffbc68954a76ed6d4418eb",
                "en24.c": "075c8a27cf78a8b6e86f221b717fb40886b292bd9d04c56598db408c2befc1fd"}
    # source() normalizes CRLF; manifests separately authenticate raw inputs.
    for filename, digest in expected.items():
        raw = files[filename].encode()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError("Spider normalized source drift: " + filename)
    existing = {row["function"] for row in receipts}
    empty = {"bhEne03_MV12", "bhEne03_MV13", "bhEne03_DG00", "bhEne03_DG05",
             "bhEne03_CheckClimbWall", "bhEne03_CheckClimbDownWall", "bhEne03_AvoidWall",
             "bhEne03s_Dummy", "bhEne24_MV00", "bhEne24_Nage", "bhEne24_Damage",
             "bhEne24_Die", "bhEne24_Dummy"}
    groups = []
    for filename in ("en03.c", "en03sub.c", "en24.c"):
        text = files[filename]
        names = re.findall(r"^(?:void|int|float|ATR_WORK\*)\s+(bhEne(?:03|24)\w*)\([^;\n]*\)\s*\{", text, re.M)
        names = [name for name in names if name not in existing and name != "bhEne03_GetWallDir"]
        first = min(text.index(extract(text, name)) for name in names)
        prefix_start = text.index("NJS_POINT3 spm_016") if filename == "en03.c" else (
            text.index("void (*bhEne03s_Mode0") if filename == "en03sub.c" else text.index("static float DeadRate"))
        prefix = text[prefix_start:first]
        prefix = re.sub(r"STRIPPED_DOUBLE_CODE\(\);[^\n]*", "", prefix)
        # Private original tables/dispatch typedefs share one generated TU.
        symbols = re.findall(r"^(?:static )?(?:const )?\w+\s+(\w+)(?:\[[^;=]*\])?\s*=", prefix, re.M)
        symbols += re.findall(r"^typedef void \(\*(\w+)\)", prefix, re.M)
        def rename(body, symbols=symbols, filename=filename):
            for symbol in symbols:
                body = re.sub(r"\b" + symbol + r"\b", "recvx_" + filename[:-2] + "_" + symbol, body)
            return body
        groups.append((filename, names, rename))
        for name in names:
            proto = extract(text, name).split("{", 1)[0].strip()
            if name in empty:
                args = "BH_PWORK *epw, int direction" if name == "bhEne03_AvoidWall" else "BH_PWORK *epw"
                proto = re.sub(r"\((?:void)?\)", "(" + args + ")", proto)
            if name in ("bhEne03", "bhEne03s", "bhEne24"):
                proto = proto.replace(name + "(", "recvx_raw_" + name + "(")
            parts.append(proto + ";")
        # The callback tables name checked facades, not unchecked raw dispatch.
        parts.append(rename(prefix))
    parts.append(r'''
#define EXP0_C(o) (*(signed char*)recvx_actor_spider_bytes(epw,(o),1))
#define EXP0_UC(o) (*(unsigned char*)recvx_actor_spider_bytes(epw,(o),1))
#define EXP0_US(o) (*(unsigned short*)recvx_actor_spider_bytes(epw,(o),2))
#define EXP0_I(o) (*(int*)recvx_actor_spider_bytes(epw,(o),4))
#define EXP0_F(o) (*(float*)recvx_actor_spider_bytes(epw,(o),4))
#define EPW_EXP1_I(o) (*recvx_actor_spider_shared(epw,(o)))
#define EXP0_BYTE(i,o) (*recvx_actor_spider_child_mode(epw,(i),(o)))
#define EXP0_INT(i,o) (*recvx_actor_spider_child_counter(epw,(i),(o)))
#define EXP0_P3_X(i) EXP0_F((i)*12+0x28)
#define EXP0_P3_Y(i) EXP0_F((i)*12+0x2c)
#define EXP0_P3_Z(i) EXP0_F((i)*12+0x30)
#define EXP0_ANG(i) EXP0_I((i)*4+0x40)
#define njRotate(m,v,a) recvx_actor_spider_rotate(m,v,a)
#define njArcSin(v) recvx_actor_spider_asin(v)
''')
    parts.append(r'''
ATR_WORK *bhEne_CheckEventAtr(int,float,float,int,int,int);
int bhEne_CheckDirTarget(BH_PWORK *,float,float,int);
void bhEne_EraseArrow(BH_PWORK *,int);
void bhEne_SetMinceEffect2(BH_PWORK *,int,float,int);
void bhEne_CheckEnemiesBall(BH_PWORK *);
unsigned char bhEne_AttackHitCheck(BH_PWORK *,NJS_POINT3 *,float);
int recvx_giant_spider_tree_byte(const char *p,int *value);
static int recvx_spider_tree_read(const char *p) {
    const uintptr_t at=(uintptr_t)p,base=(uintptr_t)recvx_en03_spider_tree;
    if(at<base || at-base>=sizeof(recvx_en03_spider_tree)) {
        int value;
        if(recvx_giant_spider_tree_byte(p,&value))return value;
        recvx_actor_source_require("spider.parts.tree-owner");
    }
    return *(const signed char *)p;
}
static NJS_VECTOR *recvx_spider_null_translation(NJS_VECTOR *table,int frame) {
    size_t count=0;
#define RECVX_SPIDER_TRANS(t) if(table==t)count=sizeof(t)/sizeof(*t)
    RECVX_SPIDER_TRANS(recvx_en03_spm_016);
    RECVX_SPIDER_TRANS(recvx_en03_spm_023);
    RECVX_SPIDER_TRANS(recvx_en03_spm_026);
    RECVX_SPIDER_TRANS(recvx_en03_spm_028);
    RECVX_SPIDER_TRANS(recvx_en03_spm_029);
    RECVX_SPIDER_TRANS(recvx_en03_spmh_026);
    RECVX_SPIDER_TRANS(recvx_en03_spmh_013);
    RECVX_SPIDER_TRANS(recvx_en03_spmh_015);
#undef RECVX_SPIDER_TRANS
    if(frame<0 || (size_t)frame>=count)recvx_actor_source_require("spider.null-translation.frame");
    return &table[frame];
}
int recvx_spider_motion_remap(const void *table,const char **bytes,size_t *size) {
    if(table!=recvx_en03_flip_tree)return -2;
    *bytes=recvx_en03_flip_tree;*size=sizeof(recvx_en03_flip_tree);return 0;
}
int recvx_spider_damage_tables(COMBWEP_WORK **weapons,size_t *weapon_count,
    COMBJOINT_WORK **joints,size_t *joint_count) {
    *weapons=recvx_en03_CombWepTbl;*weapon_count=sizeof(recvx_en03_CombWepTbl)/sizeof(**weapons);
    *joints=recvx_en03_CombJointTbl;*joint_count=sizeof(recvx_en03_CombJointTbl)/sizeof(**joints);return 0;
}
''')
    for filename, names, rename in groups:
        for name in names:
            old = extract(files[filename], name)
            new = rename(old)
            if name in empty:
                args = "BH_PWORK *epw, int direction" if name == "bhEne03_AvoidWall" else "BH_PWORK *epw"
                new = re.sub(r"\((?:void)?\)", "(" + args + ")", new, count=1)
                new = new.replace("{", "{\n    (void)epw;" + (" (void)direction;" if name == "bhEne03_AvoidWall" else ""), 1)
            if name in ("bhEne03", "bhEne03s", "bhEne24"):
                new = new.replace("void " + name + "(", "void recvx_raw_" + name + "(", 1)
            new = new.replace("bhEne_CallocWork(", "recvx_actor_spider_allocate(epw, ")
            new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
            if name == "bhEne03_Init":
                mask_call = "bhEne03_SetModelFlg(epw, -4, 0);"
                if new.count(mask_call) != 1: raise ValueError("Spider Init model mask drift")
                new = new.replace(mask_call, "bhEne03_SetModelFlg(epw, ~3u, 0u);")
            # PS2 four-byte pointer fields are native sidecars, never scalar aliases.
            for off in (96, 100):
                new = new.replace("*(ATR_WORK**)&EXP0_I(" + str(off) + ")", "(*recvx_actor_spider_collision(epw," + str(off) + "))")
                new = new.replace("(ATR_WORK*)EXP0_I(" + str(off) + ")", "(*recvx_actor_spider_collision(epw," + str(off) + "))")
                new = new.replace("EXP0_I(" + str(off) + ")", "(*recvx_actor_spider_collision(epw," + str(off) + "))")
            for operand in ("*(ATR_WORK **)(epw->exp0 + 0x60)", "*(ATR_WORK **)((char *)epw->exp0 + (0x60))"):
                new = new.replace(operand, "(*recvx_actor_spider_collision(epw,96))")
            new = new.replace("(BH_PWORK**)&EXP0_C(128)", "recvx_actor_spider_children(epw,0)")
            new = new.replace("(BH_PWORK**)&EXP0_C(168)", "recvx_actor_spider_children(epw,8)")
            for template in ("ene03_child", "ene24"):
                call = "*epw2 = bhSetEnemy(&recvx_en03_" + template + ", rom->ene_n);"
                if call in new:
                    new = new.replace(call, call + "\n            recvx_actor_spider_child_created(epw,epw2,*epw2);")
            if name == "bhEne03_Init":
                new = new.replace("epw->exp2 = (unsigned char*)ep_leader;", "epw->exp2 = (unsigned char*)ep_leader;\n                    recvx_actor_spider_leader_created(epw,ep_leader);")
                new = new.replace("epw->exp1 = ep->exp1;", "epw->exp1 = recvx_actor_spider_shared_borrow(ep);")
                new = new.replace("epw->exp2 = ep->exp2;", "epw->exp2 = (unsigned char*)recvx_actor_spider_leader(ep);")
                new = new.replace("epw->exp2 = (unsigned char*)recvx_actor_spider_leader(ep);", "epw->exp2 = (unsigned char*)recvx_actor_spider_leader(ep);\n                    recvx_actor_spider_leader_created(epw,(BH_PWORK*)epw->exp2);")
                new = new.replace("eff[sdw].id = 258;", "recvx_actor_spider_shadow_id(sdw);")
                new = new.replace("ep_leader->exp1 = epw->exp1;", "ep_leader->exp1 = epw->exp1;\n                    recvx_actor_spider_shared_bind(ep_leader);")
            new = new.replace("(*epw2)->", "recvx_actor_spider_child_pointer(epw,epw2)->")
            new = new.replace("(*epw2++)->", "recvx_actor_spider_child_pointer(epw,epw2++)->")
            # Keep original source model reads at their individual write/read points.
            new = new.replace("&epw->mlwP->owP[recvx_en03_BrokenParts[i]]", "recvx_actor_model_joint_work(epw->mlwP,recvx_en03_BrokenParts[i])")
            # A source member address still addresses the member after the
            # O_WORK pointer is checked. Preserve & and the member postfix;
            # the following whole-work rule handles direct &owP[n] callers.
            new = re.sub(r"&epw->mlwP->owP\[([^\[\]]+)\](?=\.)", r"&(*recvx_actor_model_joint_work(epw->mlwP,\1))", new)
            new = re.sub(r"&epw->mlwP->owP\[([^\[\]]+)\]", r"recvx_actor_model_joint_work(epw->mlwP,\1)", new)
            new = new.replace("epw->mlwP->owP->mtx", "recvx_actor_model_joint_work(epw->mlwP,0)->mtx")
            new = new.replace("plp->mlwP->owP[5].mtx", "recvx_actor_model_joint_work(plp->mlwP,5)->mtx")
            new = new.replace("epw->mlwP->objP->", "recvx_actor_model_object(epw->mlwP,0)->")
            if name == "bhEne03_GetPartsPos":
                new = new.replace("while (*parts != -1)", "while (recvx_spider_tree_read(parts) != -1)")
                new = new.replace("&mlwP->objP[*parts++]", "recvx_actor_model_object(mlwP,recvx_spider_tree_read(parts++))")
            if name == "bhEne03_HideParts":
                new = new.replace("&epw->mlwP->objP[PartsNo]", "recvx_actor_model_object(epw->mlwP,PartsNo)")
            # Recursive geometry pointer checks precede each actual flags access;
            # publication immediately follows the original field write.
            if name in ("bhEne03_HidePartsSub0", "bhEne03_HidePartsSub1"):
                new = new.replace("{", "{\n    recvx_actor_spider_object_owner(p);", 1)
            new = re.sub(r"(p->evalflags\s*[|&]=[^;]+;)", r"\1\n    recvx_actor_spider_flags_publish(p);", new)
            new = re.sub(r"(p\[(\d+)\]\.evalflags\s*[|&]=[^;]+;)", r"\1\n        recvx_actor_spider_flags_publish(&p[\2]);", new)
            new = new.replace("owk = (O_WORK*)epw->exp1;", "owk = recvx_actor_spider_leg_work(epw);")
            new = new.replace("(BH_PWORK*)epw->lkwkp", "recvx_actor_spider_parent(epw)")
            if name == "bhEne24":
                new = new.replace("ep = recvx_actor_spider_parent(epw);", "ep = epw->lkwkp ? recvx_actor_spider_parent(epw) : NULL;")
            if name == "bhEne03_Acid":
                new = new.replace("owk = epw->mlwP->owP;", "owk = recvx_actor_spider_model_work(epw,37);")
                new = new.replace("eff[eno].txp[0] = epw->mdl[1].texP;", "eff[eno].txp[0] = epw->mdl[1].texP;\n            recvx_actor_spider_acid_texture(eno,epw);")
            new = re.sub(r"owk\[(recvx_en03_BrokenParts\[(?:i|pno)\](?: \+ [12])?)\]", r"(*recvx_actor_model_joint_work(epw->mlwP,\1))", new)
            if name == "bhEne03_SetModelFlg":
                new = new.replace("epw->mnwP->obj_num", "recvx_actor_spider_motion(epw,0)->obj_num")
                new = new.replace("        owk->flg &=", "        owk=recvx_actor_model_joint_work(epw->mlwP,(int)i);\n        owk->flg &=")
            if name == "bhEne03_CollisionWalls":
                new = new.replace("objP = epw->mlwP->objP;", "objP = recvx_actor_model_object(epw->mlwP,0);")
            if name == "bhEne24":
                new = new.replace("&ep->mdl[epw->frm_no + 2]", "recvx_actor_spider_baby_model(epw,epw->frm_no+2)")
            if name == "bhEne24_DeadCheck":
                new = new.replace("&plp->mlwP->owP[joint[i]]", "recvx_actor_model_joint_work(plp->mlwP,joint[i])")
            # Motion records retain logical slots; key arrays never decay to
            # mutable pointers or use host SDK structure strides.
            new = re.sub(r"NJS_MKEY(?:_A_MOD)?\*\s*(mk[fa]P);", r"RecvxSpiderMotionOperand \1;", new)
            new = re.sub(r"(mk[fa]P)\s*=\s*epw->mnwP\[([^\]]+)\]\.md2P->p\[([01])\];",
                         r"\1 = recvx_actor_spider_track(epw,\2,\3);", new)
            new = re.sub(r"(mk[fa]P) \+= ([^;]+);", r"\1.frame += \2;", new)
            # Three-argument postincrements have no defined C evaluation order.
            # Read explicit x/y/z in sequence, then invoke the original rotation.
            triple = r"njRotateXYZ\(([^;\n]+?), (\*mkaP->key\+\+), (-?\*mkaP->key\+\+), (-?\*mkaP->key\+\+)\);"
            def rotation(m):
                signs = ["-" if m[i].startswith("-") else "" for i in (2,3,4)]
                return "{\n            const int rx=recvx_actor_spider_angle(&mkaP);\n            const int ry=recvx_actor_spider_angle(&mkaP);\n            const int rz=recvx_actor_spider_angle(&mkaP);\n            njRotateXYZ("+m[1]+", "+signs[0]+"rx, "+signs[1]+"ry, "+signs[2]+"rz);\n        }"
            new = re.sub(triple, rotation, new)
            new = new.replace("*mkfP->key++", "recvx_actor_spider_translation(&mkfP)")
            new = new.replace("*mkaP->key++", "recvx_actor_spider_angle(&mkaP)")
            new = re.sub(r"mkaP->key\[([012])\]", r"recvx_actor_spider_angle_at(mkaP,\1)", new)
            new = new.replace("(NJS_VECTOR*)&mkfP->key[0]", "recvx_actor_spider_translation3(mkfP,&recvx_spider_translation_scratch)")
            if name == "bhEne03_DiveSpace":
                new = new.replace("NJS_POINT3 pos;", "NJS_POINT3 pos;\n    NJS_VECTOR recvx_spider_translation_scratch;")
            new = new.replace("(NJS_VECTOR*)epw->mnwP[epw->mtn_no].md2P->p[0]", "recvx_actor_spider_translation3(recvx_actor_spider_track(epw,epw->mtn_no,0),&trans)")
            new = re.sub(r"epw->mnwP\[([^\]]+)\]", r"(*recvx_actor_spider_motion(epw,\1))", new)
            new = re.sub(r"plp->mnwP\[([^\]]+)\]", r"(*recvx_actor_spider_motion(plp,\1))", new)
            # Fixed source translation table; check only its reached frame.
            if name == "bhEne03_AddNullTrans":
                new = new.replace("&mtn[epw->frm_no / 65536]", "recvx_spider_null_translation(mtn,epw->frm_no/65536)")
            new = new.replace("njTranslateEx((NJS_VECTOR*)&epw->px);", "njTranslate(NULL,epw->px,epw->py,epw->pz);")
            new = new.replace("njTranslateEx((NJS_VECTOR*)objP->pos);", "njTranslate(NULL,objP->pos[0],objP->pos[1],objP->pos[2]);")
            new = new.replace("njRotateEx(objP->ang, 0);", "njRotateZ(NULL,objP->ang[2]);\n        njRotateY(NULL,objP->ang[1]);\n        njRotateX(NULL,objP->ang[0]);")
            new = new.replace("rand()", "recvx_actor_source_rand()").replace("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)")
            new = new.replace("StartVibrationEx(", "recvx_actor_enemy_vibration(")
            new = new.replace("*(int*)&plp->mode0 = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
            new = new.replace("*(int*)epw->exp1", "(*recvx_actor_spider_shared(epw,0))")
            for table,count in (("bhEne03_Mode0",6),("bhEne03_BrainType",3),("bhEne03_MoveMode2",20),
                                ("bhEne03_NageMode2",2),("bhEne03_DamageMode2",13),("bhEne03_DeadMode2",6),
                                ("bhEne03s_Mode0",3),("bhEne03s_MoveMode2",1),
                                ("bhEne24_Mode0",7),("bhEne24_BrainType",1),("bhEne24_MoveMode2",6)):
                actual=rename(table)
                new=re.sub(r"\b"+actual+r"\[([^\]]+)\]",lambda m:actual+"[recvx_actor_spider_index("+m[1]+","+str(count)+")]",new)
            for table,count in (("recvx_en24_DeadRate",19),("recvx_en03_BloodTbl",37),
                                ("recvx_en03_DmgReact",21)):
                new=re.sub(r"\b"+table+r"\[([^\[\]]+)\]",lambda m:table+"[recvx_actor_spider_index("+m[1]+","+str(count)+")]",new)
            if name == "bhEne03s_MV00":
                new=new.replace("(12 * EXP0_I(0xC4))", "(12 * recvx_actor_spider_index(EXP0_I(0xC4),3))")
            new=new.replace("epw->azp *= 0.7;", "epw->azp = (int)(epw->azp * 0.7);")
            if name == "bhEne03_GetWall":
                # Both actors store this basis at the original scalar offsets.
                new, count = re.subn(r"EXP0_F\((0x1[048])\)",
                    r"(*recvx_actor_wall_basis(epw, \1))", new)
                if count != 6:
                    raise ValueError("Shared GetWall basis drift")
            if name == "bhEne03_CollisionBoxEdge2":
                new = new.replace("\tswitch (EXP0_C(0x69))", '\tif((unsigned char)EXP0_C(0x69)>5u)recvx_actor_source_require("spider.edge.orientation");\n\tswitch (EXP0_C(0x69))')
                # Explicit noreturn default exposes the same invalid branch to
                # MSVC flow analysis, without default-initializing source locals.
                seam = "\t}\n    \n\tfor (i = 0; i < 4; i++)"
                if new.count(seam) != 1: raise ValueError("Spider edge switch seam drift")
                new = new.replace(seam, '\tdefault: recvx_actor_source_require("spider.edge.orientation");\n' + seam, 1)
            # Explicit conversion retains the original float/double evaluation.
            new = re.sub(r"(epw->frm_no = )([^;]+65536\.0f[^;]*|65536\.0f[^;]+);", r"\1(int)(\2);", new)
            new = re.sub(r"njRotate([XYZ])\(NULL,\s*([^;\n]*(?:njRandom|recvx_actor_source_rand)[^;\n]*)\);", r"njRotate\1(NULL,(int)(\2));", new)
            new = new.replace("epw->azp = (65536.0f / 360.0f) * (5.0f + (8.0f * ((float)recvx_actor_source_rand()/2147483648.0f)));", "epw->azp = (int)((65536.0f / 360.0f) * (5.0f + (8.0f * ((float)recvx_actor_source_rand()/2147483648.0f))));")
            if "->key++" in new or "njRotateEx(" in new or "bhEne_CallocWork(" in new:
                raise ValueError("Spider unresolved source operand: " + name)
            spans = [dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d])
                     for tag,a,b,c,d in actor_opcodes(old, new) if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b=span["generated_start"],span["generated_end"]
                if inverse[a:b] != span["generated"]: raise ValueError("Spider inverse span drift")
                inverse=inverse[:a]+span["source"]+inverse[b:]
            if inverse != old: raise ValueError("Spider inverse body drift: " + name)
            record(name,old,new)
            receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/"+filename,
                generated_symbol="recvx_raw_"+name if name in ("bhEne03","bhEne03s","bhEne24") else name,
                classification="source-authored-trivial-excluded" if name in empty else "source-family-adapted-pending-full-closure",
                adaptation_spans=spans,inverse_matches_source=True,
                caller="bhControlEnemy ID3 -> original parent/leader and same-scan ID31/24",
                owner="same BH_PWORK;240/212/72 scalar with native pointer credentials and room-shared12",
                remaining="downstream attacks250/256/301, full natural combat and source/GS parity")
    parts.append("\n".join("#undef "+n for n in ("EXP0_C","EXP0_UC","EXP0_US","EXP0_I","EXP0_F","EPW_EXP1_I","EXP0_BYTE","EXP0_INT","EXP0_P3_X","EXP0_P3_Y","EXP0_P3_Z","EXP0_ANG","njRotate","njArcSin")))
    for name in ("bhEne_CheckEventAtr", "bhEne_CheckDirTarget", "bhEne_EraseArrow"):
        old=extract(files["zonzon1.c"],name)
        parts.append(old.split("{",1)[0].strip()+";")
        record(name,old,old)
        receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/zonzon1.c",caller="ID3 original continuous family",owner="same source room/SYS/actors/effects",classification="source-adopted-pending-family-closure")
    old=extract(files["zonzon1.c"],"bhEne_SetMinceEffect2")
    new=old.replace("rand()","recvx_actor_source_rand()").replace("BloodType[","recvx_bat_BloodType[")
    new=new.replace("recvx_bat_BloodType[epw->id]", "recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)]")
    writer="eff[eno].txp[0] = epw->mdl[recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)].mdlno].texP;"
    if new.count(writer)!=1:raise ValueError("Mince2 texture writer drift")
    new=new.replace(writer,writer+"\n            recvx_actor_mince_texture(eno,epw,recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)].mdlno);")
    new=new.replace("    sys->ef.id = 250;", "    const unsigned recvx_mince_prefix=recvx_actor_source_active->spider_prefix_failed;\n    recvx_actor_source_active->spider_prefix_failed=1;\n    sys->ef.id = 250;",1)
    new=new[:new.rfind("}")]+"    recvx_actor_source_active->spider_prefix_failed=recvx_mince_prefix;\n"+new[new.rfind("}"):]
    record("bhEne_SetMinceEffect2",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/zonzon1.c",caller="ID3 damage family",owner="same SYS.ef prefix/shared512; original250 scalar controller and reached source model texture")
    old=extract(files["effsub2.c"],"bhEff_E03_Shadow")
    new=old.replace("O_WRK* owp; // not from DWARF","O_WRK* owp; // not from DWARF")
    new=new.replace("owp = (O_WRK*)op->lkwkp;", "owp = (O_WRK*)recvx_actor_spider_shadow_parent(op);")
    new=new.replace("sys->ef_mdf[sys->ef_mdfn++] = op;", "recvx_actor_shadow_enqueue(op);")
    record("bhEff_E03_Shadow",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/effsub2.c",caller="same512 Effect -> original258",owner="same parent allocation and effect epoch; retained inactive work",remaining="full modifier GS/VU drawing")

    acid_header=source("include/ps2/veronica/prog/effsub2.h")
    parts.append(re.search(r"typedef struct ACID_WORK\s*\{.*?\}\s*ACID_WORK;",acid_header,re.S)[0])
    parts.append("void bhEff_SetAlign(O_WRK *,unsigned int);\nint bhEne_CheckPlayEffectSE(int);")
    old=extract(files["effsub2.c"],"bhEff_E03_Acid")
    new=old.replace("void bhEff_E03_Acid(","void recvx_raw_bhEff_E03_Acid(",1)
    new=new.replace("\tATR_WORK* hp; // needs use", "    /* Original unused recovered hp declaration omitted for /W4. */")
    new=new.replace("rand()","recvx_actor_source_rand()")
    new=new.replace("op->frm_no = 6.0f * (-recvx_actor_source_rand() / -2.147483648E9f);", "op->frm_no = (int)(6.0f * (-recvx_actor_source_rand() / -2.147483648E9f));")
    new=new.replace("*(int*)&plp->mode0   = 2;", "plp->mode0=2; plp->mode1=plp->mode2=plp->mode3=0;")
    new=new.replace("param[op->type]", "param[recvx_actor_spider_index(op->type,7)]")
    new=new.replace("uvp = &uvtble[op->mtn_no][op->frm_no];", "uvp = recvx_actor_spider_acid_uv(uvtble,op->mtn_no,op->frm_no);")
    new=new.replace("uvtble[op->mtn_no][op->frm_no].u", "recvx_actor_spider_acid_uv(uvtble,op->mtn_no,op->frm_no)->u")
    spans=[dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d])
           for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
    inverse=new
    for span in reversed(spans):
        a,b=span["generated_start"],span["generated_end"]
        if inverse[a:b]!=span["generated"]:raise ValueError("Acid inverse drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=old:raise ValueError("Acid body inverse drift")
    record("bhEff_E03_Acid",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/effsub2.c",generated_symbol="recvx_raw_bhEff_E03_Acid",
        adaptation_spans=spans,inverse_matches_source=True,classification="source-family-adapted-pending-full-closure",
        caller="ID3 bhEne03_Acid type0/1 -> shared512 ID256 type1/5 -> original257",
        owner="same O_WRK/effect epoch; actual actor mdl1 texture credential; current source player/collision/sound127",
        remaining="other256 types including6->269, full spider combat and device/GS parity")

    old=extract(files["effsub2.c"],"bhEff_E00_Mince")
    new=old.replace("void bhEff_E00_Mince(","void recvx_raw_bhEff_E00_Mince(",1).replace("rand()","recvx_actor_source_rand()")
    new=new.replace("bhEff_SetBaseColor(op, -1)","bhEff_SetBaseColor(op, UINT32_MAX)")
    for field in ("frm_no","ct1","ct3"):
        new=re.sub(r"(op->"+field+r"\s*= )([^;\n]*(?:4\.0f|30\.0f|10\.0f)[^;\n]*);",r"\1(int)(\2);",new)
    new=new.replace("((0xFF - (op->ct0 << 5)) << 24) | 0xFFFFFF", "((uint32_t)(0xFF - (op->ct0 << 5)) << 24) | 0xFFFFFFu")
    new=new.replace("&uvtble[op->mtn_no][op->frm_no]", "recvx_actor_mince_uv(uvtble,op->mtn_no,op->frm_no)")
    spans=[dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d])
           for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
    inverse=new
    for span in reversed(spans):
        a,b=span["generated_start"],span["generated_end"]
        if inverse[a:b]!=span["generated"]:raise ValueError("Mince body inverse span")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=old:raise ValueError("Mince body inverse drift")
    record("bhEff_E00_Mince",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/effsub2.c",generated_symbol="recvx_raw_bhEff_E00_Mince",
        adaptation_spans=spans,inverse_matches_source=True,classification="source-family-adapted-pending-full-closure",
        caller="ID3 original damage/death shared MinceEffect/2 -> ID250 -> optional original296",
        owner="same O_WRK/effect epoch; scalar-only controller, actual BloodType model texture and existing TRS/OT",
        remaining="full spider combat/301 and natural source-device/GS parity")


    old=extract(files["zonzon1.c"],"bhEne_SetBloodstain")
    new=old.replace("void bhEne_SetBloodstain(","void recvx_raw_bhEne_SetBloodstain(",1)
    new=new.replace("    float d;", "    /* Unused recovered local omitted for /W4. */")
    new=new.replace("(NJS_MATRIX*)epw->mlwP->owP[jno].mtx", "recvx_actor_model_joint_matrix(epw->mlwP,jno)")
    new=new.replace("&epw->mlwP->owP[jno].mtx[12]", "&(*recvx_actor_model_joint_matrix(epw->mlwP,jno))[12]")
    new=new.replace("    sys->ef.id = 301;", "    const unsigned recvx_blood_prefix=recvx_actor_source_active->spider_prefix_failed;\n    recvx_actor_source_active->spider_prefix_failed=1;\n    sys->ef.id = 301;",1)
    new=new.replace("sys->ef.type = type;", "sys->ef.type = (unsigned short)type;")
    new=new.replace("BloodType[epw->id].color", "recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)].color")
    new=new.replace("sys->ef.ax = bhArcTan2(epw->dvy, njSqrt((epw->dvx * epw->dvx) + (epw->dvz * epw->dvz)));", "sys->ef.ax = recvx_head_short(bhArcTan2(epw->dvy, njSqrt((epw->dvx * epw->dvx) + (epw->dvz * epw->dvz))));")
    new=new.replace("sys->ef.ay = bhArcTan2(-epw->dvx, -epw->dvz);", "sys->ef.ay = recvx_head_short(bhArcTan2(-epw->dvx, -epw->dvz));")
    new=new[:new.rfind("}")]+"    recvx_actor_source_active->spider_prefix_failed=recvx_blood_prefix;\n"+new[new.rfind("}"):]
    record("bhEne_SetBloodstain",old,new)
    receipts[-1].update(complete=False,generated_symbol="recvx_raw_bhEne_SetBloodstain",source_file="src/ps2/veronica/prog/zonzon1.c",caller="ID3 DG04/parts-damage/HitMark",owner="same source joint/read prefix, SYS.ef and four independent shared512 allocations")

    particle=source("src/ps2/veronica/prog/effsub3.c")
    blood_header=source("include/ps2/veronica/prog/effsub3.h")
    parts.append(re.search(r"typedef struct Eff301PRM_WORK\s*\{.*?\}\s*Eff301PRM_WORK;",blood_header,re.S)[0])
    parts.append(r"""
/* The immutable source Tex5uv is owned once by the later effsub3 family. */
static const UV_WORK *recvx_effect_tex5_uv(int index);
static unsigned char recvx_bloodstain_anm(const unsigned char table[4][2],const unsigned char *row,unsigned byte) {
    for(unsigned i=0;i<4u;++i)if(row==table[i] && byte<2u)return row[byte];
    recvx_actor_source_require("bloodstain301.animation-row-owner");
}
""")
    old=extract(particle,"bhEff301")
    new=old.replace("void bhEff301(","void recvx_raw_bhEff301(",1).replace("rand()","recvx_actor_source_rand()")
    new=new.replace("prmP = &Eff301Prm[oP->type];", "prmP = &Eff301Prm[recvx_actor_spider_index(oP->type,7u)];")
    new=new.replace("bhCheckCamWall2D(","recvx_actor_bloodstain_camera(").replace("cam.flg", "recvx_actor_bloodstain_camera_flags()")
    new=new.replace("bhGetGidx(oP)", "recvx_actor_bloodstain_gidx(oP)")
    new=new.replace("sys->ef_trs[sys->ef_trsn++] = oP;", "recvx_actor_bloodstain_enqueue(oP);")
    new=new.replace("sys->ef_trs2d[sys->ef_trs2dn++] = oP;", "recvx_actor_bloodstain_enqueue2d(oP);")
    new=new.replace("oP->exp0[0]", "recvx_bloodstain_anm(AnmTbl,oP->exp0,0u)").replace("oP->exp0[1]", "recvx_bloodstain_anm(AnmTbl,oP->exp0,1u)")
    new=new.replace("oP->exp1[1]", "recvx_actor_bloodstain_atr_type(oP->exp1)")
    new=new.replace("&Tex5uv[oP->ct2]", "recvx_effect_tex5_uv(oP->ct2)")
    new=new.replace("0.001f * sys->bl_ct", "0.001f * (float)recvx_actor_bloodstain_counter()")
    # Preserve the source low32 color arithmetic without signed C overflow.
    new=new.replace("oP->ct3 = prmP->color + 0xC0000000;", "oP->ct3 = recvx_actor_sensya_add((int)prmP->color,(int)0xC0000000u);")
    new=new.replace("oP->ct3 = prmP->color;", "oP->ct3 = recvx_actor_sensya_add(0,(int)prmP->color);")
    for color in ("FE000000","FF000000"):
        new=new.replace("oP->ct3 += 0x"+color+";", "oP->ct3 = recvx_actor_sensya_add(oP->ct3,(int)0x"+color+"u);")
    new=new.replace("oP->ct3 |= 0xC0000000;", "oP->ct3 = recvx_actor_sensya_add(oP->ct3,(int)0xC0000000u);")
    new=new.replace("(ax + ay)", "recvx_actor_sensya_add(ax,ay)")
    new=new.replace("((int)(0.05f * oP->spd) + recvx_actor_sensya_add(ax,ay))", "recvx_actor_sensya_add(recvx_actor_bloodstain_int(0.05f * oP->spd),recvx_actor_sensya_add(ax,ay))")
    new=new.replace("ax = oP->ax + (int)(182.04445f * (0.5f * (prmP->ang_rand * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f))));", "ax = recvx_actor_sensya_add(oP->ax,recvx_actor_bloodstain_int(182.04445f * (0.5f * (prmP->ang_rand * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f)))));")
    new=new.replace("ay = oP->ay + (int)(182.04445f *         (prmP->ang_rand * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f)));", "ay = recvx_actor_sensya_add(oP->ay,recvx_actor_bloodstain_int(182.04445f * (prmP->ang_rand * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f))));")
    new=new.replace("oP->ct1 = 0.1f * (int)oP->spd;", "oP->ct1 = recvx_actor_bloodstain_int(0.1f * (float)recvx_actor_bloodstain_int(oP->spd));")
    new=new.replace("oP->ax = 10430.381f * asinf(oP->yn);", "oP->ax = recvx_actor_bloodstain_int(10430.381f * asinf(oP->yn));")
    new=new.replace("oP->ay = 10430.381f * atan2f(oP->xn, oP->zn);", "oP->ay = recvx_actor_bloodstain_int(10430.381f * atan2f(oP->xn, oP->zn));")
    new=new.replace("oP->ax = -(int)(10430.381f * asinf(oP->yn));", "oP->ax = recvx_actor_sensya_negate(recvx_actor_bloodstain_int(10430.381f * asinf(oP->yn)));")
    new=new.replace("oP->ay =        10430.381f * atan2f(oP->xn, oP->zn);", "oP->ay = recvx_actor_bloodstain_int(10430.381f * atan2f(oP->xn, oP->zn));")
    new=new.replace("ay = oP->ayp + (int)(182.04445f * (240.0f * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f)));", "ay = recvx_actor_sensya_add(oP->ayp,recvx_actor_bloodstain_int(182.04445f * (240.0f * ((-recvx_actor_source_rand() / -2.1474836E9f) - 0.5f))));")
    # The water branch's original inner angle is a different local, /W4 C4456.
    a=new.index("    case 12:");b=new.index("    case 13:",a)
    new=new[:a]+re.sub(r"\bay\b","water_angle",new[a:b])+new[b:]
    spans=[dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d])
           for tag,a,b,c,d in actor_opcodes(old, new) if tag!="equal"]
    inverse=new
    for span in reversed(spans):
        a,b=span["generated_start"],span["generated_end"]
        if inverse[a:b]!=span["generated"]:raise ValueError("Bloodstain inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=old:raise ValueError("Bloodstain body inverse drift")
    record("bhEff301",old,new)
    receipts[-1].update(complete=False,source_file="src/ps2/veronica/prog/effsub3.c",generated_symbol="recvx_raw_bhEff301",
        adaptation_spans=spans,inverse_matches_source=True,classification="source-family-adapted-pending-full-closure",
        caller="ID3 original four-emission Bloodstain producer",owner="same512 scalar/room ATR byte, immutable AnmTbl/Tex5uv, SYS.bl_ct and existing TRS/OT",
        remaining="color0 camera/2D consumer and full natural spider combat/device parity")
