"""Materialize verified production inputs from local, pinned submodules."""
import json
from pathlib import Path
import subprocess

from restore_source_inputs import ROOT, checked_path, load_inputs, publish_missing, validate_bytes


def read_git(directory, *args):
    return subprocess.check_output(["git", "--no-lazy-fetch", "-C", str(directory), *args])


def main():
    manifest = ROOT / "submodules.json"
    if not manifest.is_file():
        manifest = Path(__file__).parent / "public/submodules.json"
    spec = json.loads(manifest.read_text(encoding="utf-8"))
    locations = {}
    for name, module in spec["modules"].items():
        for suffix, commit in [("", module["commit"]), ("/decomp", module.get("decomp"))]:
            if not commit:
                continue
            key = name + suffix
            directory = checked_path("deps/upstream/" + key, ROOT / "deps/upstream")
            if not (directory / ".git").exists():
                raise SystemExit(f"Initialize submodule {key} first")
            if read_git(directory, "rev-parse", "HEAD").decode().strip() != commit:
                raise SystemExit(f"Unexpected submodule revision for {key}")
            locations[key] = directory, commit

    verified = []
    for item in load_inputs():
        relative = item["path"].removeprefix("deps/sources/")
        path = checked_path(item["path"], ROOT / "deps/sources")
        if "utf8" in item:
            data = item["utf8"].encode()
        else:
            key = max((k for k in locations if relative.startswith(k + "/")), key=len)
            directory, commit = locations[key]
            if item["commit"] != commit:
                raise SystemExit(f"Source manifest and submodule disagree for {relative}")
            data = read_git(directory, "cat-file", "blob", commit + ":" + item["upstream_path"])
        validate_bytes(item, data)
        if path.exists():
            validate_bytes(item, path.read_bytes())
        else:
            verified.append((item, data))
    for item, data in verified:
        publish_missing(item, data)
    print(f"Restored {len(verified)} missing source inputs")


if __name__ == "__main__":
    main()
