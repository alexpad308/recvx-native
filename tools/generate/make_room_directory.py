"""Generate the room directory used by the teleport picker.

Input is the pinned room atlas (JP original names + editorial ZH/EN translations,
one row per RDX in the pinned PS2 DVD directory). Output is pure data:

  source/build/generated/room_directory.c
  native/include/versions/ps2/runtime/room_directory.h

The runtime never reads the report tree; the atlas is only a generation-time
input whose content hashes are recorded in the generated header comment.

Chapter labels are editorial (the atlas carries ids only); they are marked as
such in the header so nobody mistakes them for disc data.
"""

from __future__ import annotations
from project_paths import WORKSPACE

import csv
import hashlib
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ATLAS = Path(__file__).resolve().parent  # Tracked final5 room names, independent of local reports.
NAMES_CSV = ATLAS / "room-names.csv"
TRAVEL = ATLAS / "room-travel.csv"

# Editorial route through each zone, grouped by adjoining rooms. Battle uses
# RM5500 selection, 5520..5710, the five scripted boss exits and separate
# detours (5510 is reached from 5660, 5610 has no confirmed incoming edge).
ROUTES = [
    [0, 1, 2, 3, 5, 6, 7, 8, 9, 4, 16, 11, 12, 13, 14, 15, 10],
    [112, 100, 102, 103, 111, 107, 104, 105, 106, 108, 109, 110, 113, 114],
    [309, 308, 307, 305, 306, 313, 314, 301, 315, 311, 310, 318, 319, 316,
     320, 317, 321, 322, 312, 300, 303, 304, 302, 323, 324],
    list(range(200, 208)),
    [403, 405, 400, 401, 402, 404],
    [500, 501],
    [600, 601, 603, 604, 605, 602, 608, 609, 606, 607, 610],
    [724, 722, 723, 712, 717, 718, 714, 715, 716, 711, 705, 720, 704,
     721, 707, 706, 701, 719, 702, 725, 710, 703, 713, 700, 708, 709],
    [803, 804, 802, 801, 800, 805],
    [909, 900, 901, 903, 904, 905, 902, 906, 907, 910, 911, 908],
    [913, 912, 914, 916, 917, 918, 919, 915, 932, 920, 921, 922, 923, 924,
     925, 926, 927, 928, 929, 930, 931],
    [936, 934, 935, 937],
    [552, 553, 554, 555, 558, 559, 560, 562, 563, 564, 565, 566, 567, 568, 569, 570, 571],
    [580, 581, 582, 583, 584],
    [551, 561, 550],
]
# Original inbound positions where a different entrance is preferred to POS 0.
# Garage from 3120, airport elevator from 8020, Antarctic hall from 9130.
PREFERRED_POS = {300: 1, 562: 1, 563: 2, 564: 2, 568: 2, 569: 3, 804: 2, 915: 3}

# Target RDX -> SoundCase. Source RDX and EVT offsets identify the paired
# bhRoomCaseNo / bhRoomSoundCase branch. Keep the original default for
# unresolved, flag-dependent choices. Never derive SPQ from RDX case.
ENTRY_SOUND = {
    "0021": 1,  # 0031 +608
    "0031": 1,  # 0100 +1fc
    "1121": 1,  # 1000 +104
    "1122": 2,  # 3091 +232
    "2011": 1,  # 2020 +1c4
    "3011": 1,  # 3150 +2e8
    "3091": 1,  # 1120 +d6
    "4012": 1,  # 4000 +294
    "7071": 1,  # 7060 +512
    "7081": 1,  # 7000 +7cc
    "7181": 1,  # 7140 +27e
    "7191": 1,  # 7020 +88a
    "9302": 1,  # 9301 +1ae
}

