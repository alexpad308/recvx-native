"""Generate original Opening and CPU view helpers with narrow layout adaptations."""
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
        raise ValueError("Opening upstream pin changed")
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    types = source("include/ps2/veronica/prog/types.h")
    main_types = source("include/ps2/veronica/prog/main.h")
    # The actor source family is the production owner for the shared Ninja
    # work records.  Re-emitting the opening-era 32-bit pointer declarations
    # here makes monitor.c see two incompatible O_WORK/O_WRK ABIs.  Keep only
    # CAM_WORK, which is opening-specific, and include the canonical family.
    declarations = [
        re.search(r"typedef struct CAM_WORK\s*\{.*?\}\s*CAM_WORK;", main_types, re.S)[0]
    ]
    (out / "opening_types.h").write_text(
        '#pragma once\n#include "actor_source_types.h"\n' + "\n".join(declarations) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    notice = "/* AshfordFamily/recvx-decomp " + PIN + "\n" + (UP / "LICENSE").read_text() + "*/\n"
    parts = [notice + '#include "versions/ps2/runtime/opening_host.h"']
    evidence, diffs = [], []
    units = [
        ("system.c", ["bhFirstGameStart"]),
        ("objitm.c", ["bhInitObjItm"]),
        ("camera.c", ["bhInitCamera"]),
        ("bup_00.c", ["TypewriterKeepMemory"]),
        ("njplus.c", ["npSetMemory"]),
        ("ps2_NaView.c", ["njSetScreen", "njSetAspect", "njViewScreenMatrix", "njClipZ"]),
        ("ps2_NaDraw2D.c", ["CalcPs2ZbuffAB"]),
        ("ps2_NaSystem.c", ["njWaitVSync"]),
        ("ps2_NaTextureFunction.c", ["njSetPaletteMode"]),
    ]
    for path, names in units:
        text = source("src/ps2/veronica/prog/" + path)
        for name in names:
            original = extract(text, name)
            body = original
            changes = []
            if name == "CalcPs2ZbuffAB":
                body = body.replace("void CalcPs2ZbuffAB()", "void CalcPs2ZbuffAB(void)")
                changes.append("Explicit C void parameter declaration; unchanged arithmetic order")
            if name == "bhInitCamera":
                old = "npSetMemory((unsigned char*)&cam, 0x4AC, 0);"
                if body.count(old) != 1:
                    raise ValueError("Camera clear size drift")
                body = body.replace(old, "npSetMemory((unsigned char*)&cam, sizeof(cam), 0);")
                changes.append("Clear the full native CAM_WORK including widened matrix pointers")
            if name in ["bhFirstGameStart", "bhInitObjItm"]:
                if body.count("39936") != 2:
                    raise ValueError("Object pool count drift")
                body = body.replace("39936", "(32 * sizeof(O_WRK))")
                changes.append(
                    "Both object pools use32 native O_WRK elements; pair allocation with full clear"
                )
            if name == "bhFirstGameStart":
                if body.count("InitGameSoundSystem();") != 1:
                    raise ValueError("Opening sound call drift")
                body = body.replace("InitGameSoundSystem();", "recvx_opening_sound_initialize();")
                changes.append(
                    "Validate reached workspace/view state then forward to unchanged InitGameSoundSystem"
                )
                old = "*(int*)&sys->mn_mode0 = 1;"
                if body.count(old) != 1:
                    raise ValueError("Opening mode store drift")
                body = body.replace(
                    old,
                    "sys->mn_mode0 = 1;\n    sys->mn_mode1 = sys->mn_mode2 = sys->mn_mode3 = 0;",
                )
                changes.append(
                    "Replace aliased four-byte little-endian mode store with explicit fields"
                )
            if name == "bhFirstGameStart":
                body = replace_checked(body, "sys->ply_hp[i] = hp;", "sys->ply_hp[i] = (short)hp;")
                changes.append("Explicit source short store of difficulty HP160/320")
            if name == "njSetPaletteMode":
                body = replace_checked(body, "{", "{\n    (void)mode;")
                changes.append("Mark unused parameter in existing upstream empty body")
            parts.append(body)
            evidence.append(
                {
                    "name": name,
                    "source_sha256": hashlib.sha256(original.encode()).hexdigest(),
                    "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                    "changes": changes,
                }
            )
            diffs.extend(
                difflib.unified_diff(
                    (original + "\n").splitlines(True),
                    (body + "\n").splitlines(True),
                    fromfile=f"upstream/{name}",
                    tofile=f"host/{name}",
                )
            )
    (out / "opening.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    # Save workspace contains only scalar fields. Assert endpoints from the
    # pinned declaration, without using host SYS_WORK offset differences.
    assert re.search(r"unsigned int version;\s*// offset 0x7C, size 0x4", main_types)
    assert re.search(r"unsigned int save_end;\s*// offset 0x8B0, size 0x4", main_types)
    (WORKSPACE / "source/build/reports/data/opening_source.json").write_text(
        json.dumps(
            {
                "upstream": PIN,
                "functions": evidence,
                "save_workspace_bytes": 0x8B0 - 0x7C,
                "typewriter_bytes": 800,
                "object_count": 32,
                "types_sha256": hashlib.sha256("\n".join(declarations).encode()).hexdigest(),
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
        newline="\n",
    )
    (WORKSPACE / "source/build/reports/opening_changes.diff").write_text(
        "".join(diffs), encoding="utf-8", newline="\n"
    )
    print(f"Generated {len(evidence)} Opening/camera/view/depth bodies; source hashes and adaptations recorded")


if __name__ == "__main__":
    main()
