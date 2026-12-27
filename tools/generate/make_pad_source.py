"""Extract pinned pad bodies and types; never write inside upstream."""
from project_paths import WORKSPACE
from source_inputs import source_bytes, source_pin
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
UP = ROOT / "deps/sources/recvx-decomp"
PIN = "23bc6cb06c1b0e1093eeba0abca566dadec69a64"


def source(path):
    return source_bytes(path).replace(b"\r\n", b"\n").decode("utf-8")


def function(text, name):
    start = re.search(r"^(?:static )?(?:void|int|float)\s+" + name + r"\([^)]*\)\s*\{", text, re.M)
    if not start:
        raise ValueError(name)
    depth = 0
    for match in re.finditer(
        r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]', text[start.end() - 1 :], re.S
    ):
        if match[0] == "{":
            depth += 1
        elif match[0] == "}":
            depth -= 1
            if depth == 0:
                return text[start.start() : start.end() - 1 + match.end()]
    raise ValueError(name)


def replace_checked(body, before, after, count=1):
    if body.count(before) != count:
        raise ValueError(f"Expected {count} occurrences of {before!r} in pinned body")
    return body.replace(before, after)


def record_body(name, original, adapted):
    entry = {"function": name, "sha256": hashlib.sha256(original.encode()).hexdigest(),
             "body_changed": adapted != original}
    if adapted != original:
        entry["generated_sha256"] = hashlib.sha256(adapted.encode()).hexdigest()
    return entry


def main():
    sha = source_pin()
    if sha != PIN:
        raise ValueError("Review pad source before updating upstream")
    padman = source("src/ps2/veronica/prog/padman.c")
    sg = source("src/ps2/veronica/prog/ps2_sg_pad.c")
    evidence = []
    types = []
    for filename, names in [
        ("types.h", ["PAD_WRK"]),
        ("padman.h", ["REPEAT_INFO"]),
        ("ps2_sg_pad.h", ["PAD_WORK", "BUTTON_INFO"]),
    ]:
        text = source("include/ps2/veronica/prog/" + filename)
        for name in names:
            match = re.search(r"typedef struct " + name + r"\s*\{.*?\}\s*" + name + ";", text, re.S)
            if not match:
                raise ValueError(name)
            types.append(match[0])
    # Exact global declarations, excluding platform hardware buffers and SDK types.
    globals_ = padman[padman.index("PAD_WRK Pad[4];") : padman.index("// 100% matching!")]
    table = re.search(r"static BUTTON_INFO ButtonInfo\[5\].*?\};", sg, re.S)[0]
    parts = [
        '#include "pad_original.h"',
        globals_,
        table,
        "unsigned char Pad_rdata1[32];\nunsigned char Pad_rdata2[32];",
    ]
    for text, names in [
        (
            padman,
            [
                "InitReadKeyEx",
                "SetRepeatKeyTimer",
                "CheckSoftResetKeyFlag",
                "ClearSoftResetKeyFlag",
            ],
        ),
        (sg, ["Ps2_Read_Key", "Ps2_MakeRepeatKey", "Pad_set"]),
    ]:
        for name in names:
            original = function(text, name)
            body = original
            if name == "InitReadKeyEx":
                # Keep the original unsigned comparison. The host initializes one of four pads.
                body = replace_checked(body, "i < MaxPlayer", "i < (unsigned int)MaxPlayer")
            parts.append(body)
            evidence.append(record_body(name, original, body))
    parts.append("void recvx_pad_original_set(PAD_WORK *work) { Pad_set(work, 1); }")
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "pad_types.h").write_text(
        "#pragma once\n" + "\n\n".join(types) + "\n", encoding="utf-8", newline="\n"
    )
    (out / "pad_source.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/pad_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps(
            {
                "upstream": sha,
                "functions": evidence,
                "types": ["PAD_WRK", "REPEAT_INFO", "PAD_WORK", "BUTTON_INFO"],
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    print("Generated seven pad functions (one adapted) and four unchanged pointer-free types")


if __name__ == "__main__":
    main()
