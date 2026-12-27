"""Generate the production bhControlPlayerPad owner from the pinned PS2 body."""
from project_paths import WORKSPACE
from source_inputs import source_pin

from pathlib import Path
import difflib
import hashlib
import json
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/generate"))
from make_pad_source import PIN, UP, function, source  # noqa: E402


def main() -> None:

    if source_pin() != PIN:
        raise ValueError("Review player pad source before updating upstream")
    original = function(source("src/ps2/veronica/prog/player.c"), "bhControlPlayerPad")
    adapted = original
    replacements = [
        ("void bhControlPlayerPad()", "static void source_bhControlPlayerPad(RecvxPlayerPadState *state, uint32_t pad_on, uint32_t pad_old)"),
        ("plp->flg", "state->flags"),
        ("plp->stflg", "state->status_flags"),
        ("plp->mode1", "state->mode1"),
        ("plp->mode2", "state->mode2"),
        ("plp->mode3", "state->mode3"),
        ("sys->pad_on", "pad_on"),
        ("sys->pad_old", "pad_old"),
        ("sys->st_flg", "state->system_flags"),
    ]
    for before, after in replacements:
        if before not in adapted:
            raise ValueError(f"player pad source drift: {before}")
        adapted = adapted.replace(before, after)
    if "plp->" in adapted or "sys->" in adapted:
        raise ValueError("unadapted player pad owner field")
    generated = "/* Generated from pinned PS2 player.c; do not edit. */\n" + adapted + "\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "player_pad_owner.inc").write_text(generated, encoding="utf-8", newline="\n")
    patch = "".join(difflib.unified_diff(
        original.splitlines(keepends=True), adapted.splitlines(keepends=True),
        fromfile="player.c:bhControlPlayerPad", tofile="player_pad_owner.inc:source_bhControlPlayerPad"))
    (out / "player_pad_owner.patch").write_text(patch, encoding="utf-8", newline="\n")
    manifest = {
        "upstream_pin": PIN,
        "source": "deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c",
        "function": "bhControlPlayerPad",
        "generated_symbol": "source_bhControlPlayerPad",
        "classification": "complete",
        "original_sha256": hashlib.sha256(original.encode()).hexdigest(),
        "adapted_sha256": hashlib.sha256(adapted.encode()).hexdigest(),
        "replacements": [{"from": before, "to": after} for before, after in replacements],
        "owner": "RecvxPlayerPadState",
        "caller": "recvx_player_basic_input_step / recvx_player_basic_frame",
        "partial_writes": "source field writes are direct and visible before later caller services",
    }
    (out / "player_pad_owner.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