# Editorial correspondence by room dimensions, camera positions and full
# vertex streams. Borrow only the name. POS, case, links, order and preview
# always come from the Battle RDX. The arenas have distinct boss labels.
BATTLE_SCENES = {
    551: "1110", 552: "0130", 553: "0160", 554: "3080", 555: "9160",
    558: "7210", 559: "7110", 560: "6051", 561: "9100", 562: "3030",
    563: "7030", 564: "9270", 565: "0110", 566: "3150", 567: "3050",
    568: "9120", 569: "3000", 570: "7200", 571: "8000",
}

# Editorial labels for resources with no map name. The directory keeps
# the original name fields empty, including the JP field.
EXTRAS = {
    323: ("阿尔弗雷德与暴君", "Alfred and the Tyrant", "アルフレッドとタイラント"),
    324: ("喷气机起飞", "Jet takeoff", "ジェット機離陸"),
    550: ("角色选择", "Character selection", "キャラクター選択"),
    580: ("诺斯费拉图", "Nosferatu", "ノスフェラトゥ"),
    581: ("阿莱克西亚终战", "Alexia finale", "アレクシア最終戦"),
    582: ("大厅的阿莱克西亚", "Alexia in the hall", "ホールのアレクシア"),
    583: ("巨虫", "Gulp Worm", "砂虫"),
    584: ("暴君", "Tyrant", "タイラント"),
    934: ("威斯克与克莱尔 1", "Wesker and Claire 1", "ウェスカーとクレア 1"),
    935: ("威斯克与克莱尔 2", "Wesker and Claire 2", "ウェスカーとクレア 2"),
    936: ("威斯克与克莱尔 3", "Wesker and Claire 3", "ウェスカーとクレア 3"),
    937: ("克里斯与威斯克", "Chris and Wesker", "クリスとウェスカー"),
}
CATALOG = WORKSPACE / "source/build/generated/room_catalog.c"
OUT_C = WORKSPACE / "source/build/generated/room_directory.c"
OUT_H = ROOT / "native/include/versions/ps2/runtime/room_directory.h"

# Editorial labels for the atlas chapter ids, in menu order. The order follows
# the retail progression, not the alphabetical id order.
CHAPTERS = [
    ("claire_rockfort", "克莱尔·洛克福特", "Claire / Rockfort", "クレア・ロックフォート"),
    ("transport", "运输机", "Transport plane", "輸送機"),
    ("claire_antarctic", "克莱尔·南极基地", "Claire / Antarctic", "クレア・南極基地"),
    ("chris_rockfort", "克里斯·洛克福特", "Chris / Rockfort", "クリス・ロックフォート"),
    ("antarctic_late", "克里斯·南极基地", "Chris / Antarctic", "クリス・南極基地"),
    ("battle_game", "战斗游戏", "Battle Game", "バトルゲーム"),
]


