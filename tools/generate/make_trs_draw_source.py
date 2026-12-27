"""Generate pinned ordinary transparent/opaque3D draws for an isolated host.

This recipe preserves the complete PS2 body and original service order. The host
owns checked matrix/texture/primitive services; it must not use the independent
weather draw approximations. Never edit the generated result or pinned source.
"""
from project_paths import WORKSPACE

import difflib
import hashlib
import json

from make_pad_source import PIN, ROOT, UP, source
from make_title_state import extract
from source_inputs import source_pin


SOURCE_FILE = "src/ps2/veronica/prog/effect.c"
FUNCTION = "bhDrawTrsEffect3D"
SOURCE_SHA256 = "d498d3a10e2506ecea760cb641cefc3d81fc405b929a8bc1c55b3f1e41bada94"
OPAQUE_FUNCTION = "bhDrawOpqEffect3D"
OPAQUE_SOURCE_SHA256 = "4ef595c413489b4c975e8c8eafa31b8f91a62d889f8dde85d1209caefff14481"
PRIMITIVE_FILE = "src/ps2/veronica/prog/ps2_NaDraw.c"
PRIMITIVE_FUNCTION = "njDrawTextureSub3D"
PRIMITIVE_SOURCE_SHA256 = "cf6ab2b10d8447123e4b705022b19002d10e80f87d29e78dbdda6a748bcc847f"


