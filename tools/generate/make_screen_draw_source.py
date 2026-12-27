"""Generate the complete pinned H strip/packet bodies for isolated host services.

The generated .c is included by screen_draw_host.c, not compiled independently.
Never edit fixed upstream or generated output. Every portability seam is exactly
guarded and reversible to its complete original function body.
"""
from project_paths import WORKSPACE

import difflib
import hashlib
import json

from make_pad_source import PIN, ROOT, UP, source
from make_title_state import extract
from source_inputs import source_bytes, source_pin


SOURCE_FILE = "src/ps2/veronica/prog/ps2_NaDraw.c"
SOURCE_RAW_SHA256 = "b0620028ba963339bdb251a058af59dbeee098684aecc9f33ab3f5fbcba7d9ff"
BODY_SHA256 = {
    "njDrawTextureSubH": "f0b1926a37e40b85e71c3e78f09baf1c0d144ad0474393af222e06effb48cbb0",
    "njDrawTextureH": "d3ce359576db652dd47595dc3993074c307b94689a0eff176cf19bb17426f147",
}


def generate():
    if source_pin() != PIN:
        raise ValueError("Review H draw source before changing the upstream pin")
    raw = source_bytes(SOURCE_FILE)
    if hashlib.sha256(raw).hexdigest() != SOURCE_RAW_SHA256:
        raise ValueError("H draw raw source identity drift")
    text = source(SOURCE_FILE)
    parts, rows, patches = [], [], []
    for name in ("njDrawTextureSubH", "njDrawTextureH"):
        original = extract(text, name)
        if hashlib.sha256(original.encode()).hexdigest() != BODY_SHA256[name]:
            raise ValueError("H draw complete body identity drift: " + name)
        if name == "njDrawTextureSubH":
            replacements = [
                ("void njDrawTextureSubH(NJS_TEXTUREH_VTX* polygon, int count, int flag)",
                 "static void source_njDrawTextureSubH(ScreenDrawContext *ctx, const NJS_TEXTUREH_VTX *polygon, int count, int flag)"),
                ("i < count", "i < (unsigned int)count"),
                ("bp[0][0] = polygon[i].u;", "bp[0][0] = screen_draw_scalar(ctx, polygon[i].u, \"screen.h.vertex-u\");"),
                ("bp[0][1] = polygon[i].v;", "bp[0][1] = screen_draw_scalar(ctx, polygon[i].v, \"screen.h.vertex-v\");"),
                ("bp[2][0] = 1728.0f + polygon[i].x;", "bp[2][0] = screen_draw_scalar(ctx, 1728.0f + polygon[i].x, \"screen.h.vertex-x\");"),
                ("bp[2][1] = 1808.0f + polygon[i].y;", "bp[2][1] = screen_draw_scalar(ctx, 1808.0f + polygon[i].y, \"screen.h.vertex-y\");"),
                ("if (polygon[i].z)", "if (screen_draw_scalar(ctx, polygon[i].z, \"screen.h.vertex-z\"))"),
                ("bp[2][2] = sz;", "bp[2][2] = screen_draw_scalar(ctx, sz, \"screen.h.depth-reciprocal\");"),
                ("bp[2][3] = polygon[i].bcol;", "bp[2][3] = (float)polygon[i].bcol;"),
            ]
            for component, shift in enumerate((16, 8, 0, 25)):
                expression = f"polygon[i].ocol >> {shift:2d}"
                replacements.append((
                    f"*(unsigned int*)&bp[1][{component}] = {expression};",
                    f"screen_draw_store_word(&bp[1][{component}], {expression});",
                ))
        else:
            replacements = [
                ("void    njDrawTextureH( NJS_TEXTUREH_VTX *polygon, Int count, Int tex, Int flag )",
                 "static void source_njDrawTextureH(ScreenDrawContext *ctx, const NJS_TEXTUREH_VTX *polygon, int count, int tex, int flag)"),
            ]
        adapted = original
        for before, after in replacements:
            if adapted.count(before) != 1:
                raise ValueError("H draw adaptation seam drift: " + before)
            adapted = adapted.replace(before, after, 1)
        inverse = adapted
        for before, after in reversed(replacements):
            if inverse.count(after) != 1:
                raise ValueError("H draw inverse seam drift: " + after)
            inverse = inverse.replace(after, before, 1)
        if inverse != original:
            raise ValueError("H draw complete source inverse drift: " + name)
        parts.append(adapted)
        rows.append({
            "function": name,
            "source_file": SOURCE_FILE,
            "source_sha256": BODY_SHA256[name],
            "generated_symbol": "source_" + name,
            "generated_sha256": hashlib.sha256(adapted.encode()).hexdigest(),
            "complete": True,
            "portability_patch": True,
            "inverse_matches_source": True,
            "replacements": replacements,
            "caller": ("recvx_screen_draw_source -> source_njDrawTextureH" if name == "njDrawTextureH" else
                       "source_njDrawTextureH -> source_njDrawTextureSubH"),
            "owner": "call-local ScreenDrawContext and by-value RecvxScreenDrawPacket; no production device/source/resource ownership",
            "boundary": "consumer wiring and immutable capture lease are separate; raw scalar packet is before GS/VU packing, OT, device depth/filter/fog and natural-route parity",
        })
        patches.extend(difflib.unified_diff(
            original.splitlines(True), adapted.splitlines(True),
            fromfile="upstream/ps2_NaDraw.c:" + name,
            tofile="native/screen_draw_source.c:" + name,
        ))
    notice = ("/* Generated from recvx-decomp at " + PIN + ".\n" +
              (UP / "LICENSE").read_text(encoding="utf-8").replace("*/", "* /") + "\n*/\n")
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "screen_draw_source.c").write_text(notice + "\n\n".join(parts) + "\n", encoding="utf-8", newline="\n")
    evidence = {
        "upstream": PIN,
        "source_raw_sha256": SOURCE_RAW_SHA256,
        "functions": rows,
        "host_contract": {
            "count": "public wrapper admits one nonempty strip, count 1..32; original local poly capacity32 and packet capacity128x4 retained",
            "flag": "public wrapper admits source flag0/1; primitive remains original 0x1E/0x3E selector",
            "order": "first polygon ocol -> set fog RGB -> actual uint32 global-index service -> ordered copy/bcol-to-ocol -> SubH ordered packet -> AddPrim immutable emit -> fog restore",
            "packet": "raw STQ, uint32 integer RGBA stored via memcpy without channel masking/normalization, GS XYZ/fog floats; original reciprocal/clamp retained",
            "failure": "missing/refused reached service and nonfinite reached scalar record stable reason and longjmp; output retains accepted fog/texture/emission/restore prefixes, no rollback or cleanup invented",
            "escape": "setjmp helper reads unchanged caller-owned context pointer; no modified automatic aggregate is read after longjmp",
            "scope": "host source packet producer only; full scheduler/grid/capture/clear/composite, GPU leases and GS/VU/device behavior remain separate contracts",
        },
    }
    (out / "screen_draw_source.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8", newline="\n")
    (out / "screen_draw_source.patch").write_text("".join(patches), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    generate()
