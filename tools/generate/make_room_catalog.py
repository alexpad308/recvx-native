"""Generate the exact PS2 RDX archive directory without linking GDFS state."""
from project_paths import WORKSPACE
from source_inputs import source_bytes
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    text = source_bytes("src/ps2/veronica/prog/ps2_dvd_image.c").replace(b"\r\n", b"\n").decode("utf-8")
    match = re.search(r"char\*\s+rdx_files\[(\d+)\]\s*=\s*\{(.*?)\};", text, re.S)
    if not match:
        raise SystemExit("PS2 RDX directory declaration changed")
    names = re.findall(r'"(RM_\d{4}\.RDX)"', match[2])
    if len(names) != int(match[1]) or len(set(names)) != len(names):
        raise SystemExit("PS2 RDX directory count/identity mismatch")
    rows = "\n".join(f'    "{name}",' for name in names)
    code = '''/* Generated from ps2_dvd_image.c; do not edit. */
#include "versions/ps2/runtime/room_catalog.h"
#include <stdio.h>
#include <string.h>
static const char *const names[] = {
ROWS
};
unsigned recvx_room_catalog_count(void) { return sizeof(names)/sizeof(names[0]); }
const char *recvx_room_catalog_name(unsigned index) {
    return index < recvx_room_catalog_count() ? names[index] : NULL;
}
int recvx_room_catalog_find(unsigned stage, unsigned room, unsigned room_case,
    unsigned *index, const char **name) {
    char key[16];
    if (!index || !name || stage > 9u || room > 99u || room_case > 9u) return 0;
    snprintf(key, sizeof(key), "RM_%1u%02u%1u.RDX", stage, room, room_case);
    for (unsigned i = 0; i < recvx_room_catalog_count(); ++i)
        if (!strcmp(key, names[i])) { *index=i; *name=names[i]; return 1; }
    return 0;
}
'''.replace("ROWS", rows)
    output = WORKSPACE / "source/build/generated/room_catalog.c"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(code, encoding="utf-8")


if __name__ == "__main__":
    main()
