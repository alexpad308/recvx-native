"""Convert Code Veronica PS2 saves to and from a copyable native save folder.

The native files are deliberately small wrappers around the original logical
CONFIGFILE/SAVEFILE payloads.  Keeping the source payload makes the first
implementation lossless for fields that the native runtime does not consume
yet.  PS2 card writes always use a caller supplied card image as a template;
the source card is never modified and no new card FAT or ECC layout is
invented by this tool.
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
from inspect_ps2_memory_card import (  # noqa: E402
    GAME_DIRECTORY,
    SLOT_NAMES,
    SYSTEM_FILE,
    CardFormatError,
    Ps2MemoryCard,
)

NATIVE_MAGIC = b"RECVXSV\0"
NATIVE_VERSION = 1
KIND_SYSTEM = 1
KIND_SLOT = 2
HEADER = struct.Struct("<8sIIIIII")
CONFIG_SIZE = 0x34
SAVE_SIZE = 0x838
NATIVE_SLOTS = 30


class NativeSaveError(ValueError):
    """The native save wrapper is malformed or incompatible."""


def _slot_index(slot: int) -> int:
    if not 0 <= slot < NATIVE_SLOTS:
        raise NativeSaveError(f"native slot must be between 0 and {NATIVE_SLOTS - 1}")
    return slot


def _card_offset(card: int, slot: int | None) -> int:
    if card not in (1, 2) or (slot is not None and not 0 <= slot < len(SLOT_NAMES)):
        raise NativeSaveError("PS2 card must be 1 or 2 and local slot must be 0..14")
    return (card - 1) * len(SLOT_NAMES)


def _native_name(kind: int, slot: int) -> str:
    if kind == KIND_SYSTEM:
        return "system.bin"
    if kind == KIND_SLOT:
        return f"slot{_slot_index(slot):02d}.bin"
    raise NativeSaveError(f"unknown native save kind {kind}")


def pack_native(kind: int, slot: int, payload: bytes) -> bytes:
    expected = CONFIG_SIZE if kind == KIND_SYSTEM else SAVE_SIZE if kind == KIND_SLOT else 0
    if expected == 0 or len(payload) != expected:
        raise NativeSaveError(f"unexpected payload size {len(payload)} for native save kind {kind}")
    if kind == KIND_SLOT:
        _slot_index(slot)
    source_sum = struct.unpack_from("<I", payload, len(payload) - 4)[0]
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    header = HEADER.pack(NATIVE_MAGIC, NATIVE_VERSION, kind, slot, len(payload), source_sum, crc)
    return header + payload


def unpack_native(data: bytes, expected_kind: int, expected_slot: int) -> bytes:
    if len(data) < HEADER.size:
        raise NativeSaveError("native save is shorter than its header")
    magic, version, kind, slot, length, source_sum, crc = HEADER.unpack_from(data)
    if magic != NATIVE_MAGIC or version != NATIVE_VERSION:
        raise NativeSaveError("unsupported native save wrapper")
    if kind != expected_kind or (kind == KIND_SLOT and not 0 <= slot < NATIVE_SLOTS):
        raise NativeSaveError("native save kind or origin slot is invalid")
    if kind == KIND_SLOT:
        _slot_index(expected_slot)
    payload = data[HEADER.size:]
    if length != len(payload):
        raise NativeSaveError("native save payload length mismatch")
    expected = CONFIG_SIZE if kind == KIND_SYSTEM else SAVE_SIZE
    if length != expected:
        raise NativeSaveError("native save payload has an invalid PS2 size")
    if zlib.crc32(payload) & 0xFFFFFFFF != crc:
        raise NativeSaveError("native save CRC32 mismatch")
    actual_sum = struct.unpack_from("<I", payload, len(payload) - 4)[0]
    if actual_sum != source_sum:
        raise NativeSaveError("native save source checksum metadata mismatch")
    if sum(payload[:-4]) & 0xFFFFFFFF != actual_sum:
        raise NativeSaveError("PS2 save checksum mismatch")
    return payload


def _card_payloads(card: Ps2MemoryCard) -> dict[str, bytes]:
    result = {"system.bin": card.game_file(SYSTEM_FILE)}
    for index, name in enumerate(SLOT_NAMES):
        result[f"slot{index:02d}.bin"] = card.game_file(name)
    if len(result["system.bin"]) != CONFIG_SIZE:
        raise CardFormatError("Code Veronica system file has an unexpected size")
    for index in range(len(SLOT_NAMES)):
        if len(result[f"slot{index:02d}.bin"]) != SAVE_SIZE:
            raise CardFormatError(f"slot {index} has an unexpected size")
    return result


def export_native(card_path: Path, output_dir: Path, slot: int | None, card: int = 1) -> None:
    offset = _card_offset(card, slot)
    card = Ps2MemoryCard(card_path.read_bytes())
    payloads = _card_payloads(card)
    output_dir.mkdir(parents=True, exist_ok=True)
    # CONFIGFILE is shared by all slots and is required by the title load
    # path. Keep it beside a selected slot so a partial export remains a
    # complete native load unit.
    names = ["system.bin"]
    if slot is None:
        names.extend(f"slot{index:02d}.bin" for index in range(len(SLOT_NAMES)))
    else:
        names.append(f"slot{_slot_index(slot):02d}.bin")
    for name in names:
        index = 0 if name == "system.bin" else int(name[4:6])
        kind = KIND_SYSTEM if name == "system.bin" else KIND_SLOT
        destination = index + offset if kind == KIND_SLOT else 0
        wrapped = pack_native(kind, destination, payloads[name])
        (output_dir / _native_name(kind, destination)).write_bytes(wrapped)


def _find_file_cluster(card: Ps2MemoryCard, name: str) -> tuple[int, ...]:
    entry = card.entries.get(f"/{GAME_DIRECTORY}/{name}")
    if entry is None or entry.is_directory:
        raise CardFormatError(f"missing Code Veronica card file {name}")
    return card._chain(entry.cluster)  # pylint: disable=protected-access


def _replace_card_file(image: bytearray, card: Ps2MemoryCard, name: str, payload: bytes) -> None:
    entry = card.entries[f"/{GAME_DIRECTORY}/{name}"]
    if len(payload) != entry.length:
        raise CardFormatError(f"replacement length for {name} must remain {entry.length} bytes")
    offset = 0
    for cluster in _find_file_cluster(card, name):
        physical = (card.superblock.allocation_offset + cluster) * 0x400
        take = min(0x400, len(payload) - offset)
        image[physical:physical + take] = payload[offset:offset + take]
        offset += take
    if offset != len(payload):
        raise CardFormatError(f"FAT chain for {name} is shorter than its file")


def page_ecc(block: bytes) -> bytes:
    """PS2 128-byte Hamming code, matching the public-domain mymc convention.

    Column parity groups encode the three bit-address pairs; line parity
    encodes the seven byte-address pairs. This is independent of card FAT.
    """
    if len(block) != 128:
        raise NativeSaveError("ECC requires exactly 128 bytes")
    column, line0, line1 = 0x77, 0x7f, 0x7f
    masks = (0x07, 0x16, 0x25, 0x34, 0x43, 0x52, 0x61, 0x70)
    for index, value in enumerate(block):
        for bit, mask in enumerate(masks):
            if value & (1 << bit):
                column ^= mask
        if value.bit_count() & 1:
            line0 ^= (~index) & 0x7f
            line1 ^= index
    return bytes((column, line0, line1))


def import_native(
    native_dir: Path,
    template_card: Path,
    output_card: Path,
    slot: int | None,
    include_system: bool = False,
    update_existing: bool = False,
    card: int = 1,
) -> None:
    offset = _card_offset(card, slot)
    if output_card.resolve() == template_card.resolve():
        raise NativeSaveError("output card must differ from the reference template")
    base_card = output_card if update_existing and output_card.is_file() else template_card
    source_bytes = base_card.read_bytes()
    source = Ps2MemoryCard(source_bytes)
    payloads = _card_payloads(source)
    names = ["system.bin"] if slot is None or include_system else []
    names.extend(f"slot{index:02d}.bin" for index in range(len(SLOT_NAMES)) if slot is None or index == _slot_index(slot))
    for name in names:
        kind = KIND_SYSTEM if name == "system.bin" else KIND_SLOT
        index = 0 if kind == KIND_SYSTEM else int(name[4:6]) + offset
        path = native_dir / _native_name(kind, index)
        if not path.is_file():
            raise NativeSaveError(f"missing native save file {path}")
        payloads[name] = unpack_native(path.read_bytes(), kind, index)
        # Strip the Native countdown tag, leaving the original event marker.
        # Hard projects to Normal. Do not change the source slot or CONFIG.
        if kind == KIND_SLOT:
            word = struct.unpack_from("<I", payloads[name], 0x10)[0]
            mode = word & 15 if word >> 24 == 0x4E else word
            if mode == 4:
                mode = 0
            if mode > 3:
                raise NativeSaveError("unsupported game mode in Native save")
            if mode != word:
                projected = bytearray(payloads[name])
                struct.pack_into("<I", projected, 0x10, mode)
                struct.pack_into("<I", projected, len(projected) - 4, sum(projected[:-4]) & 0xFFFFFFFF)
                payloads[name] = bytes(projected)

    card = Ps2MemoryCard(source_bytes)
    raw_pages = len(source_bytes) == (len(card.image) // 0x200) * 0x210
    if len(source_bytes) != len(card.image) and not raw_pages:
        raise NativeSaveError("unsupported PS2 card image geometry")
    image = bytearray(card.image)
    touched_pages: set[int] = set()
    for name in names:
        payload = payloads[name]
        card_name = SYSTEM_FILE if name == "system.bin" else SLOT_NAMES[int(name[4:6])]
        remaining = len(payload)
        for cluster in _find_file_cluster(card, card_name):
            physical = (card.superblock.allocation_offset + cluster) * 0x400
            take = min(0x400, remaining)
            touched_pages.update(range(physical // 512, (physical + take + 511) // 512))
            remaining -= take
        _replace_card_file(image, card, card_name, payload)
    if raw_pages:
        raw = bytearray()
        for offset in range(0, len(image), 0x200):
            page_index = offset // 0x200
            tail_start = page_index * 0x210 + 0x200
            page = image[offset:offset + 0x200]
            tail = bytearray(source_bytes[tail_start:tail_start + 0x10])
            # Preserve untouched pages byte-for-byte. Changed pages require
            # fresh ECC; retaining the old spare bytes can trigger correction
            # back to stale data when the emulator reads the card.
            if page_index in touched_pages:
                for block in range(4):
                    tail[block * 3:block * 3 + 3] = page_ecc(page[block * 128:(block + 1) * 128])
            raw.extend(page)
            raw.extend(tail)
        image = raw
    output_card.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(prefix=output_card.name + ".", suffix=".tmp", dir=output_card.parent, delete=False) as temp:
        temp.write(image)
        temp.flush()
        os.fsync(temp.fileno())
        temp_path = Path(temp.name)
    try:
        temp_path.replace(output_card)
    except OSError:
        temp_path.unlink(missing_ok=True)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    export = sub.add_parser("ps2-to-native")
    export.add_argument("card", type=Path)
    export.add_argument("output_dir", type=Path)
    export.add_argument("--slot", type=int)
    export.add_argument("--card", dest="card_number", type=int, choices=(1, 2), default=1,
                        help="map this PS2 card to native slots 0..14 or 15..29")
    imp = sub.add_parser("native-to-ps2")
    imp.add_argument("native_dir", type=Path)
    imp.add_argument("template_card", type=Path)
    imp.add_argument("output_card", type=Path)
    imp.add_argument("--slot", type=int)
    imp.add_argument("--card", dest="card_number", type=int, choices=(1, 2), default=1)
    imp.add_argument("--update-existing", action="store_true",
                     help="update the existing output card, preserving earlier mirrored slots")
    imp.add_argument(
        "--system",
        action="store_true",
        help="also import system.bin when importing a selected slot",
    )
    args = parser.parse_args()
    if args.command == "ps2-to-native":
        export_native(args.card, args.output_dir, args.slot, args.card_number)
    else:
        import_native(
            args.native_dir,
            args.template_card,
            args.output_card,
            args.slot,
            args.system,
            args.update_existing,
            args.card_number,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
