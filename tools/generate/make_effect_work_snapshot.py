"""Adopt original event70/71 and effect work image order, with typed x64 copies."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract
from source_inputs import source_pin


def adapt(old, replacements):
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("Effect snapshot drift: " + repr((before, new.count(before))))
        new = new.replace(before, after)
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
                  source=old[i:j], adapted=new[a:b])
             for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("Effect snapshot inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("Effect snapshot inverse differs")
    return new, spans


def main():
    if source_pin() != PIN:
        raise ValueError("Review original snapshot family before changing source pin")
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    event, work, evidence, patches = [], [], [], []
    for symbol in ("bhEffPush", "bhEffPop", "bhPushEffectWork", "bhPopEffectWork"):
        filename = "event.c" if symbol.startswith("bhEff") else "effect.c"
        old = extract(source("src/ps2/veronica/prog/" + filename), symbol)
        if symbol.startswith("bhEff"):
            restore = int(symbol == "bhEffPop")
            call = "bhPopEffectWork();" if restore else "bhPushEffectWork();"
            replacements = [
                ("unsigned int " + symbol + "()", "static int source_" + symbol + "(RecvxEventRuntime *r,const unsigned char **cursor)", 1),
                ("bhScePtr", "(*cursor)", 1),
                (call, "if(!r->effect_work_snapshot || r->effect_work_snapshot(r->effect_work_snapshot_context," + str(restore) + ")) return -2;", 1),
            ]
            output = "event_effect_snapshot.inc"
        else:
            pop = symbol == "bhPopEffectWork"
            replacements = [
                (("void " if pop else "int ") + symbol + "()", ("static void " if pop else "static int ") + "source_" + symbol + "(RecvxMonitorEffectImage *s)", 1),
                ("(int)&sys->ob_nlgn - (int)&sys->ef_poln", "0x4830", 1 if pop else 2),
            ]
            if not pop:
                replacements += [
                    ("sys->ef_psp = (unsigned char*)((unsigned int)(sys->memp + 3) & ~0x3);", "if(monitor_effect_image_scratch(s,pssz)) return -1;", 1),
                    ("(unsigned int)&sys->ef_psp[pssz] >= (unsigned int)sys->endp", "s->scratch == NULL", 1),
                    ("sys->ef_psp = NULL;", "s->scratch = NULL;", 1),
                    ("njMemCopy4(sys->ef_psp, eff, 0x27000);", "if(monitor_effect_image_copy(s,RECVX_EFFECT_IMAGE_SAVE_WORK,0x27000)) return -1;", 1),
                    ("njMemCopy4(sys->ef_psp + 0x9C000, &sys->ef_poln, (unsigned int)nb / 4);", "if(monitor_effect_image_copy(s,RECVX_EFFECT_IMAGE_SAVE_QUEUES,(unsigned int)nb / 4)) return -1;", 1),
                ]
            else:
                replacements += [
                    ("sys->ef_psp", "s->scratch", 3),
                    ("njMemCopy4(eff, s->scratch, 0x27000);", "if(monitor_effect_image_copy(s,RECVX_EFFECT_IMAGE_RESTORE_WORK,0x27000)) return;", 1),
                    ("njMemCopy4(&sys->ef_poln, s->scratch + 0x9C000, (unsigned int)nb / 4);", "if(monitor_effect_image_copy(s,RECVX_EFFECT_IMAGE_RESTORE_QUEUES,(unsigned int)nb / 4)) return;", 1),
                ]
            output = "effect_work_snapshot.inc"
        new, spans = adapt(old, replacements)
        (event if output.startswith("event") else work).append(new)
        evidence.append(dict(function=symbol, source_file=filename, complete=True,
                             source_sha256=hashlib.sha256(old.encode("utf-8")).hexdigest(),
                             adapted_sha256=hashlib.sha256(new.encode("utf-8")).hexdigest(),
                             output=output, reversible_spans=spans, inverse_matches_source=True))
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                       fromfile=filename + ":" + symbol, tofile=output, n=100000))
    out = WORKSPACE / "source/build/generated"
    for name, bodies in (("event_effect_snapshot.inc", event), ("effect_work_snapshot.inc", work)):
        (out/name).write_text(notice + "\n\n".join(bodies) + "\n", encoding="utf-8")
    (out/"effect_work_snapshot.patch").write_text("".join(patches), encoding="utf-8")
    (out/"effect_work_snapshot.json").write_text(json.dumps(dict(
        upstream=PIN, functions=evidence,
        caller="bhScenarioJmpT70/71; RM3100 task2 EVT+a94/a96",
        owner="Monitor single room/arena image; full adopted source/native512 work and displaced payload; retained queues/CPU values",
        portability="guest0xa0830 charge independent of native image; source work copy before queue copy; same live pointer owners; no RNG/yk_ct/screen/GPU rollback",
        boundaries="arena overwrite, foreign owner and intervening actor claim required; full original12-list representation and arbitrary delayed draw parity remain open",
        registration="four complete source bodies with narrow typed services; historical census unavailable, no additive B/P/M claim"
    ), indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
