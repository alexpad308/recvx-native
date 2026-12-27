"""Generate pinned triangle predicates for production collision callers."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    from make_pad_source import ROOT, UP, PIN, source, function
    if source_pin() != PIN:
        raise ValueError("Review collision pin")
    s = source("src/ps2/veronica/prog/hitchk.c")

    # Production reuses the complete pinned bodies with call-local typed operands.
    import difflib
    import hashlib
    import json
    production=[]
    records=[]
    for name in ("bhCheckInnerP4", "bhCheckInnerTriangle"):
        original=function(s,name)
        replacements=[("NJS_POINT2", "TrianglePoint2")]
        if name=="bhCheckInnerP4":
            replacements.append(("int bhCheckInnerP4(", "static int triangle_inner_p4("))
        else:
            replacements.extend([
                ("int bhCheckInnerTriangle(ATR_WORK* hp, NJS_POINT3* pos, float ar, float ah)",
                 "static int triangle_inner(TriangleWall* hp, TrianglePoint3* pos, float ar, float ah, float room_height)"),
                ("h = rom->h;", "h = room_height;"),
                ("bhCheckInnerP4(", "triangle_inner_p4(")])
        adapted=original
        for before,after in replacements:
            if before not in adapted:
                raise ValueError("Triangle source operand drift: "+before)
            adapted=adapted.replace(before,after)
        inverse=adapted
        for before,after in reversed(replacements):
            if after not in inverse:
                raise ValueError("Triangle inverse operand absent: "+after)
            inverse=inverse.replace(after,before)
        if inverse!=original:
            raise ValueError("Triangle complete-body inverse drift")
        production.append(adapted)
        records.append({"function":name,"source_file":"src/ps2/veronica/prog/hitchk.c",
            "complete":True,"source_sha256":hashlib.sha256(original.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(adapted.encode()).hexdigest(),
            "generated_symbol":"triangle_inner_p4" if name=="bhCheckInnerP4" else "triangle_inner",
            "replacements":replacements,"inverse_matches_source":True,
            "caller":"recvx_player_collision_triangle_contains; shared player/actor/weapon/knife collision callers",
            "owner":"call-local typed wall/position and explicit actual room height; immutable room collision input",
            "boundary":"public finite/type/id/range admission and failure output preserved; no persistent work or new scheduling"})
    notice="/* Pinned recvx-decomp "+PIN+"\n"+(UP/"LICENSE").read_text(encoding="utf-8")+"*/\n"
    out=WORKSPACE/"source/build/generated"
    (out/"player_triangle.inc").write_text(notice+"\n\n".join(production)+"\n",encoding="utf-8")
    (out/"player_triangle.json").write_text(json.dumps({"upstream":PIN,"functions":records},indent=2)+"\n",encoding="utf-8")
    patch=""
    for row,adapted in zip(records,production):
        original=function(s,row["function"])
        patch+="".join(difflib.unified_diff(original.splitlines(True),adapted.splitlines(True),
            fromfile="hitchk.c:"+row["function"],tofile="player_triangle.inc:"+row["generated_symbol"]))
    (out/"player_triangle.patch").write_text(patch,encoding="utf-8")


if __name__ == "__main__":
    main()
