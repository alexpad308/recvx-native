"""Read reviewed source snapshots with exact pin and per-file identity checks."""

import hashlib
import json
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[2]
PS2_PIN = "23bc6cb06c1b0e1093eeba0abca566dadec69a64"
ENHANCED_PIN = "3c8f8e9c8229d733ab6f558705ecfbc141c65641"
ENHANCED_SOURCE_PIN = "7ca3b204b4b9c48768f9538f61a8ad3daad4c6b3"


def _inside(relative, parent):
    parts = PurePosixPath(relative)
    if parts.is_absolute() or ".." in parts.parts or "\\" in relative:
        raise ValueError(f"Invalid source manifest path: {relative}")
    path = ROOT.joinpath(*parts.parts)
    if not path.resolve().is_relative_to(parent.resolve()):
        raise ValueError(f"Source manifest path escaped its owner: {relative}")
    for node in (path, *path.parents):
        if node == ROOT.parent:
            break
        try:
            info = node.lstat()
        except FileNotFoundError:
            continue
        if node.is_symlink() or getattr(info, "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Source snapshot links are not supported: {node}")
    return path


def _record(name):
    manifest = ROOT / "deps/manifests/source-inputs.json"
    document = json.loads(manifest.read_text(encoding="utf-8-sig"))
    records = [row for row in document["sources"] if row["name"] == name]
    if len(records) != 1:
        raise ValueError(f"Expected one registered source input: {name}")
    return records[0]


def source_pin(name="recvx-decomp"):
    row = _record(name)
    expected = {"recvx-decomp": PS2_PIN, "recvx-enhanced-port": ENHANCED_PIN}[name]
    if row["commit"] != expected:
        raise ValueError(f"Review source pin before changing {name}")
    return row["commit"]


def nested_source_pin():
    row = _record("recvx-enhanced-port")
    source_pin("recvx-enhanced-port")
    if row["nested_commit"] != ENHANCED_SOURCE_PIN:
        raise ValueError("Review enhanced nested source pin")
    return row["nested_commit"]


def source_bytes(relative, name="recvx-decomp"):
    row = _record(name)
    source_pin(name)
    manifest = _inside(row["files_manifest"], ROOT / "deps/manifests")
    files = json.loads(manifest.read_text(encoding="utf-8-sig"))
    expected_commit = nested_source_pin() if name == "recvx-enhanced-port" else source_pin(name)
    if name == "recvx-enhanced-port" and files["parent_commit"] != ENHANCED_PIN:
        raise ValueError("Review enhanced parent source pin")
    if files["commit"] != expected_commit:
        raise ValueError(f"Source file manifest commit differs: {name}")
    rows = [item for item in files["files"] if item["path"] == relative]
    if len(rows) != 1:
        raise ValueError(f"Unregistered source input: {name}/{relative}")
    item = rows[0]
    source_root = row.get("files_root", row["root"])
    root = _inside(source_root, ROOT / "deps/sources")
    path = _inside(source_root + "/" + relative, root)
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != item["sha256"]:
        raise ValueError(f"Modified source snapshot: {name}/{relative}")
    normalized = data.replace(b"\r\n", b"\n")
    blob = hashlib.sha1(b"blob " + str(len(normalized)).encode("ascii") + b"\0" + normalized).hexdigest()
    if blob != item["pin_blob"] or not item["matches_pin"]:
        raise ValueError(f"Source snapshot differs from pinned Git blob: {name}/{relative}")
    return data


def enhanced_source(relative):
    return source_bytes(relative, "recvx-enhanced-port").replace(b"\r\n", b"\n").decode("utf-8")
