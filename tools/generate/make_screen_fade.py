"""Extract pinned gameplay fade state functions without changing their bodies."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import hashlib
import json
from make_pad_source import ROOT, UP, PIN, source, function


def main():
    revision = source_pin()
    if revision != PIN:
        raise ValueError("Review gameplay fade before upstream update")
    text = source("src/ps2/veronica/prog/screen.c")
    names = ("bhSetScreenFade", "bhControlScreenFade")
    bodies = [function(text, name) for name in names]
    output = WORKSPACE / "source/build/generated/screen_fade.c"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text('#include "title_state_host.h"\n\n' + '\n\n'.join(bodies) + '\n',
                      encoding="utf-8", newline="\n")
    report = WORKSPACE / "source/build/reports/data/screen_fade_source.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps({"upstream": revision, "functions": [
        {"name": name, "sha256": hashlib.sha256(body.encode()).hexdigest(), "body_changed": False}
        for name, body in zip(names, bodies)]}, indent=2) + '\n', encoding="utf-8")


if __name__ == "__main__":
    main()
