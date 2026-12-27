"""Adopt the reached complete bhEffBloodSet caller over the existing blood owner."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract
from source_inputs import source_pin


def main():
    if source_pin() != PIN:
        raise ValueError("Review blood Event source before changing the PS2 pin")
    old = extract(source("src/ps2/veronica/prog/event.c"), "bhEffBloodSet")
    new = old
    replacements = [
        ("unsigned int bhEffBloodSet()",
         "static int source_bhEffBloodSet(RecvxRoomRuntimeView *room, const unsigned char **cursor,\n"
         "    const unsigned char *end, char *error, size_t error_size)"),
        ("ETTY_WORK* enep; // not from DWARF", "int admission;"),
        ("enep = &rom->enep[v0];\n    epw = &ene[enep->wrk_no];",
         "admission = event_blood_actor(room, (unsigned)v0, &epw, error, error_size);\n"
         "    if (admission) return admission;"),
    ]
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("Blood Event source drift: " + repr(before))
        new = new.replace(before, after)
    # Guard each original read; never predecode later operands before djnt_no.
    for token, width, count in [("v0 = *bhScePtr;", 1, 2),
                                ("v1 = *bhScePtr;", 1, 2),
                                ("v2 = *bhScePtr;", 1, 2)]:
        if new.count(token) != count:
            raise ValueError("Blood Event operand drift")
        new = new.replace(token,
            "if (!event_blood_fits(bhScePtr, end, %du)) return RECVX_ROOM_TRUNCATED;\n    " % width + token)
    for bit in [1, 2, 4]:
        token = "if ((v2 & 0x%x))" % bit
        if new.count(token) != 1:
            raise ValueError("Blood Event offset drift")
        new = new.replace(token,
            "if (!event_blood_fits(bhScePtr, end, 2u)) return RECVX_ROOM_TRUNCATED;\n    " + token)
    token = "    v2 = *bhScePtr;\n\n    bhScePtr += 2;"
    if new.count(token) != 1:
        raise ValueError("Blood Event padding drift")
    new = new.replace(token, "    v2 = *bhScePtr;\n\n"
        "    if (!event_blood_fits(bhScePtr, end, 2u)) return RECVX_ROOM_TRUNCATED;\n"
        "    bhScePtr += 2;")
    new = new.replace("*(unsigned short*)bhScePtr", "event_blood_read16(bhScePtr)")
    call = "bhEne_SetBlood2(epw, v0, &ofp, (short)((short)v2 * (65536.0f / 360.0f)) + 0);"
    if new.count(call) != 1:
        raise ValueError("Blood Event callee drift")
    new = new.replace(call,
        "admission = event_blood_emit(room, epw, (unsigned char)v0, &ofp,\n"
        "        event_blood_angle(v2), error, error_size);\n    if (admission) return admission;")
    new = new.replace("return 1;", "return RECVX_ROOM_OK;").replace("bhScePtr", "(*cursor)")
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                  source=old[i:j], adapted=new[a:b])
             for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("Blood Event inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("Blood Event inverse differs")
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    out = WORKSPACE / "source/build/generated"
    (out / "event_blood_set.inc").write_text(notice + new + "\n", encoding="utf-8")
    (out / "event_blood_set.patch").write_text("".join(difflib.unified_diff(
        old.splitlines(True), new.splitlines(True), fromfile="event.c:bhEffBloodSet",
        tofile="event_blood_set.inc:source_bhEffBloodSet", n=100000)), encoding="utf-8")
    (out / "event_blood_set.json").write_text(json.dumps(dict(
        upstream=PIN, function="bhEffBloodSet", complete=True,
        source_file="event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="bhScenarioJmpT opcode4e; RM3100 task5 EVT+1be4/source5888",
        owner="actual record-to-pool allocation identity -> source BH_PWORK.djnt_no -> existing SYS.ef/source512/ID5 queues",
        scope="original progressive cursor, djnt prefix, u16 XYZ/sign/type/angle and unread final padding; existing full Blood2/005 and GPU-first retirement",
        registration="one complete adopted identity separate pending historical deduplication; no additive B/P/M claim"
    ), indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
