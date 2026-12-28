"""Pinned PS2 ID9 family; native pointer/element strides stay at the boundary."""
from actor_diff import actor_opcodes
import re
from make_pad_source import source
from make_title_state import extract


def append_bandersnatch(parts, layouts, record, receipts):
    text = source("src/ps2/veronica/prog/en09.c")
    header = source("include/ps2/veronica/prog/en09.h")
    for name in ("CHG_TBL_WORK", "CHK_TBL_WORK", "ARM_POS", "MTN_TBL_FMTN_WORK", "MTN_TBL_ATB_WORK"):
        decl = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", header, re.S)[0]
        layouts.append(re.sub(r"//[^\n]*", "", decl))
    names = re.findall(r"^(?:void|int|float|ATR_WORK\*) (bhEne09\w*)\([^;\n]*\)\s*\{", text, re.M)
    empty = ("bhEne09_DmmyBrain", "bhEne09_CollCheckArm", "bhEne09_MV02")
    prefix = text[text.index("typedef void (*Mode0_proc)"):text.index("// 100% matching!\nvoid bhEne09_DmmyBrain")]
    # Namespace every file-scope table and dispatch typedef; local same-named
    # tables are harmlessly renamed too. Preserve all source initializers.
    symbols = re.findall(r"^typedef void \(\*(\w+)\)", prefix, re.M)
    symbols += re.findall(r"^(?:static |const )*\w+ (\w+)\[", prefix, re.M)
    symbols.append("en09_mogmog")

    def rename(body):
        for symbol in symbols:
            body = re.sub(r"\b" + symbol + r"\b", "recvx_en09_" + symbol, body)
        # Explicit original double-to-float initializer conversions for /WX.
        body = re.sub(r"(?<![\w.])(\d+\.\d+)(?![\w.])", r"(float)\1", body)
        return body

    for name in names:
        proto = extract(text, name).split("{", 1)[0].strip()
        if name in empty:
            proto = proto.replace("(void)", "(BH_PWORK *epw)").replace("()", "(BH_PWORK *epw)")
        if name == "bhEne09":
            proto = proto.replace(name, "recvx_raw_bhEne09")
        if name == "bhEne09_ChkArmLen":
            proto = proto.replace("NJS_VECTOR* vec)", "NJS_VECTOR* vec, int discard_undefined_miss)")
        parts.append(proto + ";")
    parts.append(rename(prefix))
    parts.append(rename(re.search(r"^const float en09_mogmog\[40\].*?^\};", text, re.M | re.S)[0]))
    parts.append("#define EXP0_I(o) (*(int*)(epw->exp0+(o)))\n#define EXP0_F(o) (*(float*)(epw->exp0+(o)))\n#define EXP0_UC(o) (*(unsigned char*)(epw->exp0+(o)))\n#define EXP0_C(o) (*(signed char*)(epw->exp0+(o)))\n#define lcmat (recvx_actor_source_active->bandersnatch_matrix)")
    for name in names:
        old = extract(text, name)
        new = rename(old)
        if name == "bhEne09":
            new = new.replace("void bhEne09(", "void recvx_raw_bhEne09(")
        if name in empty:
            new = new.replace("(void)", "(BH_PWORK *epw)").replace("()", "(BH_PWORK *epw)")
            new = new.replace("{", "{\n    (void)epw;", 1)
        new = new.replace("bhEne_CallocWork(0x7C, 8)", "recvx_actor_bandersnatch_allocate(epw)")
        for offset in ("50", "54"):
            new = new.replace("*(ATR_WORK **)(epw->exp0 + 0x" + offset + ")", "(*recvx_actor_bandersnatch_collision(epw,0x" + offset + "))")
        new = new.replace("(ATR_WORK *)*(int *)(epw->exp0 + 0x54)", "(*recvx_actor_bandersnatch_collision(epw,0x54))")
        if name == "bhEne09_Init":
            new = new.replace("addr = epw->exp0;", "recvx_actor_bandersnatch_clear_collision(epw);\n        addr = epw->exp0;")
        new = new.replace("rand()", "recvx_actor_source_rand()")
        new = new.replace("RequestEnemySe(", "recvx_actor_request_enemy_sound(")
        new = new.replace("*((int*)&plp->mode0) = 1;", "plp->mode0=1; plp->mode1=plp->mode2=plp->mode3=0;")
        # PS2 NJS_CNK_OBJECT stride52: pos+13 floats is the next object's x.
        # Native objects carry pointers and stream sizes, so use typed indexing.
        for index in (1, 2, 3):
            new = new.replace("obj->pos[" + str(13 * index) + "]", "obj[" + str(index) + "].pos[0]")
        if name == "bhEne09_PlyDG00":
            # The recovered lethal grab passes an uninitialized direction at frame 70.
            # Use the positive Y axis of its joint offset and preserve the packed ARGB.
            color = "0xffffffffff5f0000"
            if new.count("NJS_POINT3 pd;") != 1 or new.count("&ps, &pd, " + color + ", 0xc)") != 3:
                raise ValueError("Review EN09 lethal grab particle inputs")
            new = new.replace("NJS_POINT3 pd;", "NJS_POINT3 pd = {0.0f, 1.0f, 0.0f};")
            new = new.replace(color, "0xff5f0000u")
        if name == "bhEne09_DmgCheck":
            new = new.replace("return; // no value", "return flg; /* Source caller discards this result. */")
        if name == "bhEne09_GetCloseEnemyAtari":
            new = new.replace("ATR_WORK *near_fp;", "ATR_WORK *near_fp = NULL;")
            new = new.replace("float px;", "float px = 0.0f;").replace("float pz;", "float pz = 0.0f;")
            new = new.replace("EXP0_F(0x44) = px;", 'if(!near_fp) recvx_actor_source_invalid("en09 nearest trigger invariant");\n        EXP0_F(0x44) = px;')
        if name == "bhEne09_DG03":
            new = new.replace("int frm;", "int frm = 0;\n    int frame_valid = 0;")
            new = new.replace("frm = epw->frm_no >> 0x10;", "frm = epw->frm_no >> 0x10; frame_valid = 1;")
            new = new.replace("pos.z = recvx_en09_en09_mtn23[frm];", 'if(!frame_valid || frm<0 || frm>=35) recvx_actor_source_require("en09 DG03 frame evidence required");\n    pos.z = recvx_en09_en09_mtn23[frm];')
        # Original ELF writes an unassigned f20 on two miss branches. Brain
        # discards that output, but Event can enter a later consumer directly.
        # Track definedness in the existing generation-owned expansion; never
        # publish zero/old scalar as a replacement. The MV05 caller stays strict.
        if name == "bhEne09_Brain":
            call = "bhEne09_ChkArmLen(epw, (float *)&EXP0_F(0x6C), &pos)"
            if new.count(call) != 1:
                raise ValueError("en09 Brain arm probe caller drift")
            new = new.replace(call, call[:-1] + ", 1)")
        if name == "bhEne09_MV05":
            call = "bhEne09_ChkArmLen(epw, (float *)&EXP0_F(0x6C), &v1)"
            if new.count(call) != 1:
                raise ValueError("en09 MV05 arm consumer caller drift")
            new = new.replace(call, call[:-1] + ", 0)")
        if name == "bhEne09_ChkArmLen":
            new = new.replace("NJS_VECTOR* vec)", "NJS_VECTOR* vec, int discard_undefined_miss)")
            new = new.replace("float tmp;", "float tmp = 0.0f;\n    int length_valid = 0;")
            new = new.replace("tmp = njScalor(&pos3);", "tmp = njScalor(&pos3); length_valid = 1;")
            new = new.replace("*len = tmp;", 'if(len != (float *)(epw->exp0+0x6c)) recvx_actor_source_invalid("en09 arm output owner invalid");\n    if(length_valid) {\n        recvx_actor_bandersnatch_store_arm_length(epw,tmp);\n    } else {\n        if(!discard_undefined_miss || hp) recvx_actor_source_require("en09 arm miss length evidence required");\n        recvx_actor_bandersnatch_mark_arm_length(epw,1);\n    }')
        if name == "bhEne09_Init":
            reset = "*addr++ = 0;\n        }"
            if new.count(reset) != 1:
                raise ValueError("en09 reinit scalar reset drift")
            new = new.replace(reset, reset + "\n        recvx_actor_bandersnatch_mark_arm_length(epw,0);")
        # Preserve source RHS evaluation before a real scalar definition. All
        # other reads (including MV05 compound arithmetic) require definedness
        # where the original expression reaches that operand.
        if name not in ("bhEne09_Brain", "bhEne09_ChkArmLen"):
            new = re.sub(r"EXP0_F\(0x6C\) = ([^;]+);",
                r"recvx_actor_bandersnatch_store_arm_length(epw, \1);", new)
            new = new.replace("EXP0_F(0x6C) -= 3.0f;",
                "recvx_actor_bandersnatch_store_arm_length(epw, recvx_actor_bandersnatch_arm_length(epw) - 3.0f);")
            # The one remaining address operand is the strict MV05 output.
            output = "(float *)&EXP0_F(0x6C)"
            new = new.replace(output, "RECVX_EN09_ARM_OUTPUT")
            new = new.replace("EXP0_F(0x6C)", "recvx_actor_bandersnatch_arm_length(epw)")
            new = new.replace("RECVX_EN09_ARM_OUTPUT", output)
        if name == "bhEne09_SetMtn":
            new = new.replace("float arm_len;", "float arm_len = 0.0f;\n    int arm_valid = 0;")
            new = new.replace("arm_len = arm->len;", "arm_len = arm->len; arm_valid = 1;")
            new = new.replace("if (frm == 0)", 'if(!arm_valid) recvx_actor_source_require("en09 arm table evidence required");\n        if (frm == 0)')
        for table, field, bound in (("Mode0", "mode0", 6), ("MoveType", "type", 11), ("BrainMode2", "mode2", 12), ("MoveMode2", "mode2", 15), ("NageMode2", "mode2", 2), ("DamageMode2", "mode2", 11), ("DieMode2", "mode2", 1)):
            call = "recvx_en09_bhEne09_" + table + "[epw->" + field + "](epw);"
            new = new.replace(call, 'if(epw->' + field + '>=' + str(bound) + ') recvx_actor_source_invalid("en09 ' + table + ' index invalid");\n    ' + call)
        # Shared record adaptations (including call-local tree spans) must
        # enter this complete-body inverse, not just the emitted source hash.
        new = record(name, old, new)
        spans = []
        for tag, a, b, c, d in actor_opcodes(old, new):
            if tag != "equal":
                spans.append(dict(source_start=a, source_end=b, generated_start=c, generated_end=d, source=old[a:b], generated=new[c:d]))
        inverse = new
        for span in reversed(spans):
            a, b = span["generated_start"], span["generated_end"]
            assert inverse[a:b] == span["generated"]
            inverse = inverse[:a] + span["source"] + inverse[b:]
        assert inverse == old
        receipts[-1].update(complete=name not in empty, source_file="src/ps2/veronica/prog/en09.c", inverse_matches_source=True, adaptation_spans=spans,
            classification="source-authored-empty-excluded" if name in empty else "complete-source-production-wired",
            caller="bhControlEnemy ID9 -> bhEne09 / original Bandersnatch dispatch", owner="live BH_PWORK; 124-byte scalar and generation-owned native collision references")
    parts.append("""int recvx_bandersnatch_damage_tables(COMBWEP_WORK **w,size_t *wn,COMBJOINT_WORK **j,size_t *jn) {
        *w=recvx_en09_CombWepTbl; *wn=sizeof(recvx_en09_CombWepTbl)/sizeof(**w);
        *j=recvx_en09_CombJointTbl; *jn=sizeof(recvx_en09_CombJointTbl)/sizeof(**j); return 0;
    }""".replace("\n+", "\n"))
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC\n#undef EXP0_C\n#undef lcmat")
