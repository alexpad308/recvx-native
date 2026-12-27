"""Extract the PS2 event/morph/draw family with explicit x64 scratch ownership."""
from project_paths import WORKSPACE
from source_inputs import enhanced_source, nested_source_pin, source_pin
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def main():
    if source_pin() != PIN:
        raise ValueError("Review morph source family before changing the PS2 pin")
    event = source("src/ps2/veronica/prog/event.c")
    njplus = source("src/ps2/veronica/prog/njplus.c")
    eneset = source("src/ps2/veronica/prog/eneset.c")
    enhanced = ROOT / "deps/sources/recvx-enhanced-port"
    enhanced_pin = None
    enhanced_source_pin = None
    if enhanced.exists():
        enhanced_pin = source_pin("recvx-enhanced-port")
        if enhanced_pin != "3c8f8e9c8229d733ab6f558705ecfbc141c65641":
            raise ValueError("Review enhanced morph reference before changing its pin")
        enhanced_source_pin = nested_source_pin()
        if enhanced_source_pin != "7ca3b204b4b9c48768f9538f61a8ad3daad4c6b3":
            raise ValueError("Review enhanced decomp submodule pin")
    parts, evidence, patches, comparisons, reference_diffs = [], [], [], [], []

    def record(name, old, new, filename):
        parts.append(new)
        evidence.append({"function": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        patches.extend(difflib.unified_diff((old.rstrip() + "\n").splitlines(True), (new.rstrip() + "\n").splitlines(True),
            fromfile=filename + ":" + name, tofile="actor_morph_source.inc:" + name))
        if enhanced_pin:
            path = "src/ps2/veronica/prog/" + filename
            reference = enhanced_source(path)
            other = extract(reference, name)
            comparisons.append({"function": name, "enhanced_sha256": hashlib.sha256(other.encode()).hexdigest(),
                                "identical": other == old})
            reference_diffs.extend(difflib.unified_diff((old.rstrip() + "\n").splitlines(True), (other.rstrip() + "\n").splitlines(True),
                fromfile="ps2:" + filename + ":" + name, tofile="enhanced:" + filename + ":" + name))

    for name in ("bhCyoutenHenkeiSet", "bhCyoutenHenkeiSetEX", "bhCyoutenHenkeiStart", "bhCyoutenHenkeiStartEX"):
        old = extract(event, name)
        new = old.replace("unsigned int " + name + "()",
            "static unsigned int source_" + name +
            "(const unsigned char **cursor, BH_PWORK *work, int cnt2, int cnt3)")
        if "Set" in name:
            new = new.replace("BH_PWORK* epw;", "BH_PWORK* epw = work;")
            new = re.sub(r"ETTY_WORK\* enep;[^\n]*", "", new)
            begin = new.index("    switch (v0)")
            end = new.index("    epw->mlwP", begin)
            new = new[:begin] + "    (void)v0; (void)v1; (void)cnt2; (void)cnt3;\n\n" + new[end:]
        else:
            new = new.replace("bhCetask->work", "work").replace("bhCetask->cnt2", "cnt2").replace("bhCetask->cnt3", "cnt3")
        new = new.replace("bhScePtr", "(*cursor)").replace("*(unsigned short*)(*cursor)", "morph_u16(*cursor)")
        record(name, old, new, "event.c")

    for name in ("npPushMdlstr2", "npPopMdlstr2", "npTransform", "npCalcMorphing"):
        old = extract(njplus, name)
        new = old.replace("void " + name + "(", "static void source_" + name + "(RecvxActorMorphScratch *scratch, ")
        new = new.replace("np.mdlstr2", "scratch->saved").replace("np.vlp2", "scratch->vertices")
        if name == "npTransform":
            new = new.replace("    fp = (NJS_POINT4*)((int)fp | 0x30000000);", "    /* Host pointer: no PS2 uncached address alias. */")
            assembly = list(re.finditer(r"asm volatile\s*\{.*?\n\s*\}", new, re.S))
            if len(assembly) != 2:
                raise ValueError("Review npTransform VU assembly")
            replacements = ["""/* VU xyz lanes use separate sub/mul/add operations. w retains dp. */
            float *output = (float *)fp;
            const float *a = (const float *)sp, *b = (const float *)dp;
            for (unsigned lane = 0; lane < 8; ++lane) {
                if ((lane & 3u) == 3u) output[lane] = b[lane];
                else {
                    float difference = b[lane] - a[lane];
                    float scaled = difference * no;
                    output[lane] = scaled + a[lane];
                }
            }""", "memcpy(fp, sp, 2u * sizeof(*fp));"]
            for match, replacement in reversed(list(zip(assembly, replacements))):
                new = new[:match.start()] + replacement + new[match.end():]
        if name == "npCalcMorphing":
            new = new.replace("    njPushMatrix(NULL);", "    /* No matrix operations occur inside this source scope. */")
            new = new.replace("np.mxp[128][2] = np.mxp[128][1];", "scratch->cursor = scratch->buffer;")
            new = new.replace("(int*)np.mxp[128][2]", "(int*)scratch->cursor")
            new = new.replace("np.mxp[128][2] = (NJS_MATRIX*)((int)np.mxp[128][2] + ulSize);", "scratch->cursor += ulSize;")
            new = new.replace("npTransform(obj_a, obj_b, no, i);", "source_npTransform(scratch, obj_a, obj_b, no, i);")
            new = new.replace("    njPopMatrix(1);", "")
        record(name, old, new, "njplus.c")

    # The caller's complete morph branch, including restoration after submission.
    draw = extract(eneset, "bhDrawEnemy")
    begin = draw.index("                    if ((ep->mdflg & 0x2))")
    end = draw.index("\n                }\n", draw.index("                    else", begin))
    branch = draw[begin:end]
    body = branch.replace("npPushMdlstr2(", "source_npPushMdlstr2(scratch, ")
    body = body.replace("npCalcMorphing(", "source_npCalcMorphing(scratch, ")
    body = body.replace("npPopMdlstr2(", "source_npPopMdlstr2(scratch, ")
    body = body.replace("bhPutModel(ep);", "result = submit(context, ep);")
    parts.append("static int source_morph_draw(RecvxActorMorphScratch *scratch, BH_PWORK *ep, "
                 "RecvxActorMorphSubmit submit, void *context)\n{\n    int result;\n" + body + "\n    return result;\n}\n")
    evidence.append({"function": "bhDrawEnemy/morph-branch", "source_sha256": hashlib.sha256(branch.encode()).hexdigest()})
    patches.extend(difflib.unified_diff((branch.rstrip() + "\n").splitlines(True), parts[-1].splitlines(True),
        fromfile="eneset.c:bhDrawEnemy/morph-branch", tofile="actor_morph_source.inc:source_morph_draw"))

    notice = "/* Generated from AshfordFamily/recvx-decomp " + PIN + ".\n" + (UP / "LICENSE").read_text() + "*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "actor_morph_source.inc").write_text(notice + "\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    (out / "actor_morph_source.patch").write_text("".join(patches), encoding="utf-8", newline="\n")
    (out / "actor_morph_enhanced.patch").write_text("".join(reference_diffs), encoding="utf-8", newline="\n")
    (out / "actor_morph_source.json").write_text(json.dumps({"upstream": PIN, "functions": evidence,
        "enhanced_pin": enhanced_pin, "enhanced_source_pin": enhanced_source_pin, "enhanced_comparisons": comparisons,
        "portability": ["Explicit bounded scratch replaces np.mxp[128] out-of-bounds indexing and int pointer arithmetic",
                        "VU xyz lane sequence translated to strict float operations; equal-position branch copies source normals",
                        "PS2 uncached alias removed; no host pointer truncation",
                        "Matrix push/pop omitted around a body with no matrix operations",
                        "Set target lookup is prevalidated by the borrowing owner; no mdl_no mutation",
                        "Draw callback failure still executes source PopMdlstr2"]}, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
