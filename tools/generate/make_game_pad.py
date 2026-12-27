"""Generate pinned game-level pad tables and original task/conversion bodies."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract, replace_checked


def main():
    if (
        source_pin()
        != PIN
    ):
        raise ValueError("Game pad pin changed")
    text = source("src/ps2/veronica/prog/pad.c")
    tables = []
    for name in [
        "pad_tab_a",
        "pad_tab_b",
        "pad_tab_c",
        "pad_tab_d",
        "pad_type",
        "pdm_mes",
        "pdm_palmes",
    ]:
        tables.append(
            re.search(r"^(?:const )?unsigned (?:int|short)\*?\s*" + name + r"\[.*?;", text, re.M)[0]
        )
    original = extract(text, "bhSetPad")
    body = replace_checked(original, "sys->keytype = sys->pdm_keytpb;",
                           "sys->keytype = (char)sys->pdm_keytpb;")
    # Monitor validates the logical extent and terminator. Keep cursor advance,
    # pad conversion, Start, fades and retirement in the original source.
    body = replace_checked(body, "pon = *(unsigned int*)sys->pdm_pd;",
                           "memcpy(&pon, sys->pdm_pd, sizeof(pon));")
    body = replace_checked(body, "unsigned int argb;",
                           "/* Localized labels are submitted by the room presenter. */")
    begin = body.index("sys->mes_tp = pdm_mes;")
    end = body.index(";", body.index("bhDispMessageEx(320.0f - (bhMesLen(pdm_palmes)", begin)) + 1
    labels = body[begin:end]
    if labels.count("bhDispMessageEx(") != 3 or "njSin((sys->eor_ct & 0xF) * 2048)" not in labels:
        raise ValueError("PDM label source drift")
    body = replace_checked(body, labels,
        "sys->pdm_alpha = (unsigned)(128.0f + 127.0f * sinf((float)(sys->eor_ct & 15) * 0.19634954084936207f));")
    task = extract(source("src/ps2/veronica/prog/system.c"), "bhSysCallPad")
    if task.count("bhSetPad();") != 1:
        raise ValueError("Pad task call drift")
    adapted = task.replace("bhSetPad();", "recvx_game_pad_set();")
    adapted = replace_checked(adapted, "sys->sp_flg = ~0x0;", "sys->sp_flg = ~0u;")
    output = WORKSPACE / "source/build/generated"
    output.mkdir(parents=True, exist_ok=True)
    (output / "game_pad.c").write_text(
        '#include "game_pad_host.h"\n#include <math.h>\n#include <string.h>\n' + "\n".join(tables) + "\n" + body + "\n" + adapted + "\n",
        encoding="utf-8",
        newline="\n",
    )
    evidence = {
        "upstream": PIN,
        "bhSetPad_original_sha256": hashlib.sha256(original.encode()).hexdigest(),
        "bhSetPad_generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
        "task_original_sha256": hashlib.sha256(task.encode()).hexdigest(),
        "task_generated_sha256": hashlib.sha256(adapted.encode()).hexdigest(),
        "tables_sha256": hashlib.sha256("\n".join(tables).encode()).hexdigest(),
        "adaptation": "Bounded PDM memcpy, original pulse for localized presenter, explicit byte store and unsigned all-bits mask",
    }
    (WORKSPACE / "source/build/reports/data/game_pad_source.json").write_text(
        json.dumps(evidence, indent=2) + "\n", encoding="utf-8", newline="\n"
    )
    (WORKSPACE / "source/build/reports/game_pad_changes.diff").write_text(
        "".join(difflib.unified_diff(
            (original + "\n").splitlines(True), (body + "\n").splitlines(True),
            fromfile="upstream/bhSetPad", tofile="host/bhSetPad")) + "".join(
            difflib.unified_diff(
                (task + "\n").splitlines(True),
                (adapted + "\n").splitlines(True),
                fromfile="upstream/bhSysCallPad",
                tofile="host/bhSysCallPad",
            )
        ),
        encoding="utf-8",
        newline="\n",
    )
    print("Generated original pad tables and bodies with guarded forwarding and explicit conversions")


if __name__ == "__main__":
    main()
