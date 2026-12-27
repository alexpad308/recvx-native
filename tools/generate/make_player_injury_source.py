"""Generate pinned injury motion control over the live production owner."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    import re
    from make_pad_source import ROOT,UP,PIN,source,function
    if source_pin()!=PIN:
        raise ValueError("Review player pin")
    s=source("src/ps2/veronica/prog/player.c")
    table=re.search(r"const unsigned short PlMtnAct\[2\]\[3\]\[7\] =.*?\n};",s,re.S)[0]


    # The production lane preserves source writes on failure.
    import difflib
    import hashlib
    import json
    original=function(s,"bhCheckPlayerKegaMotion")
    frame_assignment="plp->frm_no = bhGetFrameNum(plp->mnwP[PlMtnAct[wpntp][dmlvl][num]].frm_num, plp->mnwP[PlMtnAct[wpntp][((EXP_WORK*)plp->exp0)->dmlvl][num]].frm_num, plp->frm_no);"
    replacements=[
        ("int bhCheckPlayerKegaMotion(int wpntp, int dmlvl, int num)",
         "static int source_bhCheckPlayerKegaMotion(RecvxRoomActorState *actor, RecvxPlayerActionWork *work, int32_t hp, int wpntp, int dmlvl, int num, int *changed, char *error, size_t error_size)"),
        (frame_assignment,
         "const int result = player_injury_frame(actor, PlMtnAct[wpntp][dmlvl][num], PlMtnAct[wpntp][((EXP_WORK*)plp->exp0)->dmlvl][num], error, error_size);\n        if (result) return result;"),
        ("(plp->hp >= ", "(hp >= "),
        ("plp->stflg", "work->status"),
        ("0x280000)", "0x280000u)"),
        ("((EXP_WORK*)plp->exp0)->dmlvl", "work->damage_level"),
        ("plp->mtn_no", "actor->motion_number"),
        ("plp->hokan_count", "actor->interpolation_count"),
        ("return 1;", "*changed = 1;\n        return RECVX_ROOM_OK;"),
        ("return 0;", "*changed = 0;\n    return RECVX_ROOM_OK;")]
    adapted=original
    for before,after in replacements:
        if before not in adapted:raise ValueError("Injury source operand drift: "+before)
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):
        if after not in inverse:raise ValueError("Injury inverse operand absent: "+after)
        inverse=inverse.replace(after,before)
    if inverse!=original:raise ValueError("Injury complete-body inverse drift")
    notice="/* Pinned recvx-decomp "+PIN+"\n"+(UP/"LICENSE").read_text(encoding="utf-8")+"*/\n"
    out=WORKSPACE/"source/build/generated"
    production_table=table.replace("const unsigned short PlMtnAct", "static const unsigned short PlMtnAct",1)
    (out/"player_injury.inc").write_text(notice+production_table+"\n"+adapted+"\n",encoding="utf-8")
    (out/"player_injury.patch").write_text("".join(difflib.unified_diff(
        original.splitlines(True),adapted.splitlines(True),fromfile="player.c:bhCheckPlayerKegaMotion",
        tofile="player_injury.inc:source_bhCheckPlayerKegaMotion")),encoding="utf-8")
    (out/"player_injury.json").write_text(json.dumps({"upstream":PIN,"table_sha256":hashlib.sha256(table.encode()).hexdigest(),"generated_table_sha256":hashlib.sha256(production_table.encode()).hexdigest(),"table_adaptation":"static linkage only", "functions":[{
        "function":"bhCheckPlayerKegaMotion","source_file":"player.c","complete":True,
        "source_sha256":hashlib.sha256(original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(adapted.encode()).hexdigest(),
        "generated_symbol":"source_bhCheckPlayerKegaMotion","replacements":replacements,
        "inverse_matches_source":True,
        "owner":"caller's sole actor/action work; installed immutable motion bank, no persistent scratch",
        "boundary":"argument validation first; source damage level/motion writes precede checked frame service; changed only publishes on source return; standalone API isolates failure"}]},indent=2)+"\n",encoding="utf-8")


if __name__ == "__main__":
    main()
