"""Extract a verified PS2 US or European ISO file tree into ignored originals/extracted/.

AFS archives remain intact. Existing outputs are verified, never overwritten.
Only the US baseline gets a native runtime disc_index.bin. PAL is for asset research.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import tempfile

from inspect_disc import Disc, EXPECTED_ELF_SHA1, ROOT

CHUNK = 4 * 1024 * 1024
LOCAL = ROOT / "originals/extracted"
EUR_ELF_SHA1 = "20282fb3d7bde6b243169ed56a62bb52ef072f1d"
EUR_ISO_SHA256 = "1e16620eb1a18505dc1e92a9c21da82abb5c17c723a3d7a2c59c21b5618a3624"
RESERVED = re.compile(r"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)", re.I)


def safe_parts(name):
    parts = name.split("/")
    for part in parts:
        if (
            not part
            or part in (".", "..")
            or part.endswith((".", " "))
            or any(ord(c) < 32 or c in '<>:"\\|?*' for c in part)
            or RESERVED.match(part)
        ):
            raise ValueError(f"Unsafe Windows path: {name!r}")
    return parts


def no_links(path):
    """Reject symlinks and Windows junction/reparse points, including ancestors."""
    for node in (path, *path.parents):
        try:
            info = node.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Links/reparse points are not supported: {node}")


def file_hash(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while data := stream.read(CHUNK):
            digest.update(data)
    return digest.hexdigest()


def inventory(disc, *, europe=False):
    name = "SLES_503.06" if europe else "SLUS_201.84"
    elf_sha1 = EUR_ELF_SHA1 if europe else EXPECTED_ELF_SHA1
    boot = disc.files.get(name)
    if not boot or disc.hashes(boot)["sha1"] != elf_sha1:
        raise ValueError(f"Boot ELF does not match the supported {name} baseline")
    cnf = disc.files.get("SYSTEM.CNF")
    if not cnf or cnf["size"] > 4096:
        raise ValueError("Missing/oversized SYSTEM.CNF")
    config = disc.read_entry(cnf, 0, cnf["size"]).decode("ascii")
    if not re.search(rf"^BOOT2\s*=\s*cdrom0:\\{re.escape(name)};1\s*$", config, re.M):
        raise ValueError("Unexpected SYSTEM.CNF boot path")
    image_sha256 = disc.hashes({"offset": 0, "size": disc.size})["sha256"]
    if europe and image_sha256 != EUR_ISO_SHA256:
        raise ValueError("Expected the SLES_503.06 European retail image")
    seen = set()
    files = []
    for name, entry in sorted(disc.files.items()):
        parts = safe_parts(name)
        key = name.casefold()
        if key in seen:
            raise ValueError(f"Case-insensitive path collision: {name}")
        seen.add(key)
        for i in range(1, len(parts)):
            if "/".join(parts[:i]).casefold() in {p.casefold() for p in disc.files}:
                raise ValueError(f"File/directory collision: {name}")
        files.append({"path": name, **entry, "sha256": disc.hashes(entry)["sha256"]})
    return {
        "schema": 1,
        "image_size": disc.size,
        "image_sha256": image_sha256,
        "boot_elf_sha1": elf_sha1,
        "layout": "files/ contains original ISO paths; AFS archives are unchanged",
        "runtime": "PAL reference only" if europe else "ISO or indexed extracted-directory backend",
        "files": files,
    }


def verify(directory, expected):
    no_links(directory)
    manifest = directory / "manifest.json"
    no_links(manifest)
    recorded = json.loads(manifest.read_text(encoding="utf-8"))
    if recorded.get("runtime") == "ISO required; extracted-directory backend not yet implemented":
        recorded["runtime"] = "ISO or indexed extracted-directory backend"
    # Display filenames can change when original images are reorganized.
    # Admit that difference only under the same complete image/boot identity;
    # every other manifest field and every extracted payload remains checked.
    if recorded.get("image_name") != expected.get("image_name"):
        identity = ("image_size", "image_sha256", "boot_elf_sha1")
        if (not isinstance(recorded.get("image_name"), str) or not recorded["image_name"]
                or not isinstance(expected.get("image_name"), str) or not expected["image_name"]
                or not isinstance(expected.get("image_size"), int) or expected["image_size"] <= 0
                or not re.fullmatch(r"[0-9a-f]{64}", str(expected.get("image_sha256", "")))
                or not re.fullmatch(r"[0-9a-f]{40}", str(expected.get("boot_elf_sha1", "")))
                or any(recorded.get(key) != expected.get(key) for key in identity)):
            raise ValueError("Renamed image does not match the recorded ISO identity")
        recorded["image_name"] = expected["image_name"]
    if recorded != expected:
        raise ValueError("Existing manifest does not match the input ISO")
    for entry in expected["files"]:
        path = directory.joinpath("files", *safe_parts(entry["path"]))
        no_links(path)
        if path.stat().st_size != entry["size"] or file_hash(path) != entry["sha256"]:
            raise ValueError(f"Extracted file mismatch: {entry['path']}")


def directory_index(disc, manifest):
    """Bounded native index: original offsets plus exact final-sector tails."""
    records = sorted(manifest["files"], key=lambda entry: entry["offset"])
    table = bytearray(struct.pack("<8sIIQ", b"RVXDIR1\0", len(records), 2048, disc.size))
    tails = bytearray()
    start = 24 + 312 * len(records)
    end = 0
    for entry in records:
        name = entry["path"].encode("ascii")
        size, offset = entry["size"], entry["offset"]
        padded = (size + 2047) // 2048 * 2048
        if len(name) >= 256 or not size or offset % 2048 or offset < end:
            raise ValueError("Unsupported directory backend extent/path")
        table.extend(
            struct.pack(
                "<QQQ32s256s",
                offset,
                size,
                start + len(tails),
                bytes.fromhex(entry["sha256"]),
                name,
            )
        )
        tails.extend(disc.read(offset + size, padded - size))
        end = offset + padded
    return bytes(table + tails)


def ensure_index(directory, data, verify_only):
    path = directory / "disc_index.bin"
    no_links(path)
    if path.exists():
        if path.read_bytes() != data:
            raise ValueError("Existing directory index does not match ISO")
    elif verify_only:
        raise ValueError("Directory index missing; run extraction without --verify-only to upgrade")
    else:
        with path.open("xb") as stream:
            stream.write(data)


def extract(iso, output=None, verify_only=False, *, europe=False, staging_root=None):
    # The standalone importer supplies a new, private staging directory.
    local = LOCAL if staging_root is None else Path(staging_root).absolute()
    iso = Path(iso).resolve(strict=True)
    with Disc(iso) as disc:
        initial_stat = os.fstat(disc.stream.fileno())
        print("Validating image and hashing original files...", flush=True)
        manifest = inventory(disc, europe=europe)
        index = None if europe else directory_index(disc, manifest)
        root = "ps2/eur/sles_50306" if europe else "ps2/usa/slus_20184"
        destination = Path(output) if output else local / root / manifest["image_sha256"][:12]
        destination = Path(os.path.abspath(destination))
        no_links(local)
        no_links(destination)
        if not destination.is_relative_to(local.absolute()) or destination == local.absolute():
            raise ValueError("Output must be a child of the extraction root")
        if destination.exists():
            verify(destination, manifest)
            if index is not None:
                ensure_index(destination, index, verify_only)
            print(f"Verified existing extraction: {destination}")
            return destination
        if verify_only:
            raise ValueError(f"Extraction does not exist: {destination}")
        destination.parent.mkdir(parents=True, exist_ok=True)
        needed = sum(entry["size"] for entry in manifest["files"])
        if shutil.disk_usage(destination.parent).free < needed + 64 * 1024 * 1024:
            raise ValueError("Insufficient space for extraction plus 64 MiB reserve")
        staging = Path(
            tempfile.mkdtemp(prefix=f".{destination.name}_partial_", dir=destination.parent)
        )
        try:
            for entry in manifest["files"]:
                path = staging.joinpath("files", *safe_parts(entry["path"]))
                path.parent.mkdir(parents=True, exist_ok=True)
                digest = hashlib.sha256()
                with path.open("xb") as stream:
                    for offset in range(0, entry["size"], CHUNK):
                        data = disc.read_entry(entry, offset, min(CHUNK, entry["size"] - offset))
                        stream.write(data)
                        digest.update(data)
                if digest.hexdigest() != entry["sha256"]:
                    raise ValueError(f"ISO changed while extracting {entry['path']}")
            (staging / "manifest.json").write_text(
                json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n"
            )
            verify(staging, manifest)
            if index is not None:
                ensure_index(staging, index, False)
            final_stat = os.fstat(disc.stream.fileno())
            if (initial_stat.st_size, initial_stat.st_mtime_ns) != (
                final_stat.st_size,
                final_stat.st_mtime_ns,
            ):
                raise ValueError("ISO changed during extraction")
            if destination.exists():
                raise ValueError("Destination appeared during extraction; refusing to overwrite")
            staging.rename(destination)
        except BaseException:
            # Preserve incomplete data for diagnosis; never remove a user-selected directory.
            print(f"Incomplete extraction retained at: {staging}", flush=True)
            raise
        print(
            f"Extracted and verified {len(manifest['files'])} files / {needed:,} bytes: {destination}"
        )
        return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "iso",
        nargs="?",
        type=Path,
        help="Default: originals/images/ps2/<region>.iso",
    )
    parser.add_argument("--region", choices=("usa", "eur"), default="usa")
    parser.add_argument("--output", type=Path, help="New subdirectory inside originals/extracted/")
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    try:
        iso = args.iso or ROOT / "originals/images/ps2" / f"{args.region}.iso"
        extract(iso, args.output, args.verify_only, europe=args.region == "eur")
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"Extraction failed: {error}\n")


if __name__ == "__main__":
    main()
