"""Adopt the reached event/direct-slot enemy sound family, not its manager."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract
from source_inputs import source_pin


def adapt(old, replacements):
    new = old
    for before, after in replacements:
        if new.count(before) != (13 if before == "bhScePtr" else 1):
            raise ValueError("Enemy event source drift: " + repr((before, new.count(before))))
        new = new.replace(before, after)
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                  source=old[i:j], adapted=new[a:b])
             for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("Enemy event inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("Enemy event inverse differs")
    return new, spans


def main():
    if source_pin() != PIN:
        raise ValueError("Review enemy event source before changing the PS2 pin")
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    families = [
        ("event.c", "bhEneSeOn", "event_enemy_sound.inc", [
            ("unsigned int bhEneSeOn()", "static int source_bhEneSeOn(RecvxEventRuntime *r, const unsigned char **cursor)"),
            ("NJS_VECTOR pPos;", "float pPos[3];"),
            ("BH_PWORK* epw;", "float node_position[3];"),
            ("ETTY_WORK* enep; // not from DWARF", "int admission;"),
            *[("v%d = *bhScePtr;" % i,
               "if (!fits(r, (uint32_t)(bhScePtr - r->data), 1)) return -1;\n    v%d = *bhScePtr;" % i)
              for i in range(3)],
            ("v3 = *(unsigned short*)bhScePtr;",
             "if (!fits(r, (uint32_t)(bhScePtr - r->data), 2)) return -1;\n    v3 = (int)read16(bhScePtr);"),
            ("enep = &rom->enep[v1];\n    epw = &ene[enep->wrk_no];",
             "admission = event_enemy_local_position(r, (unsigned)v1, (unsigned)v2, node_position);\n    if (admission) return admission;"),
            *[("pPos.%s = epw->mlwP->objP[v2].pos[%d];" % (axis, i),
               "pPos[%d] = node_position[%d];" % (i, i)) for i, axis in enumerate("xyz")],
            ("CallEnemySe(v0, &pPos, v3);",
             "admission = r->play_enemy_se ? r->play_enemy_se(r->play_enemy_se_context, (unsigned)v0, pPos, (unsigned)v3) : -1;\n    if (admission) return admission == -2 ? -1 : -2;"),
            ("bhScePtr", "(*cursor)"),
        ]),
        ("sdfunc.c", "CallEnemySe", "direct_enemy_sound.inc", [
            ("void CallEnemySe(int SlotNo, NJS_POINT3* pPos, int SeNo)",
             "static int source_CallEnemySe(RecvxGameSoundContext *sound, int SlotNo, const float pPos[3], int SeNo)"),
            ("SeNo = (SeNo & 0xFFFF00FF) | 0x300;", "SeNo = (int)(((uint32_t)SeNo & 0xFFFF00FFu) | 0x300u);"),
            ("SetupSeGenericParm(SlotDef[SlotNo], SeNo, pPos, 1, GsSlotInfoSe[SlotDef[SlotNo]].Flag);",
             "if (recvx_game_sound_source_setup(sound, SlotDef[SlotNo], SeNo, pPos, GsSlotInfoSe[SlotDef[SlotNo]])) return -1;"),
            ("GsSlotInfoSe[SlotDef[SlotNo]].Flag & 0x2", "GsSlotInfoSe[SlotDef[SlotNo]] & 0x2"),
            ("RequestInfo.Volume += Room_SoundEnv.VolEnemySe;",
             "RequestInfo.Volume = (char)(uint8_t)((int)RequestInfo.Volume + (int)Room_SoundEnv.VolEnemySe);"),
            ("ExPlaySe(&RequestInfo);", "return recvx_source_ex_play_se(&RequestInfo);"),
        ]),
    ]
    out = WORKSPACE / "source/build/generated"
    evidence, patches = [], []
    for filename, symbol, output, replacements in families:
        old = extract(source("src/ps2/veronica/prog/" + filename), symbol)
        new, spans = adapt(old, replacements)
        (out / output).write_text(notice + new + "\n", encoding="utf-8")
        evidence.append(dict(function=symbol, source_file=filename, complete=True,
                             source_sha256=hashlib.sha256(old.encode("utf-8")).hexdigest(),
                             generated_sha256=hashlib.sha256(new.encode("utf-8")).hexdigest(),
                             output=output, reversible_spans=spans, inverse_matches_source=True))
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                       fromfile=filename + ":" + symbol, tofile=output, n=100000))
    (out / "event_enemy_sound.patch").write_text("".join(patches), encoding="utf-8")
    (out / "event_enemy_sound.json").write_text(json.dumps(dict(
        upstream=PIN, functions=evidence,
        caller="bhScenarioJmpT opcode79; RM3100 event9 task2 EVT+253a",
        owner="live BH_PWORK.mlwP.objP node pose -> existing RequestInfo/SeInfo/SHOT slots0..5; no EnemyInfo request publication",
        lifetime="call-local pose copy, source prefix/session refusal receipt and existing room/session GPU-first retirement",
        registration="two complete adopted identities, historical named census unavailable; no additive B/P/M claim"
    ), indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
