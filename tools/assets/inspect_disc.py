"""Read-only ISO9660/AFS inventory and source-directed title header inspection.

No extraction, mounting, execution, or modification of original content. Reports
contain metadata and hashes only. Unsupported layouts fail explicitly.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
EXPECTED_ELF_SHA1 = "f6c26ed664c2de72627fea5323b0d6a931601e13"
SECTOR = 2048


def bounded(offset, size, limit):
    if offset < 0 or size < 0 or offset > limit or size > limit - offset:
        raise ValueError(f"Range {offset}+{size} exceeds {limit}")


def u32(data, offset):
    bounded(offset, 4, len(data))
    return struct.unpack_from("<I", data, offset)[0]


class Disc:
    def __init__(self, path):
        self.path = Path(path)
        self.stream = self.path.open("rb")
        self.size = self.path.stat().st_size
        self.files = {}
        try:
            if self.size % SECTOR:
                raise ValueError("Expected 2048-byte ISO sectors")
            pvd = None
            for sector in range(16, 80):
                descriptor = self.read(sector * SECTOR, SECTOR)
                if descriptor[1:7] != b"CD001\x01":
                    raise ValueError("Invalid ISO volume descriptor")
                if descriptor[0] == 255:
                    break
                if descriptor[0] == 1:
                    if pvd is not None:
                        raise ValueError("Duplicate primary volume descriptor")
                    pvd = descriptor
            else:
                raise ValueError("Missing ISO volume terminator")
            if pvd is None or pvd[128:132] != b"\x00\x08\x08\x00":
                raise ValueError("Missing PVD or unsupported sector size")
            self.volume_size = self.dual32(pvd, 80) * SECTOR
            bounded(0, self.volume_size, self.size)
            self.volume_id = pvd[40:72].decode("ascii").rstrip()
            self.directories = set()
            root = self.record(pvd[156:])
            if not root["directory"]:
                raise ValueError("ISO root is not a directory")
            self.walk(root, "", 0)
        except Exception:
            self.close()
            raise

    def close(self):
        self.stream.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def read(self, offset, size):
        bounded(offset, size, self.size)
        self.stream.seek(offset)
        data = self.stream.read(size)
        if len(data) != size:
            raise ValueError("Image truncated during read")
        return data

    def read_entry(self, entry, offset, size):
        bounded(offset, size, entry["size"])
        return self.read(entry["offset"] + offset, size)

    @staticmethod
    def dual32(data, offset):
        little = u32(data, offset)
        if little != struct.unpack_from(">I", data, offset + 4)[0]:
            raise ValueError("ISO little/big-endian field mismatch")
        return little

    def record(self, data):
        if len(data) < 34 or data[0] < 34 or data[0] > len(data):
            raise ValueError("Invalid ISO directory record")
        if not data[32] or 33 + data[32] > data[0]:
            raise ValueError("Invalid ISO identifier length")
        if data[1] or data[26] or data[27] or data[25] & ~3:
            raise ValueError("Unsupported extended/interleaved/multi-extent ISO record")
        if data[28:32] != b"\x01\x00\x00\x01":
            raise ValueError("Unsupported volume sequence")
        offset = self.dual32(data, 2) * SECTOR
        size = self.dual32(data, 10)
        bounded(offset, size, self.volume_size)
        return {
            "offset": offset,
            "size": size,
            "directory": bool(data[25] & 2),
            "name": data[33 : 33 + data[32]],
        }

    def walk(self, directory, parent, depth):
        if depth >= 32 or directory["size"] > 16 * 1024 * 1024:
            raise ValueError("Directory depth/size limit")
        key = (directory["offset"], directory["size"])
        if key in self.directories:
            raise ValueError("Directory cycle or alias")
        self.directories.add(key)
        data = self.read_entry(directory, 0, directory["size"])
        pos = 0
        while pos < len(data):
            if not data[pos]:
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            size = data[pos]
            if pos % SECTOR + size > SECTOR:
                raise ValueError("Directory record crosses sector")
            entry = self.record(data[pos : pos + size])
            pos += size
            if entry["name"] in (b"\x00", b"\x01"):
                continue
            name = entry.pop("name").decode("ascii").split(";")[0]
            if not name or name in (".", "..") or "/" in name or "\\" in name:
                raise ValueError("Invalid ISO filename")
            path = f"{parent}/{name}".lstrip("/")
            if entry.pop("directory"):
                self.walk(entry, path, depth + 1)
            else:
                if path in self.files:
                    raise ValueError("Duplicate ISO path/version")
                self.files[path] = entry

    def hashes(self, entry):
        hashes = {name: hashlib.new(name) for name in ("sha1", "sha256")}
        for offset in range(0, entry["size"], 4 * 1024 * 1024):
            data = self.read_entry(entry, offset, min(4 * 1024 * 1024, entry["size"] - offset))
            for digest in hashes.values():
                digest.update(data)
        return {name: digest.hexdigest() for name, digest in hashes.items()}

    def afs(self, entry):
        header = self.read_entry(entry, 0, 8)
        if header[:3] != b"AFS" or header[3] not in (0, 32):
            raise ValueError("Unsupported AFS signature")
        count = u32(header, 4)
        if count > 1000000:
            raise ValueError("AFS entry count exceeds limit")
        table_end = 8 + count * 8
        table = self.read_entry(entry, 8, count * 8)
        entries = []
        for i in range(count):
            offset, size = struct.unpack_from("<II", table, i * 8)
            bounded(offset, size, entry["size"])
            if size and offset < table_end:
                raise ValueError("AFS payload overlaps table")
            absolute = {"offset": entry["offset"] + offset, "size": size}
            entries.append(
                {
                    "index": i,
                    "offset": offset,
                    "size": size,
                    "sha256": self.hashes(absolute)["sha256"],
                }
            )
        return {"signature_hex": header[:4].hex(), "count": count, "entries": entries}


def title_texture(data, resource_id):
    # adv.c::AdvGetResourcePtr / AdvEasySetupTextureBasic / SetPvrInfo.
    if resource_id not in (0, 2):
        raise ValueError("Only title resources 0 and 2 are supported")
    offsets = [u32(data, i * 4) for i in range(3)]
    if offsets != sorted(set(offsets)) or offsets[0] < 32 or offsets[-1] >= len(data):
        raise ValueError("Invalid title resource offsets")
    start = offsets[resource_id]
    end = offsets[1] if resource_id == 0 else len(data)
    resource = data[start:end]
    palette, texture_offset = u32(resource, 0), u32(resource, 4)
    if texture_offset < 8:
        raise ValueError("Texture overlaps resource offset table")
    if palette:
        bounded(palette, 16, len(resource))
    bounded(texture_offset, 176, len(resource))
    texture = resource[texture_offset:]
    if texture[:8] != b"TIM2\x04\x01\x01\x00":
        raise ValueError("Unsupported title TIM2 version/format/count")
    total, clut, image, header, colors, fmt, mip, ct, it, w, h = struct.unpack_from(
        "<IIIHHBBBBHH", texture, 128
    )
    bounded(128, total, len(texture))
    if (
        header != 128
        or mip != 1
        or not w
        or not h
        or it not in (4, 5)
        or header + image + clut != total
        or image != ((w * h + 1) // 2 if it == 4 else w * h)
        or colors != (16 if it == 4 else 256)
        or clut < colors * 4
    ):
        raise ValueError("Invalid/unsupported title TIM2 picture layout")
    return {
        "resource_id": resource_id,
        "resource_offset": start,
        "texture_offset": start + texture_offset,
        "global_index": u32(texture, 8),
        "width": w,
        "height": h,
        "image_type": it,
        "image_size": image,
        "clut_size": clut,
        "clut_colors": colors,
    }


def inspect(path):
    with Disc(path) as disc:
        image_hashes = disc.hashes({"offset": 0, "size": disc.size})
        cnf = disc.files["SYSTEM.CNF"]
        if cnf["size"] > 4096:
            raise ValueError("SYSTEM.CNF exceeds inspection limit")
        config = disc.read_entry(cnf, 0, cnf["size"]).decode("ascii")
        boot = re.search(r"^BOOT2\s*=\s*cdrom0:\\([^;\r\n]+);1", config, re.MULTILINE)
        if not boot:
            raise ValueError("Unsupported BOOT2")
        boot_path = boot[1].replace("\\", "/")
        files = []
        archives = {}
        for name, entry in sorted(disc.files.items()):
            files.append({"path": name, **entry, **disc.hashes(entry)})
            if name.endswith(".AFS"):
                archives[name] = disc.afs(entry)
        elf = next(f for f in files if f["path"] == boot_path)
        match = boot_path == "SLUS_201.84" and elf["sha1"] == EXPECTED_ELF_SHA1
        title = None
        if match:
            archive = disc.files["ADV.AFS"]
            entry = archives["ADV.AFS"]["entries"][2]
            data = disc.read_entry(archive, entry["offset"], entry["size"])
            title = {
                "elf_sha1": elf["sha1"],
                "adv_entries": archives["ADV.AFS"]["count"],
                "title_size": len(data),
                "title_sha256": hashlib.sha256(data).hexdigest(),
                "textures": [title_texture(data, i) for i in (0, 2)],
            }
        return {
            "schema": 1,
            "image_name": Path(path).name,
            "image_size": disc.size,
            "volume_size": disc.volume_size,
            "volume_id": disc.volume_id,
            "image_hashes": image_hashes,
            "boot_path": boot_path,
            "system_cnf": config,
            "expected_elf_sha1": EXPECTED_ELF_SHA1,
            "baseline_elf_match": match,
            "whole_disc_authenticity": "not established; no trusted whole-disc hash supplied",
            "files": files,
            "archives": archives,
            "title_probe": title,
        }


def report(data):
    lines = [
        "# US disc content inspection",
        "",
        f"Image: `{data['image_name']}`; {data['image_size']:,} bytes.",
        f"ISO SHA-256: `{data['image_hashes']['sha256']}`.",
        f"Boot: `{data['boot_path']}`; expected ELF SHA-1 match: **{data['baseline_elf_match']}**.",
        "",
        "Matching the ELF proves the executable baseline, not that every disc asset is unmodified.",
        "All file and AFS-entry hashes/ranges are in `data/disc_inventory.json`.",
        "Read-only ISO9660 traversal; 2048-byte sectors; unsupported layouts fail explicitly.",
        f"Files: **{len(data['files'])}**; archives: **{len(data['archives'])}**; "
        f"AFS entries: **{sum(a['count'] for a in data['archives'].values())}**.",
        "",
        "| Archive | Entries | Signature hex |",
        "|---|---:|---|",
    ]
    for name, archive in data["archives"].items():
        lines.append(f"| {name} | {archive['count']} | {archive['signature_hex']} |")
    lines += [
        "",
        "Both AFS NUL and AFS space variants are accepted; upstream adx_fs.c:466 checks only AFS.",
        "No assumption that offset/size gaps or optional filename metadata are game payload.",
        "",
        "## Source-directed startup resources",
        "",
        "- Warning: SYSTEM.AFS entry 1 (font), ADV.AFS entry 0 (adv.c:1216-1245).",
        "- Logo: ADV.AFS entry 1 (adv.c:1420); startup movie MOVIE/MV_016.PSS.",
        "- Title: ADV.AFS entry 2; resources 0 and 2 (adv.c:2173-2186).",
        "- Resource lookup follows little-endian disk offsets, never native struct casts.",
        "",
        "## Title TIM2 metadata (not decoded or rendered)",
        "",
        "| Resource | Dimensions | Image type | Image bytes | CLUT bytes | Colors |",
        "|---|---|---:|---:|---:|---:|",
    ]
    if data["title_probe"]:
        for t in data["title_probe"]["textures"]:
            lines.append(
                f"| {t['resource_id']} | {t['width']} x {t['height']} | {t['image_type']} | "
                f"{t['image_size']} | {t['clut_size']} | {t['clut_colors']} |"
            )
    lines += [
        "",
        "Pixel order, palette bank selection, alpha conversion and final drawing remain unverified.",
        "This is synchronous read-only content access, not a gdFs/ADXF async compatibility shim.",
        "No game startup, movie decoding, PS2 build or PCSX2 execution is claimed.",
    ]
    return "\n".join(lines) + "\n"


def atlas_image(regions, region):
    """Resolve the two pre-migration workspace paths without rewriting sealed reports."""
    record = regions[region]
    path = Path(record["path"])
    if region not in ("usa", "jpn") or path != ROOT / "originals" / "images" / "ps2" / f"{region}.iso":
        return path
    image = ROOT / "originals/images/ps2" / f"{region}.iso"
    boot = {"usa": "SLUS_201.84", "jpn": "SLPM_650.22"}[region]
    with Disc(image) as disc:
        if (record["boot"] != boot or disc.size != record["bytes"] or boot not in disc.files
                or disc.hashes(disc.files[boot])["sha256"] != record["boot_sha256"]):
            raise ValueError(f"Atlas disc identity mismatch for {region}")
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "source/build/reports/data/disc_inventory.json")
    parser.add_argument("--report", type=Path, default=ROOT / "source/build/reports/generated/disc_analysis.md")
    args = parser.parse_args()
    if args.iso.resolve() in (args.output.resolve(), args.report.resolve()):
        parser.error("Report output must not overwrite the input image")
    data = inspect(args.iso)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    args.report.write_text(report(data), encoding="utf-8")
    print(
        json.dumps(
            {k: data[k] for k in ("image_hashes", "baseline_elf_match", "title_probe")}, indent=2
        )
    )
    if not data["baseline_elf_match"]:
        raise SystemExit(2)


if __name__ == "__main__":
    main()
