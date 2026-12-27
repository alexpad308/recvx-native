"""Pinned complete crane custom drawing, with reversible portability seams."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json
from make_pad_source import PIN, ROOT, UP, source
from make_title_state import extract
from source_inputs import source_pin


def generate():
    if source_pin() != PIN:
        raise ValueError("Review crane draw before changing the source pin")
    bodies = []
    evidence = []
    patches = []
    specs = [
        ("ps2_NaDraw2D.c", "njDrawPolygon2D", "a07d4e36e8c0a07c5cba840c71ce139cee1e6e858c0bee46f91c92b01608d43c", [
            ("void\tnjDrawPolygon2D(NJS_POINT2COL *p, Int n, Float pri, Uint32 attr)",
             "static void source_njDrawPolygon2D(CraneDrawContext *ctx, NJS_POINT2COL *p, int n, float pri, uint32_t attr)"),
            ("unsigned long prim;", "uint64_t prim;"),
            ("i < n", "i < (unsigned int)n"),
            ("sceVu0ITOF12Vector((float*)bp, (int*)bp);", "crane_itof12((float*)bp);"),
        ]),
        ("effect.c", "bhDrawPARAM2D", "c2de7447b4156be75d2605c25c7ee920a98224de6b6c18bd22a75f0540e6dfdd", [
            ("void bhDrawPARAM2D(NJS_PRIM* prm, NJS_POINT2COL* p2c, float pri)",
             "static void source_bhDrawPARAM2D(CraneDrawContext *ctx, NJS_PRIM* prm, NJS_POINT2COL* p2c, float pri)"),
        ]),
        ("effsub1b.c", "bhDraw134", "4a69e61aac724d4b53917ca03992ea913820cc8a54a505c48d9ee47e78995ea3", [
            ("void bhDraw134(O_WRK* op)", "static void source_bhDraw134(CraneDrawContext *ctx, O_WRK* op)"),
            ("NJS_COLOR col[4]", "CraneColor col[4]"),
            ("(((int)tmp << 24) | 0xFF0000) | ((int)tmp << 8)", "(((uint32_t)tmp << 24) | 0xFF0000u) | ((uint32_t)tmp << 8)"),
            ("((tmp << 24) | 0xFF0000) | (tmp << 8)", "((((uint32_t)tmp) << 24) | 0xFF0000u) | (((uint32_t)tmp) << 8)"),
            ("col[3].color = col[2].color = col[1].color = col[0].color = -1;",
             "col[3].color = col[2].color = col[1].color = col[0].color = UINT32_MAX;"),
        ]),
    ]
    specs.extend([('ps2_NaDraw2D.c', 'njDrawPolygon2DM', '76124116d66efde3064744f941ea29b5d4005a44582601cca02db085063cd8f7', [('void njDrawPolygon2DM(NJS_POINT2COL* p, int n, float pri, unsigned int attr)', 'static void source_njDrawPolygon2DM(CraneDrawContext *ctx, NJS_POINT2COL* p, int n, float pri, unsigned int attr)'), ('unsigned long prim;', 'uint64_t prim;'), ('i < n', 'i < (unsigned int)n'), ('sceVu0ITOF12Vector((float*)bp, (int*)bp);', 'crane_itof12((float*)bp);')]), ('screen.c', 'bhDrawScopeNumber', 'd50c5531794e45fa26decccf1993b97a88ec5fbc608f86aaace38a897eb51c61', [('void bhDrawScopeNumber(float px, float py, int num)', 'static void source_bhDrawScopeNumber(CraneDrawContext *ctx, float px, float py, int num)'), ('NJS_COLOR col[4];', 'CraneColor col[4];'), ('NJS_COLOR uv[4];', 'CraneColor uv[4];'), ('col[3].color = col[2].color = col[1].color = col[0].color = -1;', 'col[3].color = col[2].color = col[1].color = col[0].color = UINT32_MAX;')]), ('effsub1b.c', 'bhDraw137', 'dca6b31cc7b3ef34b6144ea02c7b7eb9b890637e7c09aaf4e4876568afac5a32', [('void bhDraw137(O_WRK* op)', 'static void source_bhDraw137(CraneDrawContext *ctx, O_WRK* op)'), ('NJS_COLOR col[4], uv[4];', 'CraneColor col[4], uv[4];'), ('cam.pers', 'ctx->perspective')])])
    specs.extend([
        ("screen.c", "bhDrawThermoNumber", "b5bafd84956e621f7ad022e3a7a4e41449cdcb3d550c1dedd6197cb202344b0e", [
            ("void bhDrawThermoNumber(float px, float py, int num, unsigned int argb)",
             "static void source_bhDrawThermoNumber(CraneDrawContext *ctx, float px, float py, int num, unsigned int argb)"),
            ("NJS_COLOR ", "CraneColor "),
            ("static short uv_tab[10][8]", "static const uint16_t uv_tab[10][8]"),
            *[(f"uv_tab[num][{index}] - 1", f"(uint16_t)(uv_tab[num][{index}] - 1)")
              for index in (2, 4, 5, 7)],
        ]),
        ("screen.c", "bhDrawThermometer", "38cbf288447525eaf6d08d7a9fb093aad8a99a292d04fb50d16db692721dc861", [
            ("void bhDrawThermometer()", "static void source_bhDrawThermometer(CraneDrawContext *ctx)"),
            ("NJS_COLOR ", "CraneColor "),
            ("= -1;", "= UINT32_MAX;"),
            ("= -256;", "= 0xFFFFFF00u;"),
            ("argb = -0x3FE0;", "argb = 0xFFFFC020u;"),
            ("((int)(255.0f * njSin(ten)) << 24) | 0xFFFF00", "((uint32_t)(255.0f * njSin(ten)) << 24) | 0xFFFF00u"),
            ("48.0f * sys->ond_cx", "48.0f * (float)sys->ond_cx"),
            ("bhDrawThermoNumber(", "source_bhDrawThermoNumber(ctx, "),
        ]),
    ])
    specs.append(
        ("effsub1b.c", "bhDraw138", "dc2fd038c6c883b6c62ffb5daad0727ca21359d5503a7f35558fea51ebb09e1f", [
            ("void bhDraw138(O_WRK* op)", "static void source_bhDraw138(CraneDrawContext *ctx, O_WRK* op)"),
            ("NJS_COLOR col[4], uv[4];", "CraneColor col[4], uv[4];"),
            ("static NJS_PRIM ef138", "NJS_PRIM ef138"),
            ("col[0].color = -1;", "col[0].color = UINT32_MAX;"),
            ("(4 - i)", "(4u - (unsigned)i)"),
            ("argb = i | (((i << 16) | 0xFF000000) | (i << 8));",
             "argb = (uint32_t)i | (((uint32_t)i << 16) | 0xFF000000u) | ((uint32_t)i << 8);"),
        ]),
    )
    for filename, name, expected, replacements in specs:
        original = extract(source("src/ps2/veronica/prog/" + filename), name)
        if hashlib.sha256(original.encode()).hexdigest() != expected:
            raise ValueError(name + " source body drift")
        if name in ("njDrawPolygon2D", "njDrawPolygon2DM"):
            import re
            for match in re.finditer(r"\*\(int\*\)&bp\[(\d)\]\[(\d)\] = ([^;]+);", original):
                replacement = (match[0], f"crane_store_u32(&bp[{match[1]}][{match[2]}], (uint32_t)({match[3]}));")
                if replacement not in replacements:
                    replacements.append(replacement)
        adapted = original
        for before, after in replacements:
            count = original.count(before)
            if not count: raise ValueError(name + " missing operand: " + before)
            if adapted.count(before) != count:
                raise ValueError(name + " adaptation drift: " + before)
            adapted = adapted.replace(before, after)
        inverse = adapted
        for before, after in reversed(replacements):
            count = original.count(before)
            if inverse.count(after) != count:
                raise ValueError(name + " inverse drift: " + after)
            inverse = inverse.replace(after, before)
        if inverse != original:
            raise ValueError(name + " incomplete inverse")
        bodies.append(adapted)
        evidence.append(dict(function=name, source_file=filename, source_sha256=expected,
            generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(), complete=True,
            inverse_matches_source=True, replacements=replacements,
            caller="Monitor actual source custom queue -> recvx_crane_draw_source -> bhDraw134/137 -> bhDrawScopeNumber/bhDrawPARAM2D/njDrawPolygon2D/M",
            owner="authoritative actor effects[slot] and epoch; temporary value-only packet capture; presenter immutable commands and real texture leases"))
        if name == "bhDraw138":
            evidence[-1].update(caller="bhEff138 -> ef_fnc -> custom 2D source queue, room atlas 441")
        if name in ("bhDrawThermometer", "bhDrawThermoNumber"):
            evidence[-1].update(caller="Game final screen layer after the world draw",
                owner="room SYS thermometer state to a value-only committed draw view")
        patches.append("".join(difflib.unified_diff(original.splitlines(True), adapted.splitlines(True),
            fromfile="upstream/" + filename + ":" + name, tofile="native/crane_draw_source.inc:" + name)))
    notice = "/* Generated from recvx-decomp " + PIN + ".\n" + (UP / "LICENSE").read_text(encoding="utf-8").replace("*/", "* /") + "\n*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "crane_draw_source.inc").write_text(notice + "\n\n".join(bodies) + "\n", encoding="utf-8", newline="\n")
    (out / "crane_draw_source.json").write_text(json.dumps(dict(upstream=PIN, functions=evidence), indent=2) + "\n", encoding="utf-8", newline="\n")
    (out / "crane_draw_source.patch").write_text("".join(patches), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    generate()
