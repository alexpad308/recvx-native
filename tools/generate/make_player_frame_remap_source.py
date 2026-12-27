"""Generate pinned mixed-unit frame conversion for the production caller."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    import difflib
    import hashlib
    import json
    from make_pad_source import ROOT,UP,PIN,source,function
    if source_pin()!=PIN:
        raise ValueError("Review frame source pin")
    original=function(source("src/ps2/veronica/prog/pwksub.c"),"bhGetFrameNum")

    # Production uses the same complete source body through the existing checked
    # facade. Keep the original mixed units, integer division and clamp order.
    replacements=[
        ("int bhGetFrameNum(unsigned int fnm_old, unsigned int fnm_new, int fno_now)",
         "static int source_bhGetFrameNum(unsigned int fnm_old, unsigned int fnm_new, int fno_now, int32_t *output)"),
        ("fold = fnm_old;", "fold = (float)fnm_old;"),
        ("fnew = fnm_new;", "fnew = (float)fnm_new;"),
        ("(fno_now / 65536)", "(float)(fno_now / 65536)"),
        ("frm = (int)(fold / 100.0f) * 65536;",
         "const float scaled = fold / 100.0f;\n    if (!isfinite(scaled) || scaled < -32768.0f || scaled >= 32768.0f) return -1;\n    frm = (int)scaled * 65536;"),
        ("frm > fnm_new", "(unsigned int)frm > fnm_new"),
        ("frm = fnm_new;", "frm = (int)fnm_new;"),
        ("return frm;", "*output = frm;\n    return 0;")]
    adapted=original
    for before,after in replacements:
        if adapted.count(before)!=1:raise ValueError("Frame remap source operand drift: "+before)
        adapted=adapted.replace(before,after,1)
    inverse=adapted
    for before,after in reversed(replacements):
        if inverse.count(after)!=1:raise ValueError("Frame remap inverse operand ambiguous: "+after)
        inverse=inverse.replace(after,before,1)
    if inverse!=original:raise ValueError("Frame remap complete-body inverse drift")
    notice="/* Pinned recvx-decomp "+PIN+"\n"+(UP/"LICENSE").read_text(encoding="utf-8")+"*/\n"
    out=WORKSPACE/"source/build/generated"
    (out/"player_frame_remap.inc").write_text(notice+adapted+"\n",encoding="utf-8")
    (out/"player_frame_remap.patch").write_text("".join(difflib.unified_diff(
        original.splitlines(True),adapted.splitlines(True),fromfile="pwksub.c:bhGetFrameNum",
        tofile="player_frame_remap.inc:source_bhGetFrameNum")),encoding="utf-8")
    (out/"player_frame_remap.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhGetFrameNum","source_file":"pwksub.c","complete":True,
        "source_sha256":hashlib.sha256(original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(adapted.encode()).hexdigest(),
        "generated_symbol":"source_bhGetFrameNum","replacements":replacements,
        "inverse_matches_source":True,
        "owner":"caller-owned motion cursor; existing checked facade, no persistent work",
        "boundary":"existing nonzero count<=32767 guard; finite/range check before original cast and fixed-point multiply; failure preserves output"}]},indent=2)+"\n",encoding="utf-8")


if __name__ == "__main__":
    main()
