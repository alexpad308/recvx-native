"""Generate the shared pinned CUT triangle predicate."""
from project_paths import WORKSPACE
from source_inputs import source_pin


def main():
    from make_pad_source import ROOT, UP, PIN, source, function

    if source_pin() != PIN:
        raise ValueError("Review CUT triangle source before updating the pin")

    body = function(source("src/ps2/veronica/prog/cut.c"), "bhCheckCutAreaInnerTriangle")
    # Production shares the complete original predicate. The room adapter owns
    # RAW32 decode and admits only source triangle types1..4 before this call.
    import difflib
    import hashlib
    import json
    replacements=[
        ("int bhCheckCutAreaInnerTriangle(","static int source_cut_triangle("),
        ("CUT_WRK* ct","RoomCutTriangle* ct"),
        ("NJS_POINT3","RoomCutPoint3"),
    ]
    adapted=body
    for before,after in replacements:
        if before not in adapted:raise ValueError("CUT triangle source drift: "+before)
        adapted=adapted.replace(before,after)
    inverse=adapted
    for before,after in reversed(replacements):
        if after not in inverse:raise ValueError("CUT triangle inverse operand absent: "+after)
        inverse=inverse.replace(after,before)
    if inverse!=body:raise ValueError("CUT triangle complete-body inverse drift")
    notice="/* Pinned recvx-decomp "+PIN+"\n"+(UP/"LICENSE").read_text(encoding="utf-8")+"*/\n"
    production=notice+"#pragma warning(push)\n#pragma warning(disable:4101 4701)\n"+adapted+"\n#pragma warning(pop)\n"
    row={"function":"bhCheckCutAreaInnerTriangle","source_file":"src/ps2/veronica/prog/cut.c",
        "source_id":"ps2:src/ps2/veronica/prog/cut.c:bhCheckCutAreaInnerTriangle:197",
        "complete":True,"original_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(adapted.encode()).hexdigest(),
        "generated_symbol":"source_cut_triangle","replacements":replacements,
        "inverse_matches_source":True,
        "caller":"room_cut_contains shared by recvx_room_camera_cut_at and room_camera_at",
        "owner":"call-local typed immutable decoded CUT bounds/type; existing room resource owns raw32 input",
        "boundary":"Existing finite/bounds/type admission and RAW32 range checks retained; no persistent work, scheduling or resource submission",
        "warning_scope":"Original unused pos_3 and uninitialized illegal type paths retained; production admits only1..4, pragma local to complete body"}
    out=WORKSPACE/"source/build/generated"
    (out/"cut_area_triangle.inc").write_text(production,encoding="utf-8",newline="\n")
    (out/"cut_area_triangle.json").write_text(json.dumps({"upstream":PIN,"functions":[row]},indent=2)+"\n",encoding="utf-8",newline="\n")
    (out/"cut_area_triangle.patch").write_text("".join(difflib.unified_diff(body.splitlines(True),adapted.splitlines(True),fromfile="cut.c:bhCheckCutAreaInnerTriangle",tofile="cut_area_triangle.inc:source_cut_triangle")),encoding="utf-8",newline="\n")


if __name__ == "__main__":
    main()
