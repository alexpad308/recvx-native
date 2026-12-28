"""Original crossbow projectiles on the authoritative actor/effect work."""
from actor_diff import actor_opcodes
import re
from make_pad_source import source, function


def adapt_splash(body):
    # Both explosive bolts and launcher impacts pass XYZ to a helper
    # that copies a whole POINT. Ripple 108 uses only the first half.
    call = "bhSetEffect(108, (POINT*)&ps, NULL, 12);"
    if body.count(call) != 1:
        raise ValueError("water impact POINT drift")
    return body.replace(call, "POINT splash = {ps.x, ps.y, ps.z, 0, 0, 0};\n"
                             "            bhSetEffect(108, &splash, NULL, 12);")


def append_crossbow(parts, record, receipts):
    parts.append("int bhCheckFlyAtari(GA_WORK *gap,int eidx);")
    text=source("src/ps2/veronica/prog/weapon.c")
    old=function(text,"bhCheckFlyAtari")
    new=old.replace("id = -1;", "recvx_actor_player_gun_validate(gap);\n    id = -1;")
    for table in ("EneDamFar", "EneDamNear", "EneDamMid"):
        a="pp->dam[kno] += "+table+"[pp->id][gap->wpn_no];"
        b="recvx_actor_bomb_delta(&pp->dam[recvx_actor_player_gun_joint(pp,kno)], "+table+"[pp->id][recvx_actor_gun_damage_weapon(gap->wpn_no)]);"
        assert a in new
        new=new.replace(a,b)
    pairs=[("bhCheckFlyAtari",old,new,"weapon.c")]
    text=source("src/ps2/veronica/prog/effsub1.c")
    for name in ("bhEffDmy","bhEff013","bhEff019"):
        old=function(text,name);new=old
        if name=="bhEff013":
            # mode2 is unused by 013. Narrow each lane first, then let
            # unoccupied flanks converge via the original 15 degree cone.
            search = "bhSearchNearEnemy((BH_PWORK*)op, &aa, &hh, &id) != 0"
            if new.count(search)!=1 or new.count("aa = 2730;")!=1 or "op->mode2" in new:
                raise ValueError("crossbow target selection drift")
            new=new.replace("aa = 2730;", "aa = op->mode2 ? 1183 : 2730;")
            new=new.replace(search, search + " ||\n            (op->mode2 == 2 && "
                            "(aa = 2730, " + search + "))")
            if new.count("bhCheckGunAtari(&gat)")!=1:
                raise ValueError("crossbow direct hit drift")
            new=new.replace("bhCheckGunAtari(&gat)", "recvx_gun_contact(&gat, op)")
            new=new.replace("op->exp0 = &sys->ahtp->flg;", "op->exp0 = (unsigned char *)&sys->ahtp->flg;")
            new=new.replace("op->lkwkp = (unsigned char*)&ene[gat.wpn_no];", "op->lkwkp = (unsigned char*)&ene[gat.wpn_no];\n            recvx_actor_bolt_link(op);")
            new=new.replace("        op->mode0 = 1;", "        recvx_actor_bolt_target(op,1);\n        op->mode0 = 1;",1)
            new=new.replace("            ep = &ene[op->ct1];", "            recvx_actor_bolt_target(op,0);\n            ep = &ene[op->ct1];",1)
            new=new.replace("rand()", "recvx_actor_source_rand()")
            new=new.replace("switch (op->mode0)", "recvx_actor_bolt_validate(op);\n    switch (op->mode0)",1)
        if name=="bhEff019":
            # Share the original type-0 atlas without running its light or SYS queue writes.
            table=re.search(r"\tstatic UV_WORK uvinfo_t0\[15\] =\s*\{.*?\n    \};\n",old,re.S)
            if not table or old.count("uvinfo_t0")!=2 or table[0].count("{")!=16:
                raise ValueError("bhEff019 blast atlas drift")
            parts.append(table[0].strip().replace("uvinfo_t0","recvx_blast_frames") + """
_Static_assert(RECVX_FLAME_FLASH_TICKS * 2 + 1 == sizeof(recvx_blast_frames) / sizeof(UV_WORK),
    "two atlas frames per flame flash tick, plus the sentinel");
const UV_WORK *recvx_actor_flame_flash_uv(unsigned tick)
{
    if (!tick || tick > RECVX_FLAME_FLASH_TICKS) return NULL;
    return &recvx_blast_frames[(tick - 1u) * 2u];
}""")
            new=new.replace(table[0],"").replace("uvinfo_t0","recvx_blast_frames")
            new=new.replace(".col = -1;", ".col = 0xffffffffu;")
            new=new.replace("lp = rom->lgtp;", 'lp = rom->lgtp;\n            if(!lp) recvx_actor_source_require("crossbow.light.room-owner");')
        pairs.append((name,old,new,"effsub1.c"))
    old=function(source("src/ps2/veronica/prog/weapon.c"),"bhSetBowDamage")
    new=old.replace("void bhSetBowDamage()", "void bhSetBowDamage(void)")
    new=new.replace("((O_WRK*)pp->lkwkp)->stflg", "recvx_actor_parent_status(pp)")
    new=new.replace("EneDamFar[pp->id][17]", "recvx_actor_gun_damage_row(pp,EneDamFar)[17]")
    new=new.replace("(int)pp->mlwP->obj_num", "recvx_actor_player_gun_model_count(pp)")
    new=new.replace("pp->dam[kno] += (int)(0.5f * pp->hp);",
        "recvx_actor_bomb_delta(&pp->dam[recvx_actor_player_gun_joint(pp,kno)], (int)(0.5f * pp->hp));")
    pairs.append(("bhSetBowDamage",old,new,"weapon.c"))
    old=function(source("src/ps2/veronica/prog/weapon.c"),"bhSetExplosionEffectEx")
    pairs.append(("bhSetExplosionEffectEx",old,old,"weapon.c"))
    layout = re.search(r"typedef struct EXP_DRAW022_WORK\s*\{.*?\}\s*EXP_DRAW022_WORK;",
        source("include/ps2/veronica/prog/effsub1.h"), re.S)
    assert layout
    parts.append(layout[0])
    parts.append('_Static_assert(sizeof(EXP_DRAW022_WORK)==16 && 4+77*sizeof(EXP_DRAW022_WORK)<=sizeof(O_WRK), "ID22 source scratch extent");')
    for name in ("bhEff018","bhEff130","bhEff131","bhEff132","bhDraw022","bhEff022"):
        old=function(text,name)
        new=old.replace("rand()", "recvx_actor_source_rand()")
        new=new.replace(".col = -1;", ".col = UINT32_MAX;")
        if name=="bhEff130":
            # Both launchers retain their original impact branches, effect23 tuple and child order.
            for axis in ("ay", "ax"):
                target = "sys->ef." + axis
                pattern = re.escape(target) + r" = op->" + axis + r" \+ (.*?);"
                new, changed = re.subn(pattern, lambda m: target + " = (short)(op->" + axis + " + " + m[1] + ");", new)
                assert changed == 1, axis
            light="                lgp = rom->lgtp;"
            assert new.count(light)==1
            new=new.replace(light,light+'\n                if (!lgp) recvx_actor_source_require("launcher.impact-light-owner");')
            new=new.replace("((int)(64.0f * njSin", "((uint32_t)(int)(64.0f * njSin")
            new=new.replace("sys->ef_ntx2d[sys->ef_ntx2dn++] = op;","recvx_actor_grenade_overlay_enqueue(op);")
            new=new.replace("sys->ef.ay = 182.04445f * (360.0f * (-recvx_actor_source_rand() / -2.1474836E9f));",
                "sys->ef.ay = (short)(int)(182.04445f * (360.0f * (-recvx_actor_source_rand() / -2.1474836E9f)));")
            new=new.replace("sys->ef.ax = 182.04445f * (90.0f  * (-recvx_actor_source_rand() / -2.1474836E9f));",
                "sys->ef.ax = (short)(int)(182.04445f * (90.0f  * (-recvx_actor_source_rand() / -2.1474836E9f)));")
            new=new.replace("op->ct1 = sys->ahtp->type;", "if (!sys->ahtp) recvx_actor_source_require(\"grenade.wall-contact-owner\");\n            op->ct1 = sys->ahtp->type;")
        if name=="bhEff132":
            new=new.replace("    int i;", "    uint32_t color;")
            new=new.replace("i = (op->ct3 << 24)", "color = ((uint32_t)op->ct3 << 24)")
            new=new.replace("i = (apat_p3[op->ct0] << 24)", "color = ((uint32_t)apat_p3[op->ct0] << 24)")
            new=new.replace(".col = i;", ".col = color;")
        if name=="bhDraw022":
            new=new.replace("void bhDraw022(O_WRK* op)\n{", "void bhDraw022(void *work)\n{\n    O_WRK *op=work;")
            init=new.index("    njSetTexture(")
            scan=new.index("    exp = (EXP_DRAW022_WORK*)&op->exp0[4];",init)
            new=new[:init]+new[scan:]
            new=new.replace("    njPushMatrixEx();\n", "")
            draw=new.index("            njSetMatrix(NULL, cam.mtx);")
            after=new.index("            if ((sys->sp_flg & 0x8))", draw)
            new=new[:draw]+'''            const NJS_POINT3 center={exp->px,exp->py,exp->pz};
            recvx_actor_linear_fragment_quad(tv, &center, &scl);

''' +new[after:]
            restore=new.index("    njColorBlendingMode(")
            new=new[:restore]+"}"
        if name=="bhEff022":
            new=new.replace("bhSetExtraEffectWork()", "recvx_actor_linear_fragment_reserve(op, AllocOworkOne())")
            new=new.replace("(void*)bhDraw022", "bhDraw022")
        pairs.append((name,old,new,"effsub1.c"))
    launcher_effects=("bhEff018","bhEff130","bhEff131","bhEff132","bhSetBowDamage","bhSetExplosionEffectEx")
    for name,old,new,file in pairs:
        if name in ("bhEff013","bhEff130"):
            new=adapt_splash(new)
        new=record(name,old,new)
        spans=[]
        for tag,a,b,c,d in actor_opcodes(old, new):
            if tag!="equal":spans.append(dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]))
        inverse=new
        for span in reversed(spans):
            a,b=span["generated_start"],span["generated_end"]
            assert inverse[a:b]==span["generated"]
            inverse=inverse[:a]+span["source"]+inverse[b:]
        assert inverse==old
        receipts[-1].update(complete=name!="bhEff132",source_file="src/ps2/veronica/prog/"+file,inverse_matches_source=True,adaptation_spans=spans,caller=("bhCPM2_act_scp -> bhEff130(type4) -> bhEff022 -> bhDraw022 and bhEff132(type1)" if name in ("bhDraw022","bhEff022") else "bhCPM1_act_atk -> bhEff130 (types 0..4, 6) and its children" if name in launcher_effects else "bhCPM1_act_atk -> effect task / bhEff013 -> bhCheckFlyAtari and bhEff019"),owner="live actor graph BH_PWORK and shared512 effect slots")
