"""Pinned PS2 infant Albinoid controller and its texture-owned effects."""
import re
from actor_diff import actor_opcodes
from make_pad_source import source
from make_title_state import extract as function

def append_albinoid(parts,layouts,record,receipts):
    def helper_record(name,old,new,file):
        spans=[]
        for tag,a,b,c,d in actor_opcodes(old, new):
            if tag!="equal":spans.append(dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]))
        inverse=new
        for span in reversed(spans):
            a,b=span["generated_start"],span["generated_end"]
            assert inverse[a:b]==span["generated"]
            inverse=inverse[:a]+span["source"]+inverse[b:]
        assert inverse==old
        record(name,old,new)
        receipts[-1].update(complete=True,source_file="src/ps2/veronica/prog/"+file,inverse_matches_source=True,adaptation_spans=spans,caller="bhEne21 / shared enemy movement and damage",owner="live actor graph and room collision/effect owners")
    text=source("src/ps2/veronica/prog/en21.c")
    h=source("include/ps2/veronica/prog/en21.h")
    layouts.append(re.search(r"typedef struct EN21UV.*?} EN21UV;",h,re.S)[0])
    names=re.findall(r"^(?:void|unsigned char) (bh(?:Ene21|Eff_E21)\w*)\([^;\n]*\)\s*\{",text,re.M)
    old=function(source("src/ps2/veronica/prog/hitchk.c"),"bhCheckWall")
    adapted=old.replace("void bhCheckWall(","void recvx_raw_bhCheckWall(",1).replace("bhCheckBox(","recvx_actor_collision_box(").replace("&hp->flg, 0", "(unsigned char *)&hp->flg, 0")
    adapted=adapted.replace("switch (hp->id)",'if(hp->id>3u) recvx_actor_source_invalid("enemy.wall.triangle-id");\n                        switch (hp->id)')
    parts.append("#pragma warning(push)\n#pragma warning(disable:4701) /* triangle id guard covers four assignments */")
    adapted=re.sub(r"pw->flr_no(?!\s*=(?!=))", "recvx_actor_wall_query_floor(pw)", adapted)
    helper_record("bhCheckWall",old,adapted,"hitchk.c")
    parts.append("#pragma warning(pop)")
    helpers=("bhEne_SetBloodEffect2","bhEne_CheckEnemiesBall")
    helper=source("src/ps2/veronica/prog/zonzon1.c")
    for name in helpers:
        old=function(helper,name);new=old.replace("bhSetEffParticleMk2(","recvx_raw_bhSetEffParticleMk2(")
        for table in ("BloodCol","BloodType"):new=re.sub(r"\b"+table+r"\b","recvx_bat_"+table,new)
        if name=="bhEne_CheckEnemiesBall":new=new.replace("r = (1.0f / ln) * r;",'if(ln==0.0f) recvx_actor_source_require("enemy.ball.coincident-center");\n                    r = (1.0f / ln) * r;')
        helper_record(name,old,new,"zonzon1.c")
    for name in names:
        p=function(text,name).split("{",1)[0].strip()
        if name=="bhEne21":p=p.replace(name,"recvx_raw_bhEne21")
        parts.append(p+";")
    prefix=text[text.index("static BP_WORK BloodParam"):text.index("// 100% matching!\nvoid bhEne21(")]
    for symbol in ("BloodParam","CapColTab"):prefix=re.sub(r"\b"+symbol+r"\b","recvx_en21_"+symbol,prefix)
    parts.append(prefix)
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))")
    for name in names:
        old=function(text,name);new=old
        if name=="bhEne21":new=new.replace(name+"(","recvx_raw_bhEne21(",1)
        for symbol in ("BloodParam","CapColTab"):new=re.sub(r"\b"+symbol+r"\b","recvx_en21_"+symbol,new)
        new=new.replace("rand()","recvx_actor_source_rand()")
        # Enemy damage uses the shared attribute1 service, never the traversal
        # StartVibrationEx shim declared by the player family in this C unit.
        new=new.replace("StartVibrationEx(","recvx_actor_enemy_vibration(")
        new=new.replace("bhEne_CallocWork(0x18, 8)","recvx_actor_albinoid_allocate(epw)")
        new=new.replace("ep->exp0[0x15]", "recvx_actor_albinoid_work(ep)[0x15]").replace("ep->exp0[0x16]", "recvx_actor_albinoid_work(ep)[0x16]")
        new=new.replace("mtx12 = mtx12 =", "mtx12 =").replace("mtx13 = mtx13 =", "mtx13 =").replace("mtx14 = mtx14 =", "mtx14 =")
        if name=="bhEne21_Damage":
            needle="    if (dam != 0)"
            if new.count(needle)!=1:raise ValueError("Infant Albinoid accepted damage drift")
            # Keep original unsigned accumulation/compare; validate at the int seam.
            new=new.replace(needle,'    if(dam<=2147483647u)dam = (unsigned)recvx_actor_handgun_damage(epw,(int)dam);\n\n'+needle)
        if name=="bhEne21_SetSparkEff":new=new.replace("owk = plp->mlwP->owP + En21SparkTbl[ofy];",'if(ofy>=15u) recvx_actor_source_invalid("albinoid.spark.player-node");\n            owk = plp->mlwP->owP + En21SparkTbl[ofy];')
        if name in ("bhEne21_SetSparkEff","bhEne21_SetMarkEff"):
            new=new.replace("eff[eno].stflg |= 0x20;","recvx_actor_effect_texture_actor(eno,epw);\n        eff[eno].stflg |= 0x20;")
        spans=[]
        for tag,a,b,c,d in actor_opcodes(old, new):
            if tag!="equal":spans.append(dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]))
        inverse=new
        for span in reversed(spans):
            a,b=span["generated_start"],span["generated_end"]
            assert inverse[a:b]==span["generated"]
            inverse=inverse[:a]+span["source"]+inverse[b:]
        assert inverse==old
        record(name,old,new)
        receipts[-1].update(complete=True,source_file="src/ps2/veronica/prog/en21.c",inverse_matches_source=True,adaptation_spans=spans,caller="bhControlEnemy ID21 / original effect396,399 task",owner="live BH_PWORK scalar24 and shared effect slots")
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC")

    event=source("src/ps2/veronica/prog/event.c")
    for table in ("evnt_BldTbl","evnt_BldTbl2"):
        decl=re.search(r"BP_WORK "+table+r" = .*?^};",event,re.M|re.S)[0]
        parts.append(decl.replace(table,"recvx_"+table,1))
    old=function(event,"bhEffBloodPoolSet2")
    new=old.replace("unsigned int bhEffBloodPoolSet2()","unsigned int recvx_raw_bhEffBloodPoolSet2(const unsigned char **cursor)")
    new=new.replace("bhScePtr","(*cursor)")
    new=new.replace("*(unsigned short*)(*cursor)","(uint16_t)((*cursor)[0] | ((uint16_t)(*cursor)[1] << 8))")
    for table in ("evnt_BldTbl2","evnt_BldTbl"):new=re.sub(r"\b"+table+r"\b","recvx_"+table,new)
    helper_record("bhEffBloodPoolSet2",old,new,"event.c")
