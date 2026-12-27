"""Pinned CNK CPU transparent-strip control, with explicit scalar VU seams.

The complete TransSingle/Double, display-area and six-plane C bodies are reversible.
The assembly services are translated separately in cnk_strip_host.c; generated
code is included there and must never be edited by hand.
"""
from project_paths import WORKSPACE
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN
from make_title_state import extract
from source_inputs import source_bytes, source_pin

FILES = {
    "strip": "src/ps2/veronica/prog/ps2_Vu1Strip.c",
    "scissor": "src/ps2/veronica/prog/ps2_Vu1Scissor2.c",
    "vsm": "vsm/ps2_vu0.vsm",
    "vsm1": "vsm/ps2_vu1.vsm",
    "dummy": "src/ps2/veronica/prog/ps2_dummy.c",
    "view": "src/ps2/veronica/prog/ps2_NaView.c",
    "ninja_cnk": "src/ps2/veronica/prog/ps2_NinjaCnk.c",
}
# Complete source-body guards are independent of source file manifest checks.
BODY_HASHES = {
    "vu1DrawTriangleStripTransSingle": "5e72ac1041d2478b08788514af4ca63cfa01a6d16b183c553f5aa810cee51eec",
    "vu1DrawTriangleStripTransDouble": "a525e01e722e7757c0a8e2db5d244ef4561bf77446086599109fb88cc10a0a08",
    "_Check_DisplayAreaPoint": "ef8a8d5727f7c73348295de361392e8cb6fa61ee7d0fce57f981616432e35a22",
    "_Check_ScissorPlane": "667cab708eb877450f255ac9b32e17088527e179a9adb2fa9c85582b0a605e52",
}
ASM_REPLACEMENTS = [
    "cnk_init(ctx, usMode);",
    "cnk_prepare(ctx, pS, pP, 0);",
    "cnk_store_color(ctx, pS, pP);",
    "cnk_prepare(ctx, pS, pP, 0);",
    "cnk_store_color(ctx, pS, pP);",
    "cnk_prepare(ctx, pS, pP, 1);",
    "cnk_store_color(ctx, pS, pP);\n            clipflag = ctx->clipflags;",
    "cnk_color_history(ctx, pS, 0);",
    "cnk_store_color(ctx, pS, pP);",
    "cnk_color_history(ctx, pS, 0);",
    "cnk_store_color(ctx, pS, pP);",
    "cnk_color_history(ctx, pS, 0);",
    "cnk_store_color(ctx, pS, pP);",
]

