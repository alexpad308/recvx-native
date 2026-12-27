"""Adopt ground setters/movement over the existing task and collision owners."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract
from source_inputs import source_pin


def movement(original):
    bodies, evidence, patches = [], [], []
    for name in ["bhGrdPosMoveCSet", "bhGrdPosMoveStart"]:
        old = extract(original, name)
        replacements = [
            ("unsigned int " + name + "()", "static int source_" + name +
             "(RecvxEventRuntime *r, RecvxEventTask *task, const unsigned char **cursor)"),
            ("bhCetask->e_lgt", "task->light_points"),
        ]
        if name == "bhGrdPosMoveCSet":
            replacements += [
                ("    v0 = *bhScePtr;", "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n    v0 = *bhScePtr;"),
                ("    v1 = *bhScePtr;", "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n    v1 = *bhScePtr;"),
                ("    bhScePtr += 2;\n    bhScePtr++;",
                 "    bhScePtr += 2;\n"
                 "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n"
                 "    bhScePtr++;"),
            ]
            for sign in ["v0", "v1"]:
                for mask in ["0x1", "0x2", "0x4"]:
                    before = "    if ((" + sign + " & " + mask + "))"
                    replacements.append((before,
                        "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n" + before))
            replacements.append(("*(unsigned short*)bhScePtr", "read16(bhScePtr)"))
        else:
            replacements += [
                ("ATR_WORK* e_walp;", "RecvxRoomCollisionRecord* e_walp;\n    unsigned int wall_index;"),
                ("e_walp = rom->walp;", "e_walp = NULL;"),
                ("e_walp += *bhScePtr;", "if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n    wall_index = *bhScePtr;"),
                ("    njOverhauserSpline((float*)ips_w, (float*)ans, NULL, (1.0f / bhCetask->cnt3) * bhCetask->cnt2);",
                 "    if (!task->loop_count3) return -1;\n"
                 "    for (unsigned point = 0; point < 4; ++point)\n"
                 "        for (unsigned axis = 0; axis < 3; ++axis)\n"
                 "            if (!isfinite(ips_w[point][axis])) return -1;\n"
                 "    recvx_room_overhauser_spline((const float*)ips_w, ans,\n"
                 "        (1.0f / (float)task->loop_count3) * (float)task->loop_count2);\n"
                 "    {\n"
                 "        const int admission = event_collision_record(r, 0u, wall_index, &e_walp);\n"
                 "        if (admission) return admission;\n"
                 "    }"),
                ("e_walp->px", "e_walp->position[0]"),
                ("e_walp->py", "e_walp->position[1]"),
                ("e_walp->pz", "e_walp->position[2]"),
            ]
        replacements.append(("bhScePtr", "(*cursor)"))
        new, spans = old, []
        for before, after in replacements:
            count = new.count(before)
            if not count:
                raise ValueError(name + " source changed: " + repr(before))
            new = new.replace(before, after)
            spans.append((before, after, count))
        inverse = new
        for before, after, count in reversed(spans):
            if inverse.count(after) != count:
                raise ValueError(name + " ambiguous inverse: " + repr(after))
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError(name + " inverse mismatch")
        bodies.append(new)
        evidence.append({"function": name, "complete": True,
            "generated_symbol": "source_" + name,
            "source_sha256": hashlib.sha256(old.encode("utf-8")).hexdigest(),
            "generated_sha256": hashlib.sha256(new.encode("utf-8")).hexdigest(),
            "inverse_matches_source": True, "replacements": spans})
        patches.append("".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_ground_position.inc:source_" + name, n=100000)))
    return "\n\n".join(bodies), evidence, "\n".join(patches)


def main():
    if source_pin() != PIN:
        raise ValueError("Review ground-position source before changing the PS2 pin")
    original = source("src/ps2/veronica/prog/event.c")
    old = extract(original, "bhGrdPosSet")
    replacements = [
        ("unsigned int bhGrdPosSet()",
         "static int source_bhGrdPosSet(RecvxEventRuntime *r, const unsigned char **cursor)"),
        ("ATR_WORK* e_walp;", "RecvxRoomCollisionRecord* e_walp;"),
        ("unsigned int v0; // not from DWARF", "unsigned int wall_index;"),
        ("e_walp = rom->walp;", "e_walp = NULL;"),
        ("e_walp += *bhScePtr;",
         "if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n"
         "    wall_index = *bhScePtr;"),
        ("    bhScePtr += 2;\n\n    v1 = *bhScePtr;",
         "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n"
         "    bhScePtr += 2;\n\n"
         "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n"
         "    v1 = *bhScePtr;"),
        ("    if ((v1 & 0x1))",
         "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n"
         "    {\n"
         "        const int admission = event_collision_record(r, 0u, wall_index, &e_walp);\n"
         "        if (admission) return admission;\n"
         "    }\n"
         "    if ((v1 & 0x1))"),
        ("    if ((v1 & 0x2))",
         "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n"
         "    if ((v1 & 0x2))"),
        ("    if ((v1 & 0x4))",
         "    if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n"
         "    if ((v1 & 0x4))"),
        ("*(unsigned short*)bhScePtr", "read16(bhScePtr)"),
        ("e_walp->px", "e_walp->position[0]"),
        ("e_walp->py", "e_walp->position[1]"),
        ("e_walp->pz", "e_walp->position[2]"),
        ("bhScePtr", "(*cursor)"),
    ]
    new = old
    spans = []
    for before, after in replacements:
        count = new.count(before)
        if not count:
            raise ValueError("Ground-position source changed: " + repr(before))
        spans.append((before, after, count))
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(spans):
        if inverse.count(after) != count:
            raise ValueError("Ambiguous inverse: " + repr(after))
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Ground-position inverse does not match source")
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    move_bodies, move_evidence, move_patch = movement(original)
    (out / "event_ground_position.inc").write_text(notice + new + "\n\n" + move_bodies + "\n", encoding="utf-8")
    (out / "event_ground_position.patch").write_text("".join(difflib.unified_diff(
        old.splitlines(True), new.splitlines(True), fromfile="event.c:bhGrdPosSet",
        tofile="event_ground_position.inc:source_bhGrdPosSet", n=100000)) + "\n" + move_patch, encoding="utf-8")
    evidence = {
        "upstream": PIN, "function": "bhGrdPosSet", "source_file": "event.c",
        "complete": True, "generated_symbol": "source_bhGrdPosSet",
        "source_sha256": hashlib.sha256(old.encode("utf-8")).hexdigest(),
        "generated_sha256": hashlib.sha256(new.encode("utf-8")).hexdigest(),
        "replacements": spans, "inverse_matches_source": True,
        "caller": "bhScenarioJmpT opcode b9, including RM3100 scenario0 EVT+17c",
        "owner": "call-scoped borrow of existing mutable room collision wall record; shared original-address resolver; no copyback or retained pointer",
        "scope": "complete source XYZ branches/sign/u16 division and immediate writes; each operand checked at its read, wall admitted at first write after X bounds check; failures retain cursor and earlier axes; no flags/type/extents changes",
        "registration": "complete adopted identity1 separately evidenced; frozen historical named catalog unavailable, no additive B/P/M claim",
        "movement": move_evidence,
        "movement_caller": "bhScenarioJmpT BA/BB; RM3100 task8/event23 EVT2980 -> For354/BB wall14/Next/B9",
        "movement_owner": "existing task.light_points=e_lgt and loop_count2/3; same mutable room wall borrow; BB returns0 after ordered writes, no retained pointer",
        "movement_limits": "existing scalar room Overhauser compatibility seam; not bitwise PS2 VU proof; zero denominator/nonfinite control points malformed at spline use after consumed BB operands",
    }
    (out / "event_ground_position.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