def generate():
    if source_pin() != PIN:
        raise ValueError("Review TRS draw source before changing the upstream pin")
    original = extract(source(SOURCE_FILE), FUNCTION)
    if hashlib.sha256(original.encode()).hexdigest() != SOURCE_SHA256:
        raise ValueError("TRS draw source body identity drift")

    # The pointer queue is host-width; unsafe owner reads become checked
    # accessors at the original expression. Every other service keeps its
    # original name and receives ctx through host-local functionlike aliases.
    replacements = [
        (
            "void bhDrawTrsEffect3D(unsigned int* owp, int ct)",
            "static void source_bhDrawTrsEffect3D(TrsDrawContext *ctx, O_WRK *const *owp, int ct)",
        ),
        ("op->mdflg", "trs_model_flags(ctx, op)"),
        ("plp->stflg", "trs_player_status(ctx)"),
        ("plp->mdflg", "trs_player_model(ctx)"),
        ("sys->ef_tn[op->tex_id] + op->ani_ct", "trs_texture_number(ctx, op)"),
        (
            "njSetMatrix(op->mtx, &((O_WRK*)op->lkwkp)->mlwP->owP[op->lkono].mtx);",
            "trs_parent_matrix(ctx, op);",
        ),
        ("sys->mr_pl.vx", "trs_mirror_axis(ctx, 0)"),
        ("sys->mr_pl.vy", "trs_mirror_axis(ctx, 1)"),
    ]
    adapted = original
    for before, after in replacements:
        if adapted.count(before) != 1:
            raise ValueError("TRS draw adaptation seam drift: " + before)
        adapted = adapted.replace(before, after, 1)
    inverse = adapted
    for before, after in reversed(replacements):
        if inverse.count(after) != 1:
            raise ValueError("TRS draw inverse seam drift: " + after)
        inverse = inverse.replace(after, before, 1)
    if inverse != original:
        raise ValueError("TRS draw complete source inverse drift")

    opaque_original = extract(source(SOURCE_FILE), OPAQUE_FUNCTION)
    if hashlib.sha256(opaque_original.encode()).hexdigest() != OPAQUE_SOURCE_SHA256:
        raise ValueError("Opaque draw source body identity drift")
    # Keep the complete independent PS2 body: entry blend8/6 is not a per-slot
    # material, and id204 retains its distinct 1P call at the original point.
    opaque_replacements = [
        (
            "void bhDrawOpqEffect3D(unsigned int* owp, int ct)",
            "static void source_bhDrawOpqEffect3D(TrsDrawContext *ctx, O_WRK *const *owp, int ct)",
        ),
        *[pair for pair in replacements[1:] if pair[0] not in ("plp->stflg", "plp->mdflg")],
    ]
    opaque_adapted = opaque_original
    for before, after in opaque_replacements:
        if opaque_adapted.count(before) != 1:
            raise ValueError("Opaque draw adaptation seam drift: " + before)
        opaque_adapted = opaque_adapted.replace(before, after, 1)
    opaque_inverse = opaque_adapted
    for before, after in reversed(opaque_replacements):
        if opaque_inverse.count(after) != 1:
            raise ValueError("Opaque draw inverse seam drift: " + after)
        opaque_inverse = opaque_inverse.replace(after, before, 1)
    if opaque_inverse != opaque_original:
        raise ValueError("Opaque draw complete source inverse drift")

    primitive_original = extract(source(PRIMITIVE_FILE), PRIMITIVE_FUNCTION)
    if hashlib.sha256(primitive_original.encode()).hexdigest() != PRIMITIVE_SOURCE_SHA256:
        raise ValueError("3D primitive source body identity drift")
    # The original packet stores RGBA integer bits in float slots. Keep each
    # expression at its original read point, but avoid strict-aliasing writes.
    # The signed count is promoted to unsigned by the original comparison;
    # state that conversion explicitly for MSVC /WX without changing the loop.
    primitive_replacements = [
        (
            "void njDrawTextureSub3D(NJS_TEXTURE_VTX* polygon, int count, int flag)",
            "static void source_njDrawTextureSub3D(TrsDrawContext *ctx, NJS_TEXTURE_VTX *polygon, int count, int flag)",
        ),
        ("i < count", "i < (unsigned int)count"),
    ]
    for component, shift in enumerate((16, 8, 0, 24)):
        expression = f"(((col >> {shift:2d}) & 0xFF) + 1) >> 1"
        primitive_replacements.append((
            f"*(unsigned int*)&bp[1][{component}] = {expression};",
            f"trs_packet_store_u32(&bp[1][{component}], {expression});",
        ))
    primitive_adapted = primitive_original
    for before, after in primitive_replacements:
        if primitive_adapted.count(before) != 1:
            raise ValueError("3D primitive adaptation seam drift: " + before)
        primitive_adapted = primitive_adapted.replace(before, after, 1)
    primitive_inverse = primitive_adapted
    for before, after in reversed(primitive_replacements):
        if primitive_inverse.count(after) != 1:
            raise ValueError("3D primitive inverse seam drift: " + after)
        primitive_inverse = primitive_inverse.replace(after, before, 1)
    if primitive_inverse != primitive_original:
        raise ValueError("3D primitive complete source inverse drift")

    notice = (
        "/* Generated from recvx-decomp at " + PIN + ".\n"
        + (UP / "LICENSE").read_text(encoding="utf-8").replace("*/", "* /")
        + "\n*/\n"
    )
    evidence = {
        "upstream": PIN,
        "functions": [
            {
                "function": PRIMITIVE_FUNCTION,
                "source_file": "ps2_NaDraw.c",
                "source_sha256": PRIMITIVE_SOURCE_SHA256,
                "generated_symbol": "source_njDrawTextureSub3D",
                "generated_sha256": hashlib.sha256(primitive_adapted.encode()).hexdigest(),
                "complete": True,
                "meaningful_migration": True,
                "portability_patch": True,
                "inverse_matches_source": True,
                "replacements": primitive_replacements,
                "caller": "source_bhDrawTrsEffect3D/source_bhDrawOpqEffect3D -> checked trs_primitive -> source_njDrawTextureSub3D; inline4 only",
                "owner": "call-local TrsDrawContext owns matrix/projection borrow and output; original sequential packet producer owns RGBA/projection/negative-Z return/clipAND/STQ/emit order",
                "boundary": "Host projection, clip and packet emit services preserve actual read order and normal drop; numeric VU/GS packing, global OT/frame scheduling and natural-route parity remain separate open boundaries",
            },
            {
                "function": FUNCTION,
                "source_file": "effect.c",
                "source_sha256": SOURCE_SHA256,
                "generated_symbol": "source_bhDrawTrsEffect3D",
                "generated_sha256": hashlib.sha256(adapted.encode()).hexdigest(),
                "complete": True,
                "meaningful_migration": True,
                "portability_patch": True,
                "inverse_matches_source": True,
                "replacements": replacements,
                "caller": "Monitor retained NONE trs3d slots; one live source token per draw call",
                "owner": "authoritative RecvxEffectInstance; isolated call-local TrsDrawContext, O_WRK and matrix stack; source matrix writes retained before failure",
                "boundary": "checked texture and matrix services preserve source order; mirror/player/parent/backface/1P services remain reached required where no real owner exists; full OT/device/frame-phase/runtime parity open",
            },
            {
                "function": OPAQUE_FUNCTION,
                "source_file": "effect.c",
                "source_sha256": OPAQUE_SOURCE_SHA256,
                "generated_symbol": "source_bhDrawOpqEffect3D",
                "generated_sha256": hashlib.sha256(opaque_adapted.encode()).hexdigest(),
                "complete": True,
                "meaningful_migration": True,
                "portability_patch": True,
                "inverse_matches_source": True,
                "replacements": opaque_replacements,
                "caller": "Monitor retained BG93..99 opaque slots; one live source token per draw call",
                "owner": "authoritative RecvxEffectInstance; same isolated call-local TrsDrawContext, O_WRK and matrix stack as TRS; source matrix/status writes retained before failure",
                "boundary": "Source entry blend8/6 and id204 1P branch remain intact; checked texture/matrix/primitive services are shared with TRS and the complete njDrawTextureSub3D producer; mirror/parent/backface/1P/external owners stay reached required, while numeric VU/GS packing and global OT remain open",
                "reference_body_sha256": "b8c4ab7eb1de40642a07c254700dd685e7f0ce3da799c7a7d465a6138b7f3bef",
            },
        ],
        "host_contract": {
            "context": "Host supplies TrsDrawContext and sys macro(&ctx->system); no shared weather globals or matrix approximation",
            "escape": "Checked host service records stable reason and escapes to setjmp(ctx->escape) owned by a helper whose unchanged ctx pointer refers to caller-owned storage; no success stubs or later source operations after refusal",
            "aliases": "All remaining nj* names are host-local functionlike macros passing ctx to static services; undefine aliases after including this file",
            "texture": "trs_texture_number reaches the original ef_tn/ani_ct expression and borrows the existing accepted room/list registry selector for nonnegative animation slots; negative animation, cross-list selection and missing mappings remain required rather than claiming arbitrary signed ef_tn addition; op->txp[0] remains original and external set_texture refuses its missing owner",
            "matrix": "Initialize true source camera matrix, preserve push/pop and original unscaled op.mtx write before camera multiply/billboard/scale; source parent accessor refuses before unsafe nested dereference",
            "writes": "Write back only source-mutated matrix/status fields actually reached; never run controller publish or roll back partial writes",
            "opaque": "Dispatch the retained BG opaque queue to source_bhDrawOpqEffect3D, retain fixed entry blend8/6 before hidden-slot tests, and mark derived output as BG; do not consume op source/destination blend fields for this body",
            "primitive": "Define NJS_SCRVECTOR as five floats, trs_packet_store_u32 as exact uint32 bit-store via memcpy, and functionlike njRotTransPers/_Clip_Screen/Ps2AddPrim3D aliases to checked host projection/clip/emit services. The host wrapper admits only inline4 with an accepted material before the complete producer; a normal negative-Z or common-screen-plane drop returns normally and leaves output disabled without rolling back prior source work writes",
        },
        "reference_review": {
            "kind": "Reviewed comparison metadata only; enhanced is not a production generation input",
            "outer_pin": "3c8f8e9c8229d733ab6f558705ecfbc141c65641",
            "source_pin": "7ca3b204b4b9c48768f9538f61a8ad3daad4c6b3",
            "reference_file_sha256": "a4b4151707aa89c585b4c236ddaf1ae680bd832017bf8880c0833948eeac47b2",
            "reference_body_sha256": "23e9fd29162c91632c7dd941408048eda3adca2778cd0c484a1e777e8de0a5d6",
            "differences": "The fork uses O_WRK** for object pointers. TARGET_PC adds pc_effect_tag interpolation; backface continue is rearranged into else/goto. Keep PS2 body and source order; do not import fork interpolation or duplicate device submissions.",
        },
    }
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    (out / "effect_trs_draw.inc").write_text(notice + primitive_adapted + "\n\n" + adapted + "\n\n" + opaque_adapted + "\n", encoding="utf-8", newline="\n")
    (out / "effect_trs_draw.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8", newline="\n")
    patch = "".join(difflib.unified_diff(
        primitive_original.splitlines(True), primitive_adapted.splitlines(True),
        fromfile="upstream/ps2_NaDraw.c:" + PRIMITIVE_FUNCTION,
        tofile="native/effect_trs_draw.inc:" + PRIMITIVE_FUNCTION,
    ))
    patch += "".join(difflib.unified_diff(
        original.splitlines(True), adapted.splitlines(True),
        fromfile="upstream/effect.c:" + FUNCTION,
        tofile="native/effect_trs_draw.inc:" + FUNCTION,
    ))
    patch += "".join(difflib.unified_diff(
        opaque_original.splitlines(True), opaque_adapted.splitlines(True),
        fromfile="upstream/effect.c:" + OPAQUE_FUNCTION,
        tofile="native/effect_trs_draw.inc:" + OPAQUE_FUNCTION,
    ))
    (out / "effect_trs_draw.patch").write_text(patch, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    generate()
