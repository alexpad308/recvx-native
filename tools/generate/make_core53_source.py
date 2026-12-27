"""Extract the original ID53 core controller and its reached blood producer."""
from actor_diff import actor_opcodes
import hashlib
import re

from make_pad_source import source
from make_title_state import extract


def append_core53(parts, record, receipts):
    en15_path = "src/ps2/veronica/prog/en15.c"
    blood_path = "src/ps2/veronica/prog/zonzon1.c"
    en15, blood = source(en15_path), source(blood_path)
    for original, expected in (
        (en15, "f7fe4cc3134e58b88c15c606e9c095141ab0a1fcba5e81180b7be129b062c541"),
        (blood, "68c288bdbff3237f13a74191eb06650adbd2ba708e56db47dea02805e7b29f2b"),
    ):
        if hashlib.sha256(original.encode()).hexdigest() != expected:
            raise ValueError("Core53 pinned source drift")

    def emit(name, original, adapted, path):
        adapted = re.sub(r"[ \t]+(?=\n)", "", adapted)
        edits = [
            dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
                 source=original[a:b], generated=adapted[c:d])
            for tag, a, b, c, d in actor_opcodes(original, adapted)
            if tag != "equal"
        ]
        inverse = adapted
        for edit in reversed(edits):
            a, b = edit["generated_start"], edit["generated_end"]
            if inverse[a:b] != edit["generated"]:
                raise ValueError("Core53 inverse adaptation drift: " + name)
            inverse = inverse[:a] + edit["source"] + inverse[b:]
        if inverse != original:
            raise ValueError("Core53 inverse body drift: " + name)
        record(name, original, adapted)
        receipts[-1].update(
            source_file=path, complete=True, adaptation_spans=edits, inverse_matches_source=True,
            classification="complete-source-production-wired",
            caller="bhControlEnemy ID53 -> original init/morph/retirement",
            owner="Live BH_PWORK, room CNK material/morph views and shared effect slots",
        )

    old = extract(blood, "bhEne_SetBloodEffect5")
    new = old.replace("void bhEne_SetBloodEffect5", "static void recvx_core53_blood")
    new = new.replace("    NJS_POINT3 vec;", "    NJS_POINT3 vec;\n    O_WORK *joint=recvx_actor_model_joint_work(epw->mlwP,epw->djnt_no);")
    new = new.replace("epw->mlwP->owP[epw->djnt_no].mtx", "joint->mtx")
    new = new.replace("bhSetEffParticleMk2(", "recvx_raw_bhSetEffParticleMk2(")
    new = new.replace("BloodType[epw->id]", "recvx_bat_BloodType[recvx_actor_mince_blood_type(epw)]")
    new = new.replace("BloodCol[", "recvx_bat_BloodCol[")
    new = new.replace("sys->ef.type = type2;", "sys->ef.type = (uint16_t)type2;")
    emit("bhEne_SetBloodEffect5", old, new, blood_path)

    old = extract(en15, "ChangeAmbient")
    new = old.replace("ChangeAmbient(short* plist, unsigned char add)",
                      "recvx_core53_ambient(NJS_CNK_MODEL *model, unsigned char add)")
    new = new.replace("    while (*plist != 0xFF)\n    {", """    short *plist=model->plist;
    size_t words=model->plist_size/sizeof(*plist);
    while (words && *plist != 0xFF)
    {
        const unsigned code=(unsigned char)*plist;
        size_t stride=1;
        if(code==8u || code==9u)stride=2;
        else if(code>5u) {
            if(words<2u || plist[1]<0)recvx_actor_source_require("core53.material.chunk-size");
            stride=2u+(unsigned short)plist[1];
        }
        if(stride>words || ((code==18u || code==22u) && stride<3u) ||
           ((code==19u || code==23u) && stride<5u))
            recvx_actor_source_require("core53.material.chunk-span");
        words-=stride;""")
    tail = new.rfind("}")
    new = new[:tail] + '    if(!words)recvx_actor_source_require("core53.material.terminator");\n' + new[tail:]
    emit("ChangeAmbient", old, new, en15_path)

    for name in ("SetMince", "CoreInit", "CoreMove", "CoreDie", "bhEne53"):
        old = extract(en15, name)
        symbol = "recvx_raw_bhEne53" if name == "bhEne53" else "recvx_core53_" + name
        new = old.replace(name + "(", symbol + "(", 1)
        new = new.replace("njRandom()", "((float)recvx_actor_source_rand()/2147483648.0f)")
        new = re.sub(r"ChangeAmbient\(([^,]+)->child->model->plist, ([^;]+)\);",
                     r"recvx_core53_ambient(recvx_actor_core53_material(epw,\1),(unsigned char)(\2));", new)
        for leaf in ("SetMince", "CoreInit", "CoreMove", "CoreDie"):
            new = re.sub(r"\b" + leaf + r"\(", "recvx_core53_" + leaf + "(", new)
        new = new.replace("bhEne_SetBloodEffect5(", "recvx_core53_blood(")
        new = new.replace("epw->flg &= ~0x178;", "epw->flg &= ~0x178u;")
        new = new.replace("epw->flg &= ~6;", "epw->flg &= ~6u;")
        new = new.replace("sys->ef.type = type;", "sys->ef.type = (uint16_t)type;")
        new = new.replace("sys->ef.ay = ((bhArcTan2", "sys->ef.ay = (int)((bhArcTan2")
        new = new.replace("eff[eno].tex_id = 1;", "eff[eno].tex_id = 1;\n            recvx_actor_mince_texture(eno,epw,0);")
        new = new.replace("epw->mlwP->owP[epw->djnt_no].mtx[12]",
                          "recvx_actor_model_joint_work(epw->mlwP,epw->djnt_no)->mtx[12]")
        new = new.replace("RequestEnemySe(GetLocalEneNo(epw), (NJS_POINT3*)&epw->px, 2147484170);",
                          "recvx_actor_core53_sound(epw,(NJS_POINT3*)&epw->px,INT32_MIN + 522);")
        new = new.replace("CoreInit(epw);\n\n    case 1:", "CoreInit(epw);\n        /* fall through */\n    case 1:")
        emit(name, old, new, en15_path)

