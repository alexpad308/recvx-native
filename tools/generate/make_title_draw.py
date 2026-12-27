"""Generate a small original Title draw subset, with one ELF-backed call fix.

No writes to upstream. Runtime texture pointers and GS mutation stay outside this
subset at documented host interfaces. Generated bodies/diff stay in source/build/.
"""
from project_paths import WORKSPACE
from source_inputs import source_bytes, source_pin
import difflib
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
UP = ROOT / "deps/sources/recvx-decomp"
PIN = "23bc6cb06c1b0e1093eeba0abca566dadec69a64"
NAMES = [
    "SetQuadPos",
    "SetQuadUv2",
    "AdvEasyDrawTextureS",
    "AdvDwawOnePictureEx",
    "DisplayTitleBg",
    "DisplayPressStartPlate",
]


def extract(source, name):
    start = re.search(r"^void\s+" + name + r"\([^)]*\)\s*\{", source, re.M)
    if not start:
        raise ValueError("Missing function: " + name)
    tokens = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]', re.S)
    depth = 0
    for match in tokens.finditer(source, start.end() - 1):
        if match[0] == "{":
            depth += 1
        elif match[0] == "}":
            depth -= 1
            if depth == 0:
                return source[start.start() : match.end()]
    raise ValueError("Unbalanced function: " + name)


def main():
    sha = source_pin()
    if sha != PIN:
        raise SystemExit("Review Title extraction and ELF evidence before updating upstream")
    source_path = "src/ps2/veronica/prog/adv.c"
    raw = source_bytes(source_path)
    source = raw.decode("utf-8").replace("\r\n", "\n")
    parts = ['#include "title_draw.h"\n#include <string.h>\nQUAD Qtex[16];\n']
    evidence, diffs = [], []
    for name in NAMES:
        original = extract(source, name)
        body = original
        change = None
        if name == "DisplayPressStartPlate":
            old = "qp, FadeRate, 1, temp);"
            if body.count(old) != 1:
                raise SystemExit("Source drift in Press Start call")
            body = body.replace(old, "qp, temp, 1, (unsigned int)FadeRate);")
            change = "Restore PosZ/ShadowAlpha arguments verified in US ELF 0x2c3430..0x2c3444"
        parts.append(body)
        evidence.append(
            {
                "function": name,
                "source_sha256": hashlib.sha256(original.encode()).hexdigest(),
                "generated_sha256": hashlib.sha256(body.encode()).hexdigest(),
                "change": change,
            }
        )
        diffs.extend(
            difflib.unified_diff(
                original.splitlines(True),
                body.splitlines(True),
                fromfile=f"upstream/{name}",
                tofile=f"host/{name}",
            )
        )
    output = WORKSPACE / "source/build/generated/title_draw.c"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/title_draw_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps({"upstream": sha, "functions": evidence}, indent=2) + "\n", encoding="utf-8"
    )
    (WORKSPACE / "source/build/reports/title_draw_changes.diff").write_text("".join(diffs), encoding="utf-8")
    print("Generated 6 Title drawing functions: 5 unchanged, 1 ELF-backed call-site correction")


if __name__ == "__main__":
    main()
