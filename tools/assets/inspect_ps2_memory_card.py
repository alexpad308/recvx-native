"""Inspect a standard PS2 memory-card image without modifying it.

The parser is intentionally independent from the game runtime.  It reads the
512-byte logical pages from either a raw 512-byte card image or a 528-byte
page image, follows the PS2 card FAT, and exposes ordinary files by path.
It does not implement a memory-card writer yet; that boundary will be added
after read/round-trip evidence is stable.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from dataclasses import dataclass
from pathlib import Path


PAGE_SIZE = 0x200
RAW_PAGE_SIZE = 0x210
CLUSTER_SIZE = PAGE_SIZE * 2
LAST_CLUSTER = 0x7FFFFFFF
USED_CLUSTER = 0x80000000
CARD_MAGIC = b"Sony PS2 Memory Card Format"
GAME_DIRECTORY = "BASLUS-20184"
SYSTEM_FILE = GAME_DIRECTORY
SLOT_NAMES = tuple(f"SAVEDATA-{index:02d}" for index in range(15))


class CardFormatError(ValueError):
    """The input is not a supported, internally consistent PS2 card image."""


@dataclass(frozen=True)
class CardSuperblock:
    page_length: int
    pages_per_cluster: int
    pages_per_block: int
    clusters_per_card: int
    allocation_offset: int
    allocation_end: int
    root_directory_cluster: int
    indirect_fat_clusters: tuple[int, ...]


@dataclass(frozen=True)
class CardEntry:
    name: str
    path: str
    mode: int
    length: int
    cluster: int
    is_directory: bool


class Ps2MemoryCard:
    """Read-only logical view of a PS2 memory-card image."""

    def __init__(self, image: bytes):
        self.image = self._logical_pages(image)
        self.superblock = self._read_superblock()
        self.fat = self._read_fat()
        self.entries = self._read_entries()

    @staticmethod
    def _logical_pages(image: bytes) -> bytes:
        if len(image) % RAW_PAGE_SIZE == 0 and image[: len(CARD_MAGIC)] == CARD_MAGIC:
            return b"".join(image[offset : offset + PAGE_SIZE]
                             for offset in range(0, len(image), RAW_PAGE_SIZE))
        if len(image) % PAGE_SIZE == 0 and image[: len(CARD_MAGIC)] == CARD_MAGIC:
            return image
        raise CardFormatError("unsupported PS2 card size or header")

    def _read_superblock(self) -> CardSuperblock:
        if len(self.image) < PAGE_SIZE or self.image[: len(CARD_MAGIC)] != CARD_MAGIC:
            raise CardFormatError("missing PS2 memory-card magic")
        (page_length, pages_per_cluster, pages_per_block, _unused,
         clusters_per_card, allocation_offset, allocation_end,
         root_directory_cluster, _backup1, _backup2) = struct.unpack_from(
            "<HHHHIIIIII", self.image, 0x28)
        if page_length != PAGE_SIZE or pages_per_cluster != 2:
            raise CardFormatError("unsupported PS2 card page or cluster geometry")
        if clusters_per_card <= 0 or allocation_offset >= clusters_per_card:
            raise CardFormatError("invalid PS2 card allocation geometry")
        if root_directory_cluster >= allocation_end:
            raise CardFormatError("invalid PS2 card root directory cluster")
        indirect = struct.unpack_from("<32I", self.image, 0x50)
        return CardSuperblock(
            page_length=page_length,
            pages_per_cluster=pages_per_cluster,
            pages_per_block=pages_per_block,
            clusters_per_card=clusters_per_card,
            allocation_offset=allocation_offset,
            allocation_end=allocation_end,
            root_directory_cluster=root_directory_cluster,
            # Preserve the source index.  Larger cards may leave holes in the
            # indirect-FAT list; compacting it would shift FAT ranges.
            indirect_fat_clusters=tuple(indirect),
        )

    def _read_fat(self) -> tuple[int, ...]:
        count = self.superblock.clusters_per_card
        fat = [0xFFFFFFFF] * count
        entries_per_cluster = CLUSTER_SIZE // 4
        for indirect_index, indirect_cluster in enumerate(self.superblock.indirect_fat_clusters):
            if indirect_cluster in (0, 0xFFFFFFFF):
                continue
            block = self._physical_cluster(indirect_cluster)
            for pointer_index in range(entries_per_cluster):
                physical_cluster = struct.unpack_from("<I", block, pointer_index * 4)[0]
                if physical_cluster in (0, 0xFFFFFFFF):
                    continue
                if physical_cluster >= self.superblock.clusters_per_card:
                    raise CardFormatError("FAT points outside the card")
                fat_block = self._physical_cluster(physical_cluster)
                values = struct.unpack_from("<256I", fat_block, 0)
                fat_index = (indirect_index * entries_per_cluster + pointer_index) * entries_per_cluster
                for value_index, value in enumerate(values):
                    target = fat_index + value_index
                    if target >= count:
                        break
                    fat[target] = value
        if not fat or fat[self.superblock.root_directory_cluster] == 0xFFFFFFFF:
            raise CardFormatError("root directory is not allocated")
        return tuple(fat)

    def _physical_cluster(self, cluster: int) -> bytes:
        offset = cluster * CLUSTER_SIZE
        end = offset + CLUSTER_SIZE
        if cluster < 0 or end > len(self.image):
            raise CardFormatError("card cluster is outside the image")
        return self.image[offset:end]

    def _data_cluster(self, cluster: int) -> bytes:
        if cluster < 0 or cluster >= self.superblock.allocation_end:
            raise CardFormatError("data cluster is outside the allocation area")
        return self._physical_cluster(self.superblock.allocation_offset + cluster)

    def _chain(self, start: int) -> tuple[int, ...]:
        if start == 0xFFFFFFFF:
            return ()
        result: list[int] = []
        seen: set[int] = set()
        cluster = start & 0x7FFFFFFF
        while cluster != LAST_CLUSTER:
            if cluster in seen or cluster >= len(self.fat):
                raise CardFormatError("cyclic or out-of-range FAT chain")
            seen.add(cluster)
            result.append(cluster)
            cluster = self.fat[cluster] & 0x7FFFFFFF
        return tuple(result)

    def _directory(self, start: int, count: int) -> tuple[CardEntry, ...]:
        result: list[CardEntry] = []
        raw_count = 0
        for cluster in self._chain(start):
            data = self._data_cluster(cluster)
            for index in range(2):
                if raw_count >= count:
                    return tuple(result)
                entry = data[index * PAGE_SIZE : (index + 1) * PAGE_SIZE]
                raw_count += 1
                mode, length = struct.unpack_from("<II", entry, 0)
                # PS2 card entries use the 0x10 cluster field; the name starts
                # at 0x40 (the entry's first 0x20-byte metadata region is not
                # part of the host-side SAVEFILE layout).
                child = struct.unpack_from("<I", entry, 0x10)[0]
                name = entry[0x40:0x60].split(b"\0", 1)[0].decode("ascii", "replace")
                if mode in (0, 0xFFFFFFFF) or name in ("", ".", ".."):
                    continue
                result.append(CardEntry(name, name, mode, length, child,
                                        bool(mode & 0x20)))
        if len(result) < count:
            if raw_count < count:
                raise CardFormatError("directory chain ended before all entries")
        return tuple(result)

    def _read_entries(self) -> dict[str, CardEntry]:
        entries: dict[str, CardEntry] = {}

        def walk(start: int, count: int, prefix: str) -> None:
            for entry in self._directory(start, count):
                path = f"{prefix}/{entry.name}" if prefix else f"/{entry.name}"
                full = CardEntry(entry.name, path, entry.mode, entry.length, entry.cluster,
                                 entry.is_directory)
                entries[path] = full
                if entry.is_directory:
                    walk(entry.cluster, entry.length, path)

        root_data = self._data_cluster(self.superblock.root_directory_cluster)
        root_count = struct.unpack_from("<I", root_data, 4)[0]
        walk(self.superblock.root_directory_cluster, root_count, "")
        return entries

    def read_file(self, path: str) -> bytes:
        normalized = path if path.startswith("/") else f"/{path}"
        entry = self.entries.get(normalized)
        if entry is None or entry.is_directory:
            raise KeyError(normalized)
        data = b"".join(self._data_cluster(cluster)
                       for cluster in self._chain(entry.cluster))
        return data[: entry.length]

    def game_file(self, name: str) -> bytes:
        return self.read_file(f"/{GAME_DIRECTORY}/{name}")

    def checksum_valid(self, payload: bytes) -> bool:
        if len(payload) < 4:
            return False
        expected = struct.unpack_from("<I", payload, len(payload) - 4)[0]
        actual = sum(payload[:-4]) & 0xFFFFFFFF
        return expected == actual

    def save_metadata(self, payload: bytes) -> dict[str, object]:
        """Decode the source SAVEFILE display fields without a host struct cast."""
        if len(payload) != 0x838:
            raise CardFormatError("unexpected Code Veronica SAVEFILE size")
        version, save_count = struct.unpack_from("<Ii", payload, 0)
        player, stage, room, rcase, position, cut, floor, _reserved = struct.unpack_from(
            "<8b", payload, 8)
        game_mode = struct.unpack_from("<i", payload, 0x10)[0]
        player_xyz = struct.unpack_from("<3f", payload, 0x804)
        player_angle = struct.unpack_from("<i", payload, 0x810)[0]
        weapons = struct.unpack_from("<4b", payload, 0x814)
        health = struct.unpack_from("<4h", payload, 0x818)
        event_flags = struct.unpack_from("<32I", payload, 0x14)
        item_flags = struct.unpack_from("<16I", payload, 0x94)
        inventory_flags = struct.unpack_from("<16I", payload, 0xD4)
        edit_flags = struct.unpack_from("<32I", payload, 0x114)
        key_flags = struct.unpack_from("<16I", payload, 0x194)
        map_flags = struct.unpack_from("<8I", payload, 0x1D4)
        items = struct.unpack_from("<384I", payload, 0x1F4)
        time_value, standby_time = struct.unpack_from("<ii", payload, 0x824)
        spray_count, retry_count, clear_count, _reserve = struct.unpack_from(
            "<4h", payload, 0x82C)
        return {
            "version": version,
            "save_count": save_count,
            "player": player,
            "stage": stage,
            "room": room,
            "case": rcase,
            "position": position,
            "cut": cut,
            "floor": floor,
            "game_mode": game_mode,
            "player_xyz": [round(value, 6) for value in player_xyz],
            "player_angle": player_angle,
            "weapons": list(weapons),
            "health": list(health),
            "time": time_value,
            "standby_time": standby_time,
            "spray_count": spray_count,
            "retry_count": retry_count,
            "clear_count": clear_count,
            "nonzero_event_flags": sum(value != 0 for value in event_flags),
            "nonzero_item_flags": sum(value != 0 for value in item_flags),
            "nonzero_inventory_flags": sum(value != 0 for value in inventory_flags),
            "nonzero_edit_flags": sum(value != 0 for value in edit_flags),
            "nonzero_key_flags": sum(value != 0 for value in key_flags),
            "nonzero_map_flags": sum(value != 0 for value in map_flags),
            "nonzero_items": sum(value != 0 for value in items),
        }

    def summary(self) -> dict:
        files = sorted(path for path, entry in self.entries.items()
                       if not entry.is_directory)
        game = {}
        for name in (SYSTEM_FILE, *SLOT_NAMES):
            path = f"/{GAME_DIRECTORY}/{name}"
            if path not in self.entries:
                continue
            payload = self.read_file(path)
            game[name] = {
                "size": len(payload),
                "checksum_valid": self.checksum_valid(payload),
                "sha256": hashlib.sha256(payload).hexdigest(),
            }
            if name.startswith("SAVEDATA-"):
                game[name]["active"] = any(
                    value not in (0, 0xFFFFFFFF)
                    for value in (
                        self.save_metadata(payload)["save_count"],
                        self.save_metadata(payload)["stage"],
                        self.save_metadata(payload)["room"],
                        self.save_metadata(payload)["game_mode"],
                    )
                )
                game[name]["metadata"] = self.save_metadata(payload)
        return {
            "format": "ps2-memory-card",
            "logical_size": len(self.image),
            "superblock": {
                "page_length": self.superblock.page_length,
                "pages_per_cluster": self.superblock.pages_per_cluster,
                "clusters_per_card": self.superblock.clusters_per_card,
                "allocation_offset": self.superblock.allocation_offset,
                "allocation_end": self.superblock.allocation_end,
                "root_directory_cluster": self.superblock.root_directory_cluster,
            },
            "file_count": len(files),
            "game_directory": GAME_DIRECTORY,
            "game_files": game,
        }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--json", action="store_true", dest="as_json")
    parser.add_argument("--list", action="store_true", dest="list_files")
    parser.add_argument("--extract", metavar="PATH", type=Path,
                        help="extract one logical card file to a new host file")
    parser.add_argument("--output", metavar="FILE", type=Path,
                        help="destination for --extract")
    args = parser.parse_args()
    card = Ps2MemoryCard(args.image.read_bytes())
    if args.extract:
        if not args.output:
            parser.error("--extract requires --output")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(card.read_file(args.extract.as_posix()))
    if args.as_json:
        print(json.dumps(card.summary(), indent=2, sort_keys=True))
    elif args.list_files:
        for path in sorted(card.entries):
            print(path)
    else:
        print(json.dumps(card.summary(), indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
