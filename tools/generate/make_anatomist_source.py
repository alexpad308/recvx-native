"""Pinned PS2 anatomical zombie family; native references keep pointer width."""
from actor_diff import actor_opcodes
import re
from make_pad_source import source
from make_title_state import extract


def append_anatomist(parts, layouts, record, receipts):
    text = source("src/ps2/veronica/prog/en26.c")
    header = source("include/ps2/veronica/prog/en26.h")
    for name in ("WPNDAMAGE", "FIRE", "KAMI", "FMTN", "ATB", "MTN", "MTN2"):
        name = "EN26_" + name + "_WORK"
        decl = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", header, re.S)[0]
        layouts.append(re.sub(r"//[^\n]*", "", decl))
    names = re.findall(r"^(?:void|int) (bhEne26\w*)\([^;\n]*\)\s*\{", text, re.M)
    empty = ("bhEne26_DG00", "bhEne26_DG01")
    prefix = text[text.index("int En26_PlyMtn_OffsetTbl"):text.index("STRIPPED_DOUBLE_CODE()")]
    symbols = re.findall(r"^(?:static |const )*\w+ (\w+)\[", prefix, re.M)
    symbols += re.findall(r"^void\s*\(\*(\w+)\[", prefix, re.M)

    def rename(body):
        for symbol in symbols:
            body = re.sub(r"\b" + symbol + r"\b", "recvx_en26_" + symbol, body)
        # Match existing source-family explicit double/float conversion policy.
        return re.sub(r"(?<![\w.])(\d+\.\d+)(?![\w.])", r"(float)\1", body)

    for name in names:
        proto = extract(text, name).split("{", 1)[0].strip()
        if name in empty:
            proto = proto.replace("(void)", "(BH_PWORK *epw)")
        if name == "bhEne26":
            proto = proto.replace(name, "recvx_raw_bhEne26")
        parts.append(proto + ";")
    parts.append(rename(prefix))
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n#define EXP1_I(o) (*(int*)((char*)pl->exp1+(o)))\n#define lcmat (&recvx_actor_source_active->local_matrix)")
    for name in names:
        old = extract(text, name)
        new = rename(old)
        if name == "bhEne26":
            new = new.replace("void bhEne26(", "void recvx_raw_bhEne26(", 1)
        if name in empty:
            new = new.replace("(void)", "(BH_PWORK *epw)").replace("{", "{\n    (void)epw;", 1)
        new = new.replace("bhEne_CallocWork(160, 8)", "recvx_actor_anatomist_allocate(epw)")
        new = new.replace("*(ATR_WORK **)(epw->exp0 + 0x70)", "(*recvx_actor_anatomist_collision(epw))")
        new = new.replace("EXP0_I(0x70) == 0", "(*recvx_actor_anatomist_collision(epw)) == NULL")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("RequestEnemySe(", "recvx_actor_request_enemy_sound(")
        new = new.replace("ChechPlayEnemySe(", "recvx_actor_enemy_sound_check(")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("*(int*)&pl->mode0 = 1;", "pl->mode0=1; pl->mode1=pl->mode2=pl->mode3=0;")
        new = new.replace("*(int*)&pl->mode0 = 4;", "pl->mode0=4; pl->mode1=pl->mode2=pl->mode3=0;")
        if name == "bhEne26_Init":
            new = new.replace("addr = epw->exp0;", "recvx_actor_anatomist_clear_collision(epw);\n        addr = epw->exp0;")
        if name == "bhEne26_ActionModeCheck":
            # The only original caller discards this result. Define the
            # fallthrough without changing any source state/action prefix.
            if new.count("    // no return") != 1:
                raise ValueError("en26 action fallthrough drift")
            new = new.replace("    // no return", "    return 0; /* Original caller discards this result. */")
        if name == "bhEne26_DamageAdd":
            new = new.replace("epw->hp -= epw->total_dam;", "epw->hp -= recvx_actor_handgun_damage(epw,epw->total_dam);")
        if name == "bhEne26_LinkFireEffect":
            new = new.replace("    sys->ef.id = 352;", '    if(type<0 || type>=12) recvx_actor_source_invalid("en26 fire type invalid");\n    sys->ef.id = 352;')
            new = new.replace("        eff_p = &recvx_en26_en26_fire_tbl[*ftbl_p];\n", "")
            new = new.replace("if (*ftbl_p != -1)\n        {", 'if (*ftbl_p != -1)\n        {\n            if((unsigned char)*ftbl_p>=14u) recvx_actor_source_invalid("en26 fire row invalid");\n            eff_p = &recvx_en26_en26_fire_tbl[(unsigned char)*ftbl_p];')
        if name == "bhEne26_PlayerLink":
            table_names = [c+"_mtn"+m+"_xz" for c in ("cl","ch","st","ch") for m in ("01","02","04","05")]
            counts = ",".join("sizeof("+t+")/sizeof("+t+"[0])" for t in table_names)
            new = new.replace("int mtn_no;", "int mtn_no = -1;\n    const size_t counts[16]={"+counts+"};")
            new = new.replace("if (pl->flg & 0x1000)\n    {", 'if (pl->flg & 0x1000)\n    {\n        if(sys->ply_id<0 || sys->ply_id>=4) recvx_actor_source_require("en26 player link character");')
            new = new.replace("        ply_pos_p = ply_pos[(sys->ply_id * 4 + mtn_no)];", '        if(mtn_no<0 || mtn_no>=4 || pl->frm_no<0 || (size_t)(pl->frm_no/65536)>=counts[sys->ply_id*4+mtn_no]) recvx_actor_source_require("en26 player link motion/frame");\n        ply_pos_p = ply_pos[(sys->ply_id * 4 + mtn_no)];')
        if name == "bhEne26_PlyDG00":
            new = new.replace("    switch (pl->mode3)", '    if(sys->ply_id<0 || sys->ply_id>=4) recvx_actor_source_require("en26 player damage character");\n    switch (pl->mode3)', 1)
        for table, field, bound, args in (("Mode0","mode0",6,"epw"),("MoveMode2","mode2",17,"epw"),("NageMode2","mode2",1,"epw"),("DamageMode2","mode2",16,"epw"),("DieMode2","mode2",1,"epw"),("PlyDmgMode","mode2",1,"pl, epw")):
            actor = "pl" if table=="PlyDmgMode" else "epw"
            call = "recvx_en26_bhEne26_"+table+"["+actor+"->"+field+"]("+args+");"
            new = new.replace(call, 'if('+actor+'->'+field+'>='+str(bound)+' || !recvx_en26_bhEne26_'+table+'['+actor+'->'+field+']) recvx_actor_source_invalid("en26 '+table+' index invalid");\n    '+call)
        new = record(name, old, new)
        spans=[]
        for tag,a,b,c,d in actor_opcodes(old, new):
            if tag!="equal":spans.append(dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]))
        inverse=new
        for span in reversed(spans):
            a,b=span["generated_start"],span["generated_end"]
            assert inverse[a:b]==span["generated"]
            inverse=inverse[:a]+span["source"]+inverse[b:]
        assert inverse==old
        receipts[-1].update(complete=name not in empty,source_file="src/ps2/veronica/prog/en26.c",inverse_matches_source=True,adaptation_spans=spans,
            classification="source-authored-empty-excluded" if name in empty else "complete-source-production-wired",
            caller="bhControlEnemy ID26 -> original anatomical zombie dispatch",owner="live BH_PWORK; generation-owned scalar160 and native collision reference")
    parts.append("""int recvx_anatomist_damage_tables(COMBWEP_WORK **w,size_t *wn,COMBJOINT_WORK **j,size_t *jn) {
        *w=recvx_en26_CombWepTbl; *wn=sizeof(recvx_en26_CombWepTbl)/sizeof(**w);
        *j=recvx_en26_CombJointTbl; *jn=sizeof(recvx_en26_CombJointTbl)/sizeof(**j); return 0;
    }
    int recvx_anatomist_motion_remap(const void *table,const char **bytes,size_t *size) {
        if(table!=recvx_en26_en26_flipTree)return -2;
        *bytes=recvx_en26_en26_flipTree;*size=sizeof(recvx_en26_en26_flipTree);return 0;
    }""")
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC\n#undef EXP1_I\n#undef lcmat")
