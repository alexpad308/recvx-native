"""Extract ADV fade functions and runtime structure from pinned source."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import hashlib
import json
import re

from make_pad_source import ROOT, UP, PIN, source, function, replace_checked, record_body

NAMES = [
    "GetSamurai",
    "RequestAdvFade",
    "CheckAdvFade",
    "AdvDrawFadePolygon",
    "ExecuteAdvFadeEx",
    "ExecuteAdvFade",
    "StopAdvScreenSaver",
    "ExecuteAdvScreenSaver",
]


def main():
    sha = source_pin()
    if sha != PIN:
        raise ValueError("Review ADV extraction before updating upstream")
    text = source("src/ps2/veronica/prog/adv.c")
    header = source("include/ps2/veronica/prog/adv.h")
    declaration = re.search(r"typedef struct ADV_WORK\s*\{.*?\}\s*ADV_WORK;", header, re.S)[0]
    parts = ['#include "adv_fade.h"\nADV_WORK AdvWork;']
    evidence = []
    for name in NAMES:
        original = function(text, name)
        body = original
        if name == "RequestAdvFade":
            # Match the options adapter without narrowing the switch argument.
            body = replace_checked(body, "ap->FadeType = FadeType;", "ap->FadeType = (char)FadeType;")
        parts.append(body)
        evidence.append(record_body(name, original, body))
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "adv_types.h").write_text(
        "#pragma once\n" + declaration + "\n", encoding="utf-8", newline="\n"
    )
    (out / "adv_fade.c").write_text("\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    path = WORKSPACE / "source/build/reports/data/adv_fade_source.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        json.dumps(
            {
                "upstream": sha,
                "functions": evidence,
                "runtime_type": "ADV_WORK; native pointers; never serialized",
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    print("Generated eight ADV fade/saver functions (one adapted) and runtime ADV_WORK")


if __name__ == "__main__":
    main()