def main():
    assert source_pin() == PIN
    raw = {name: source_bytes(path) for name, path in FILES.items()}
    texts = {name: value.replace(b"\r\n", b"\n").decode("utf8") for name,value in raw.items()}
    assert hashlib.sha256(raw["vsm1"]).hexdigest() == "433d34caa1abb54ec72cffd037fcc3c03ecea206d61d5d4de08e2d119258968d"
    single = texts["vsm1"].split("  SingleMain:\n", 1)[1].split("  .endmpg", 1)[0]
    for label in ("SINGLE_START:", "SINGLE_LOOP:", "_Single_DisplayAreaPoint_False:", "SINGLE_XYZ2:", "SINGLE_XYZ3:", "SINGLE_XYZ3_ONLY:"):
        assert single.count(label) == 1, label
    specs = [("strip", "_Check_DisplayAreaPoint"),
             ("scissor", "_Check_ScissorPlane"),
             ("strip", "vu1DrawTriangleStripTransDouble"),
             ("strip", "vu1DrawTriangleStripTransSingle")]
    parts, identities, patches = [], [], []
    for file_key, name in specs:
        original = extract(texts[file_key], name)
        assert hashlib.sha256(original.encode()).hexdigest() == BODY_HASHES[name], name
        adapted = original
        scalar_pairs = []
        if name == "vu1DrawTriangleStripTransDouble":
            blocks = list(re.finditer(r"asm volatile\s*\(.*?\);", adapted, re.S))
            assert len(blocks) == len(ASM_REPLACEMENTS)
            for match, replacement in reversed(list(zip(blocks, ASM_REPLACEMENTS))):
                adapted = adapted[:match.start()] + replacement + adapted[match.end():]
            before = "void vu1DrawTriangleStripTransDouble(unsigned long ulType, VU1_STRIP_BUF* pS, unsigned short usStripMax, unsigned short usMode)"
            after = "static void source_vu1DrawTriangleStripTransDouble(CnkContext *ctx, uint64_t ulType, VU1_STRIP_BUF *pS, unsigned short usStripMax, unsigned short usMode)"
        elif name == "vu1DrawTriangleStripTransSingle":
            before = "void vu1DrawTriangleStripTransSingle(unsigned long ulType, VU1_STRIP_BUF* pStripTop, unsigned short usStripMax, unsigned short usMode)"
            after = "static void source_vu1DrawTriangleStripTransSingle(CnkContext *ctx, uint64_t ulType, VU1_STRIP_BUF *pStripTop, unsigned short usStripMax, unsigned short usMode)"
            scalar_pairs = [
                ("void (*pFunc)(VU1_STRIP_BUF*, VU1_PRIM_BUF*);", "void (*pFunc)(CnkContext*, VU1_STRIP_BUF*, VU1_PRIM_BUF*);"),
                ("pFunc(pS0, pP);", "pFunc(ctx, pS0, pP);"),
                ("pFunc(pS1, pP);", "pFunc(ctx, pS1, pP);"),
                ("pFunc(pS2, pP);", "pFunc(ctx, pS2, pP);"),
                ("(0 < pS0->fNz) && (0 < pS1->fNz) && (0 < pS2->fNz)",
                 "cnk_normal_positive(ctx, pS0->fNz) && cnk_normal_positive(ctx, pS1->fNz) && cnk_normal_positive(ctx, pS2->fNz)"),
            ]
            # 与双面条带和裁剪扇共用有限乘积。保留原角点顺序和逐项逆变换检查。
            for corner in ("pS0", "pS1", "pS2"):
                for uv in ("fU", "fV"):
                    scalar_pairs.append((f"{corner}->{uv} * fIz", f"cnk_projection_product({corner}->{uv}, fIz)"))
            for source, replacement in scalar_pairs:
                assert adapted.count(source) == 1
                adapted = adapted.replace(source, replacement, 1)
        elif name == "_Check_DisplayAreaPoint":
            before = "int _Check_DisplayAreaPoint(NJS_VECTOR* vec)"
            after = "static int source_Check_DisplayAreaPoint(NJS_VECTOR *vec)"
        else:
            before = "int _Check_ScissorPlane()"
            after = "static int source_Check_ScissorPlane(CnkContext *ctx)"
        assert adapted.count(before) == 1
        adapted = adapted.replace(before, after, 1)
        # Exact whole-body inverse is recorded as original/adapted span pairs;
        # regenerate the adaptation from that exact original a second time.
        inverse = adapted.replace(after, before, 1)
        for source, replacement in reversed(scalar_pairs):
            assert inverse.count(replacement) == 1
            inverse = inverse.replace(replacement, source, 1)
        if name == "vu1DrawTriangleStripTransDouble":
            # Locate substitutions in their original order to invert repeated
            # scalar services without ambiguous str.replace ordering.
            cursor = 0; rebuilt = []
            for match, replacement in zip(blocks, ASM_REPLACEMENTS):
                at = inverse.index(replacement, cursor)
                rebuilt.append(inverse[cursor:at]); rebuilt.append(match[0]); cursor=at+len(replacement)
            rebuilt.append(inverse[cursor:]); inverse="".join(rebuilt)
        assert inverse == original, name+": inverse"
        parts.append(adapted)
        identities.append(dict(function=name,source_file=FILES[file_key],
            source_sha256=BODY_HASHES[name],adapted_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
            complete_body=True,inverse_matches_source=True,
            assembly_replacement_count=len(ASM_REPLACEMENTS) if name=="vu1DrawTriangleStripTransDouble" else 0,
            scalar_service_replacement_count=len(scalar_pairs),
            counting="complete-body identity only; production caller/consumer registration requires reviewed receipt"))
        patches.extend(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),
            fromfile=FILES[file_key]+":"+name,tofile="cnk_strip_source.c:"+name))
    notice="/* Generated from recvx-decomp at "+PIN+".\n"+(UP/"LICENSE").read_text(encoding="utf8").replace("*/","* /")+"\n*/\n"
    out=WORKSPACE/"source/build/generated";out.mkdir(parents=True,exist_ok=True)
    (out/"cnk_strip_source.c").write_text(notice+"\n\n".join(parts)+"\n",encoding="utf8",newline="\n")
    evidence=dict(upstream=PIN,source_files={FILES[k]:hashlib.sha256(v).hexdigest() for k,v in raw.items()},
        partial_vsm_adapter=dict(entry="SingleMain/MSCAL700", source_file=FILES["vsm1"],
            source_span_sha256=hashlib.sha256(single.encode()).hexdigest(), complete_body=False,
            production_adapter="native/src/versions/ps2/runtime/cnk_strip_host.c:cnk_vu1_single",
            contract="original Single display/normal/clip/fan/direct GIF order; existing host post-color seam; no VU pipeline/lighting parity"),
        functions=identities,assembly_source_labels=["InitNodeArraySet2","pColorCalcFuncTbl[0..10] post-color adapter","VU0_INIT_CALC_COLOR","VU0_CALC_COLOR","VU0_CLIP_VIEW_VOLUME","VU0_CLIP_VIEW_VOLUME_ALL","VU0_SET_NODE_ARRAY","VU0_LOAD_SCISSOR_WORKi","VU0_STORE_SCISSOR_WORK"],
        scalar_contract="CPU post-color input; VU clip history, original four-vector plane interpolation and source packet/key semantics; signed finite Q at zero/subnormal view Z, saturating finite projection products and explicit nearest-even EE conversion are portability adaptations, not hardware parity",
        unsupported="ExI/ice/1P/water and complete VU lighting are not admitted")
    (out/"cnk_strip_evidence.json").write_text(json.dumps(evidence,indent=2)+"\n",encoding="utf8",newline="\n")
    (out/"cnk_strip_portability.patch").write_text("".join(patches),encoding="utf8",newline="\n")
    print("Generated pinned CNK strip control (4 complete C bodies; counting requires production wiring)")
if __name__=="__main__": main()
