"""Verify or explicitly restore the ignored, pinned production source inputs.

The default/--check mode is offline. --fetch downloads missing files only; it
never replaces existing bytes and is not invoked by CMake or source generators.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import tempfile
import urllib.parse
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
MAX_SOURCE_BYTES = 32 * 1024 * 1024


def checked_path(relative, owner):
    """Accept plain repository paths inside one owner, with no link traversal."""
    if not isinstance(relative, str) or not relative or "\\" in relative:
        raise ValueError(f"Invalid recovery path: {relative!r}")
    parts = PurePosixPath(relative)
    if (parts.is_absolute() or any(p in ("", ".", "..") for p in relative.split("/"))
            or any(":" in p or "\0" in p for p in parts.parts)):
        raise ValueError(f"Invalid recovery path: {relative!r}")
    path = ROOT.joinpath(*parts.parts)
    if not path.resolve().is_relative_to(owner.resolve()):
        raise ValueError(f"Recovery path escaped its owner: {relative}")
    for node in (path, *path.parents):
        if node == ROOT.parent:
            break
        try:
            info = node.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Recovery does not traverse links/reparse points: {node}")
    return path


def read_json(relative):
    return json.loads(checked_path(relative, ROOT / "deps/manifests").read_text(
        encoding="utf-8-sig"))


def git_blob(data):
    data = data.replace(b"\r\n", b"\n")
    return hashlib.sha1(b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest()


def validate_bytes(item, data):
    if hashlib.sha256(data).hexdigest() != item["sha256"]:
        raise ValueError(f"Source SHA-256 mismatch: {item['path']}")
    if item.get("pin_blob") and git_blob(data) != item["pin_blob"]:
        raise ValueError(f"Source Git blob mismatch: {item['path']}")


def source_url(repository, commit, upstream_path):
    match = re.fullmatch(r"https://github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+)",
                         repository)
    if not match or not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("Recovery requires a fixed GitHub repository and commit")
    # Validate remote paths independently of local destination paths.
    if (not isinstance(upstream_path, str) or "\\" in upstream_path
            or any(p in ("", ".", "..") or ":" in p for p in upstream_path.split("/"))):
        raise ValueError(f"Invalid upstream source path: {upstream_path!r}")
    return (f"https://raw.githubusercontent.com/{match[1]}/{match[2]}/{commit}/"
            + urllib.parse.quote(upstream_path, safe="/"))


def load_inputs():
    recovery = read_json("deps/manifests/source-recovery.json")
    sources = read_json("deps/manifests/source-inputs.json")
    if recovery.get("schema") != 1:
        raise ValueError("Unsupported recovery manifest schema")
    registered = {row["name"]: row for row in sources["sources"]}
    items = []
    for group in recovery["source_groups"]:
        record = registered[group["name"]]
        manifest = read_json(group["files_manifest"])
        expected_commit = record.get("nested_commit", record["commit"])
        if (group["commit"] != expected_commit or manifest["commit"] != expected_commit
                or group["root"] != record.get("files_root", record["root"])
                or group["files_manifest"] != record["files_manifest"]):
            raise ValueError(f"Source recovery identity drift: {group['name']}")
        if record.get("nested_commit"):
            if (group.get("parent_commit") != record["commit"]
                    or manifest.get("parent_commit") != record["commit"]):
                raise ValueError("Enhanced parent/nested source identity drift")
        elif group["repository"] != record["repository"]:
            raise ValueError("Source recovery repository drift")
        for row in manifest["files"]:
            if row.get("matches_pin") is not True:
                raise ValueError("Recovery requires verified pinned file identities")
            items.append(dict(path=group["root"] + "/" + row["path"],
                              sha256=row["sha256"], pin_blob=row["pin_blob"],
                              encoding=group["encoding"], repository=group["repository"],
                              commit=group["commit"], upstream_path=row["path"]))
    for row in recovery["extra_files"]:
        item = dict(row)
        if item["path"].startswith("deps/sources/recvx-enhanced-port/"):
            source = registered["recvx-enhanced-port"]
        elif item["path"].startswith("deps/sources/fidelityfx-fsr1/"):
            source = registered["fidelityfx-fsr1"]
        else:
            raise ValueError("Unregistered ancillary source owner")
        if item["commit"] != source["commit"] or item["repository"] != source["repository"]:
            raise ValueError("Ancillary source recovery identity drift")
        items.append(item)
    items.extend(dict(row, encoding="identity") for row in recovery["local_receipts"])
    seen = set()
    for item in items:
        checked_path(item["path"], ROOT / "deps/sources")
        identity = item["path"].casefold()
        if identity in seen or not re.fullmatch(r"[0-9a-f]{64}", item["sha256"]):
            raise ValueError("Duplicate recovery path or malformed SHA-256")
        seen.add(identity)
        if item.get("pin_blob") and not re.fullmatch(r"[0-9a-f]{40}", item["pin_blob"]):
            raise ValueError("Malformed pinned Git blob")
        if item["encoding"] != "identity":
            raise ValueError("Unsupported source byte adaptation; review exact metadata first")
        if "utf8" in item:
            validate_bytes(item, item["utf8"].encode("utf-8"))
        else:
            item["url"] = source_url(item["repository"], item["commit"], item["upstream_path"])
    return items


def require_raw_https(url):
    parts = urllib.parse.urlsplit(url)
    if (parts.scheme != "https" or parts.hostname != "raw.githubusercontent.com"
            or parts.port not in (None, 443) or parts.username or parts.password):
        raise ValueError("Recovery only permits HTTPS raw.githubusercontent.com URLs")


class SourceRedirectHandler(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        require_raw_https(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def acquire(item, opener):
    if "utf8" in item:
        return item["utf8"].encode("utf-8")
    require_raw_https(item["url"])
    request = urllib.request.Request(item["url"], headers={"User-Agent": "recvx-native-source-recovery/1"})
    with opener.open(request, timeout=30) as response:
        require_raw_https(response.geturl())
        data = response.read(MAX_SOURCE_BYTES + 1)
    if len(data) > MAX_SOURCE_BYTES:
        raise ValueError(f"Source exceeds recovery size limit: {item['path']}")
    return data


def publish_missing(item, data):
    """Publish a verified temporary file without replacing a concurrent file."""
    path = checked_path(item["path"], ROOT / "deps/sources")
    path.parent.mkdir(parents=True, exist_ok=True)
    checked_path(item["path"], ROOT / "deps/sources")
    descriptor, temporary = tempfile.mkstemp(prefix=".recvx-source-", dir=path.parent)
    temporary = Path(temporary)
    try:
        with os.fdopen(descriptor, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        checked_path(item["path"], ROOT / "deps/sources")
        try:
            if os.name == "nt":
                # Windows rename fails if the destination already exists.
                os.rename(temporary, path)
            else:
                # Same-filesystem temporary link gives exclusive atomic publication.
                os.link(temporary, path)
        except FileExistsError:
            validate_bytes(item, path.read_bytes())
    finally:
        temporary.unlink(missing_ok=True)
    checked_path(item["path"], ROOT / "deps/sources")
    validate_bytes(item, path.read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="verify local inputs without network (default)")
    mode.add_argument("--fetch", action="store_true", help="explicitly restore missing pinned inputs")
    args = parser.parse_args()
    items = load_inputs()
    missing = []
    for item in items:
        path = checked_path(item["path"], ROOT / "deps/sources")
        if path.exists():
            validate_bytes(item, path.read_bytes())
        else:
            missing.append(item)
    if not missing:
        print(f"Verified {len(items)} pinned source inputs; no changes.")
        return 0
    if not args.fetch:
        for item in missing:
            print("Missing: " + item["path"])
        print(f"{len(missing)} input(s) missing; explicitly use --fetch to restore.")
        return 1
    # Verify the entire missing set before publishing any file. Existing rejected
    # files stop above, and a concurrent publication is never overwritten.
    opener = urllib.request.build_opener(SourceRedirectHandler())
    pending = []
    for item in missing:
        data = acquire(item, opener)
        validate_bytes(item, data)
        pending.append((item, data))
    for item, data in pending:
        publish_missing(item, data)
    print(f"Restored {len(pending)} missing inputs; verified {len(items)} pinned inputs.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError) as error:
        raise SystemExit(f"Source recovery failed: {error}") from error