def c_string(text: str) -> str:
    out = []
    for byte in text.encode("utf-8"):
        ch = chr(byte)
        if ch in ('"', "\\"):
            out.append("\\" + ch)
        elif 0x20 <= byte < 0x7F:
            out.append(ch)
        else:
            out.append("\\%03o" % byte)
    return '"' + "".join(out) + '"'


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> None:
    # room-travel.csv is generated from the reviewed atlas and committed beside
    # the names. It is checked below so runtime code stays data-only.
    catalog = re.findall(r'"(RM_\d{4}\.RDX)"', CATALOG.read_text(encoding="utf-8"))
    if len(catalog) != len(set(catalog)):
        raise SystemExit("room catalog has duplicate keys")

    rows = list(csv.DictReader(NAMES_CSV.open(encoding="utf-8-sig")))
    by_key = {row["RM"]: row for row in rows}
    if len(by_key) != len(rows):
        raise SystemExit("room atlas has duplicate RM keys")
    missing = [name for name in catalog if name not in by_key]
    if missing:
        raise SystemExit(f"room atlas is missing {len(missing)} catalog rooms, first {missing[0]}")
    extra = sorted(set(by_key) - set(catalog))
    if extra:
        raise SystemExit(f"room atlas names {len(extra)} rooms absent from the catalog, first {extra[0]}")

    chapter_index = {name: i for i, (name, *_) in enumerate(CHAPTERS)}
    entries = []
    for name in catalog:
        row = by_key[name]
        stage, room, case = int(row["stage"]), int(row["room"]), int(row["case"])
        if name != "RM_%1u%02u%1u.RDX" % (stage, room, case):
            raise SystemExit(f"atlas stage/room/case disagrees with key {name}")
        chapter = row["chapter"]
        if chapter not in chapter_index:
            raise SystemExit(f"unknown atlas chapter id {chapter!r} on {name}")
        entries.append((stage, room, case, chapter_index[chapter],
                        row["日本語・原盤"], row["中文・译名"], row["English translation"]))

    with TRAVEL.open(encoding="ascii") as f:
        routes = list(csv.reader(f))[1:]
    if [row[0] for row in routes] != catalog:
        raise ValueError("travel rows must match the DVD directory in order")
    order = {key: (area, rank) for area, keys in enumerate(ROUTES) for rank, key in enumerate(keys)}
    if set(order) != {s * 100 + r for s, r, *_ in entries} or len(order) != sum(map(len, ROUTES)):
        raise ValueError("each stage/room needs exactly one route")
    base = {(s, r): chapter for s, r, case, chapter, *_ in entries if case == 0}
    if any(base.get((s, r)) != chapter for s, r, _, chapter, *_ in entries):
        raise ValueError("every variant must have a base room in the same chapter")
    if any(f"RM_{rm}.RDX" not in catalog for rm in ENTRY_SOUND):
        raise ValueError("no disc room for an entrance sound branch")
    incoming = {tuple(map(int, edge.split("/")[:2]))
                for _, _, candidates in routes for edge in candidates.split()}
    extra_names = EXTRAS.copy()
    for battle, reference in BATTLE_SCENES.items():
        scene = by_key[f"RM_{reference}.RDX"]
        if battle in extra_names or scene["chapter"] == "battle_game" or not scene["日本語・原盤"]:
            raise ValueError(f"invalid Battle name reference {reference}")
        extra_names[battle] = (scene["中文・译名"], scene["English translation"], scene["日本語・原盤"])
    route_rows, links = [], []
    for i, (name, count, candidates) in enumerate(routes):
        stage, room, _, chapter, jp, *_ = entries[i]
        key = stage * 100 + room
        area, rank = order[key]
        start = len(links)
        for link in candidates.split():
            rm, pos, dx, dz = map(int, link.split("/"))
            target = catalog.index(f"RM_{rm:04}.RDX")
            n = int(routes[target][1])
            if (entries[target][3] == 5) != (chapter == 5) or (n and not 0 <= pos < n) or max(abs(dx), abs(dz)) > 1:
                raise ValueError(f"bad link {name} {link}")
            links.append(f"    {{{target}u, {pos}u, {dx}, {dz}}},")
        default = PREFERRED_POS.get(key, 0)
        if default and (int(name[3:7]), default) not in incoming:
            raise ValueError(f"no matching door for {name} POS {default}")
        sound = ENTRY_SOUND.get(name[3:7], 0)
        if not 0 <= int(count) <= 255 or default >= max(1, int(count)) or bool(jp) == (key in extra_names):
            raise ValueError(f"bad entry {name}")
        zh, en, ja = extra_names.get(key, ("", "", ""))
        route_rows.append(f"    {{{area}u, {rank}u, {count}u, {default}u, {start}u, {len(links)-start}u, "
                          f"{sound}, {c_string(zh)}, {c_string(en)}, {c_string(ja)}}}, /* {name} */")

    chapter_rows = "\n".join(
        "    {%s, %s, %s}," % (c_string(zh), c_string(en), c_string(ja))
        for _, zh, en, ja in CHAPTERS)
    room_rows = "\n".join(
        "    {%1uu, %2uu, %1uu, %1uu, %s, %s, %s},"
        % (stage, room, case, chapter, c_string(ja), c_string(zh), c_string(en))
        for stage, room, case, chapter, ja, zh, en in entries)

    OUT_H.write_text('''#ifndef RECVX_ROOM_DIRECTORY_H
#define RECVX_ROOM_DIRECTORY_H
#ifdef __cplusplus
extern "C" {
#endif
/* Generated from the pinned room atlas; do not edit.
 * Authority: JP disc map names and geometry; the ZH/EN room names are the
 * atlas's editorial translations, the chapter labels below are editorial too.
 * Room indices match recvx_room_catalog (the pinned PS2 DVD directory), so
 * index n addresses the same RDX in both tables. */
typedef struct RecvxRoomDirectoryEntry {
    unsigned char stage, room, room_case, chapter;
    const char *name_ja, *name_zh, *name_en;
} RecvxRoomDirectoryEntry;

typedef struct RecvxRoomChapter {
    const char *name_zh, *name_en, *name_ja;
} RecvxRoomChapter;

typedef struct RecvxRoomRoute {
    unsigned area, rank, positions, preferred, first_link, links;
    int sound_case; /* travel entrance only, independent of RDX case */
    const char *extra_zh, *extra_en, *extra_ja; /* editorial, no map label */
} RecvxRoomRoute;
typedef struct RecvxRoomLink {
    unsigned target, position;
    int dx, dz; /* signs in original map axes, both zero when unknown */
} RecvxRoomLink;
/* The disc retains the selection backdrop. Only the picker hides it. */
int recvx_room_travel_visible(unsigned index);
const RecvxRoomRoute *recvx_room_route(unsigned index);
const RecvxRoomLink *recvx_room_link(unsigned index);

unsigned recvx_room_directory_count(void);
const RecvxRoomDirectoryEntry *recvx_room_directory_entry(unsigned index);
unsigned recvx_room_chapter_count(void);
const RecvxRoomChapter *recvx_room_chapter(unsigned index);
/* Chapter membership is a contiguous span in catalog order. */
int recvx_room_chapter_span(unsigned chapter, unsigned *first, unsigned *count);
/* 0 = JP, 1 = ZH, 2 = EN. Returns NULL for an unknown entry/ language. */
const char *recvx_room_directory_name(unsigned index, unsigned language);
/* Index of stage/room/room_case, or -1. Case is part of the identity. */
int recvx_room_directory_find(unsigned stage, unsigned room, unsigned room_case);
/* Match visible room names (including editorial EN) and RM#### or RM_####.
 * The console rejects non-ASCII input, so this search is ASCII-only by design.
 * Returns the number of matches written, or -1 when there are more than `cap`. */
int recvx_room_directory_search(const char *needle, unsigned *out, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
''' % (), encoding="utf-8")

    c_template = """/* Generated from the pinned room atlas; do not edit.
 * inputs: room-names.csv sha256=@NAMES@
 *         room_catalog.c sha256=@CATALOG@
 *         room-travel.csv sha256=@TRAVEL@
 *         rooms=@ROOMS@ chapters=@CHAPTERS@
 */
#include "versions/ps2/runtime/room_directory.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static const RecvxRoomDirectoryEntry entries[] = {
@ROOM_ROWS@
};

static const RecvxRoomRoute routes[] = {
@ROUTES@
};
static const RecvxRoomLink links[] = {
@LINKS@
};
int recvx_room_travel_visible(unsigned index) {
    const RecvxRoomDirectoryEntry *entry = recvx_room_directory_entry(index);
    return entry && !(entry->stage == 5u && entry->room == 50u && entry->room_case == 0u);
}
const RecvxRoomRoute *recvx_room_route(unsigned index) {
    return index < sizeof(routes)/sizeof(routes[0]) ? &routes[index] : NULL;
}
const RecvxRoomLink *recvx_room_link(unsigned index) {
    return index < sizeof(links)/sizeof(links[0]) ? &links[index] : NULL;
}

static const RecvxRoomChapter chapters[] = {
@CHAPTER_ROWS@
};

unsigned recvx_room_directory_count(void) { return sizeof(entries)/sizeof(entries[0]); }
const RecvxRoomDirectoryEntry *recvx_room_directory_entry(unsigned index) {
    return index < recvx_room_directory_count() ? &entries[index] : NULL;
}
unsigned recvx_room_chapter_count(void) { return sizeof(chapters)/sizeof(chapters[0]); }
const RecvxRoomChapter *recvx_room_chapter(unsigned index) {
    return index < recvx_room_chapter_count() ? &chapters[index] : NULL;
}
int recvx_room_chapter_span(unsigned chapter, unsigned *first, unsigned *count) {
    const unsigned total = recvx_room_directory_count();
    unsigned begin = 0, end = 0;
    if (!first || !count || chapter >= recvx_room_chapter_count()) return 0;
    while (begin < total && entries[begin].chapter != chapter) ++begin;
    if (begin == total) return 0;
    end = begin;
    while (end < total && entries[end].chapter == chapter) ++end;
    *first = begin; *count = end - begin;
    return 1;
}
const char *recvx_room_directory_name(unsigned index, unsigned language) {
    const RecvxRoomDirectoryEntry *entry = recvx_room_directory_entry(index);
    if (!entry) return NULL;
    if (language == 0u) return entry->name_ja;
    if (language == 1u) return entry->name_zh;
    if (language == 2u) return entry->name_en;
    return NULL;
}
int recvx_room_directory_find(unsigned stage, unsigned room, unsigned room_case) {
    const unsigned total = recvx_room_directory_count();
    if (stage > 9u || room > 99u || room_case > 9u) return -1;
    for (unsigned i = 0; i < total; ++i)
        if (entries[i].stage == stage && entries[i].room == room &&
            entries[i].room_case == room_case) return (int)i;
    return -1;
}
static int ascii_contains_ci(const char *haystack, const char *needle) {
    const size_t length = strlen(needle);
    if (!length) return 1;
    for (const char *at = haystack; *at; ++at) {
        size_t i = 0;
        while (i < length && at[i]) {
            unsigned char ca = (unsigned char)at[i], cb = (unsigned char)needle[i];
            if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
            if (ca != cb) break;
            ++i;
        }
        if (i == length) return 1;
    }
    return 0;
}
int recvx_room_directory_search(const char *needle, unsigned *out, unsigned cap) {
    const unsigned total = recvx_room_directory_count();
    unsigned found = 0;
    if (!needle || !out) return 0;
    for (unsigned i = 0; i < total; ++i) {
        const RecvxRoomDirectoryEntry *entry = &entries[i];
        if (!recvx_room_travel_visible(i)) continue;
        char key[16], compact[16];
        snprintf(key, sizeof(key), "RM_%1u%02u%1u", (unsigned)entry->stage,
            (unsigned)entry->room, (unsigned)entry->room_case);
        snprintf(compact, sizeof(compact), "RM%s", key + 3);
        if (!ascii_contains_ci(entry->name_en, needle) && !ascii_contains_ci(routes[i].extra_en, needle) &&
            !ascii_contains_ci(key, needle) && !ascii_contains_ci(compact, needle)) continue;
        if (found == cap) return -1;
        out[found++] = i;
    }
    return (int)found;
}
"""
    code = (c_template
            .replace("@NAMES@", digest(NAMES_CSV))
            .replace("@TRAVEL@", digest(TRAVEL))
            .replace("@ROUTES@", "\n".join(route_rows))
            .replace("@LINKS@", "\n".join(links))
            .replace("@CATALOG@", digest(CATALOG))
            .replace("@ROOMS@", str(len(entries)))
            .replace("@CHAPTERS@", str(len(CHAPTERS)))
            .replace("@ROOM_ROWS@", room_rows)
            .replace("@CHAPTER_ROWS@", chapter_rows))
    OUT_C.write_text(code, encoding="utf-8")
    print(f"room directory: {len(entries)} rooms, {len(CHAPTERS)} chapters")


if __name__ == "__main__":
    main()
