"""Adopt the RAP blood families 309/311 from effsub3.c onto native work.

The PS2 allocator copies the 0x30-byte parameter block into OR_WORK.free4 and
every updater/drawer reinterprets that same storage as R09_WORK or R0B_WORK.
This port keeps the layouts verbatim in a typed per-effect payload
(RecvxRapBloodWork) selected by effect id, so no void* workspace image and no
PS2 function pointer crosses the actor boundary. The published draw replaces
the Ninja 3D texture submission with the existing NJS_TEXTURE_VTX quad channel
that the tyrant trail already uses; texture group/relative slot travel with the
payload because the SYSTEM effect atlas is owned by the room, not by this code.
"""

import difflib
import re

from make_pad_source import source
from make_title_state import extract

ROOT = "src/ps2/veronica/prog/"
PARTICLE = ROOT + "effsub3.c"

# Source-system texture list indexes: sys->ef_tn[5] for 309, sys->ef_tn[4] for
# 311. Kept as the relative base because the native atlas is resolved by group.
GROUP_309 = 5
GROUP_311 = 4


def _emit(name, old, new):
    """Record the line spans that differ and prove they invert to the source."""
    orig, adapted = old.splitlines(True), new.splitlines(True)
    ops = difflib.SequenceMatcher(None, orig, adapted, autojunk=False).get_opcodes()
    spans = [dict(source_start=a, source_end=b, generated_start=c, generated_end=d,
                  source=orig[a:b], generated=adapted[c:d])
             for tag, a, b, c, d in ops if tag != "equal"]
    inverse = adapted.copy()
    for span in reversed(spans):
        first, last = span["generated_start"], span["generated_end"]
        if inverse[first:last] != span["generated"]:
            raise ValueError("RAP blood inverse span drift: " + name)
        inverse[first:last] = span["source"]
    if "".join(inverse) != old:
        raise ValueError("RAP blood inverse drift: " + name)
    return spans


def _replace(text, before, after, count=1, name=""):
    if text.count(before) != count:
        raise ValueError("RAP blood operand drift: %s: %r" % (name, before))
    return text.replace(before, after)


def _rand(text):
    # Exclusive of the already-adapted host helper name.
    return re.sub(r"(?<!_source_)rand\(\)", "recvx_actor_source_rand()", text)


def append_rap_blood(parts, layouts, record, receipts):
    particle = source(PARTICLE)
    header = source("include/ps2/veronica/prog/effsub3.h")

    def layout(name, tag=None):
        tag = tag or name
        combined = re.search(r"typedef struct " + re.escape(tag) + r"\s*\{.*?\}\s*" + name + r";",
                             header, re.S)
        if combined:
            return combined[0]
        split = re.search(r"struct " + re.escape(tag) + r"\s*\{.*?\};", header, re.S)
        if not split:
            raise ValueError("RAP blood layout drift: " + name)
        return "typedef struct " + tag + " " + name + ";\n" + split[0]

    # ------------------------------------------------------------------ types
    # Dependency order: the parameter block precedes PMB_WRK, PMB_WRK precedes
    # the two R*_WORK payloads, VTXBUF_WORK precedes the 28-entry block.
    for name, tag in (("Eff309PRM_WORK", None), ("EFF30bPRM_WORK", None),
                      ("PMB_WRK", None),
                      ("rap_dsp_typ", "_rap_dsp_typ"),
                      ("rap_tex_typ", "_rap_tex_typ"), ("R09_WORK", None),
                      ("VTXBUF_WORK", None),
                      ("eff30b_vtx_buf_typ", "_eff30b_vtx_buf_typ"),
                      ("R0B_WORK", None)):
        layouts.append(re.sub(r"//[^\n]*", "", layout(name, tag)))
    layouts.append("""
enum { RECVX_RAP_BLOOD_MAX_QUADS = 448 };
typedef struct RecvxRapBloodWork {
    uint64_t effect_epoch, room_generation;
    unsigned id;
    unsigned texture_group; /* native SYSTEM effect-atlas group (5 for 309, 4 for 311) */
    R09_WORK r09;
    R0B_WORK r0b;
    /* Each 311 block belongs to a separate AllocOwork scratch slot. */
    R0B_WORK *block_parent;
    uint64_t parent_epoch;
    eff30b_vtx_buf_typ block;
} RecvxRapBloodWork;
void bhEff309(O_WRK *effect);
void bhEff30b(O_WRK *effect);
void recvx_raw_rap_blood309_draw(R09_WORK *work);
void recvx_raw_rap_blood30b_draw(R0B_WORK *work);
O_WRK *recvx_rap_blood_set(NJS_MATRIX *matrix, NJS_POINT3 *position, NJS_POINT3 *direction, int type);
O_WRK *recvx_rap_blood_set2(NJS_MATRIX *matrix, NJS_POINT3 *position, NJS_POINT3 *direction, int type);
""")

    # ------------------------------------------------------------------ host
    parts.append('''
/* --- RAP blood 309/311 native work (effsub3.c) --------------------------- */
static RecvxRapBloodWork *rap_blood_work(O_WRK *effect, int create)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    unsigned slot = 0;
    if (!s) recvx_actor_source_require("rap-blood.room-owner");
    for (; slot < 512u; ++slot) if (effect == &s->effects[slot]) break;
    if (slot == 512u) recvx_actor_source_invalid("rap-blood.slot");
    RecvxRapBloodWork *work = &s->rap_blood[slot];
    if (create) {
        memset(work, 0, sizeof(*work));
        work->effect_epoch = s->effect_epoch[slot];
        work->room_generation = s->room_generation;
    }
    if (work->effect_epoch != s->effect_epoch[slot] ||
        work->room_generation != s->room_generation)
        recvx_actor_source_require("rap-blood.effect-generation");
    return work;
}
static void rap_blood_request(NJS_MATRIX *matrix, NJS_POINT3 *position,
    NJS_POINT3 *direction, int type)
{
    if (!matrix || !position || !direction)
        recvx_actor_source_require("rap-blood.request-operand");
    for (unsigned row = 0; row < 12u; ++row)
        if (!isfinite((*matrix)[row])) recvx_actor_source_invalid("rap-blood.joint-matrix");
    if (!isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z) ||
        !isfinite(direction->x) || !isfinite(direction->y) || !isfinite(direction->z))
        recvx_actor_source_invalid("rap-blood.request-vector");
    if ((type & 0x3FFFFFFF) > 5) recvx_actor_source_invalid("rap-blood.parameter-index");
}
/* njMemCopy4 advances int pointers, not byte pointers (ps2_NaMem.c). */
_Static_assert(sizeof(Eff309PRM_WORK) == 12u * sizeof(uint32_t), "309 parameter row");
_Static_assert(sizeof(EFF30bPRM_WORK) == 12u * sizeof(uint32_t), "311 parameter row");
static void recvx_rap_blood_copy(O_WRK *effect, int family, const void *data, int words)
{
    RecvxRapBloodWork *work = rap_blood_work(effect, 1);
    if (words != 12) recvx_actor_source_invalid("rap-blood.parameter-extent");
    work->id = (unsigned)family;
    if (family == 309) memcpy(&work->r09.prm_a, data, sizeof(work->r09.prm_a));
    else if (family == 311) memcpy(&work->r0b.prm_a, data, sizeof(work->r0b.prm_a));
    else recvx_actor_source_invalid("rap-blood.effect-family");
}
/* Keep x64 pointers out of the original O_WRK header. The shared pool owns
 * availability, including the original partial-chain and no-space cases. */
static eff30b_vtx_buf_typ *rap_blood_block_alloc(O_WRK *parent)
{
    O_WRK *scratch = AllocOwork();
    if (!scratch) return NULL;
    RecvxRapBloodWork *payload = rap_blood_work(parent, 0);
    RecvxRapBloodWork *work = rap_blood_work(scratch, 1);
    work->block_parent = &payload->r0b;
    work->parent_epoch = payload->effect_epoch;
    work->block.flg = scratch->flg;
    return &work->block;
}
static void rap_blood_block_release(O_WRK *parent, eff30b_vtx_buf_typ *block)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    RecvxRapBloodWork *payload = rap_blood_work(parent, 0);
    unsigned slot = 0;
    while (slot < 512u && &s->rap_blood[slot].block != block) ++slot;
    if (slot == 512u) recvx_actor_source_invalid("rap-blood.311.block-slot");
    O_WRK *scratch = &s->effects[slot];
    RecvxRapBloodWork *work = rap_blood_work(scratch, 0);
    if (scratch->flg != 2u || block->flg != 2u ||
        work->block_parent != &payload->r0b || work->parent_epoch != payload->effect_epoch)
        recvx_actor_source_require("rap-blood.311.block-owner");
    scratch->flg = block->flg = 0;
    work->block_parent = NULL;
}
#define lcmat (&recvx_actor_source_active->rap_blood_matrix)
static void recvx_raw_rap_tex_draw(int tex_id, rap_tex_typ *rtP);
''')

    def record_adapt(name, old, new, *, symbol, caller, owner, complete=True,
                     classification="complete-source-production-wired", **extra):
        spans = _emit(name, old, new)
        record(name, old, new)
        row = dict(source_file=PARTICLE, generated_symbol=symbol, complete=complete,
                   classification=classification, inverse_matches_source=True,
                   adaptation_spans=spans, replacements=spans, caller=caller, owner=owner)
        row.update(extra)
        receipts[-1].update(row)

    # ------------------------------------------------------- allocator (309/311)
    old = extract(particle, "bhSetRapEff")
    new = _replace(old, "OR_WORK* bhSetRapEff(", "O_WRK *recvx_rap_blood_allocate(", name="alloc")
    new = _replace(new, "    OR_WORK* orP;", "    O_WRK* orP;", name="alloc-work-decl")
    new = _replace(new, "(OR_WORK*)AllocOworkOne()", "(O_WRK*)AllocOworkOne()", name="alloc-work")
    new = _replace(new, "orP->id = eff_no;", "orP->id = (unsigned short)eff_no;", name="alloc-id")
    new = _replace(new, "njMemCopy4(&orP->free4, datP, lng_siz);",
                   "recvx_rap_blood_copy(orP, eff_no, datP, lng_siz);", name="alloc-copy")
    record_adapt("bhSetRapEff", old, new, symbol="recvx_rap_blood_allocate",
                 caller="recvx_rap_blood_set/set2 at the original RAP allocation points",
                 owner="shared512 O_WRK pool plus native typed RecvxRapBloodWork keyed by effect slot")

    # ------------------------------------------------------------ 309 request
    old = extract(particle, "rySetEffBlood")
    new = _replace(old, "OR_WORK* rySetEffBlood(NJS_MATRIX* mtxP, NJS_POINT3* posP, NJS_POINT3* dirP, int typ_no)",
                   "O_WRK *recvx_rap_blood_set(NJS_MATRIX* mtxP, NJS_POINT3* posP, NJS_POINT3* dirP, int typ_no)",
                   name="309-signature")
    new = _replace(new, "    OR_WORK* orP; ", "    O_WRK* orP; ", name="309-work")
    new = _replace(new, "    orP = bhSetRapEff(309, (void*)&Eff309Prm[typ_no], 12);",
                   "    rap_blood_request(mtxP, posP, dirP, typ_no);\n"
                   "    orP = recvx_rap_blood_allocate(309, (void*)&Eff309Prm[typ_no], 12);",
                   name="309-allocate")
    new = _replace(new, "        pmbP = (PMB_WRK*)((char*)orP + 192);\n        \n        pmbP->vtx_mtxP = mtxP;",
                   "        pmbP = &rap_blood_work(orP, 0)->r09.prm_b;\n        \n        pmbP->vtx_mtxP = mtxP;",
                   name="309-pmb")
    new = _replace(new, "        r09P = (R09_WORK*)orP->free4;",
                   "        r09P = &rap_blood_work(orP, 0)->r09;", name="309-payload")
    new = _replace(new, "        r09P->texP   = &sys->ef_tlist;",
                   "        /* Native: the SYSTEM effect atlas is selected by texture_group. */\n"
                   "        rap_blood_work(orP, 0)->texture_group = %du;\n"
                   "        r09P->texP   = NULL;" % GROUP_309, name="309-texlist")
    new = _replace(new, "        r09P->tex_id = sys->ef_tn[5];",
                   "        r09P->tex_id = 0; /* relative slot inside group %d */" % GROUP_309,
                   name="309-texslot")
    record_adapt("rySetEffBlood", old, new, symbol="recvx_rap_blood_set",
                 caller="bhEne29_SetDmgEffect case 1 (E29EffTbl hits) and bhEne19 claw damage",
                 owner="shared512 O_WRK pool, native R09_WORK payload, room/slot generation",
                 texture="SYSTEM effect atlas group 5 plus pal_bank as the relative slot")

    # ------------------------------------------------------------ 311 request
    old = extract(particle, "rySetEffBlood2")
    new = _replace(old, "OR_WORK* rySetEffBlood2(NJS_MATRIX* mtxP, NJS_POINT3* posP, NJS_POINT3* dirP, int typ_no)",
                   "O_WRK *recvx_rap_blood_set2(NJS_MATRIX* mtxP, NJS_POINT3* posP, NJS_POINT3* dirP, int typ_no)",
                   name="311-signature")
    new = _replace(new, "    OR_WORK* orP;", "    O_WRK* orP;", name="311-work")
    new = _replace(new, "    EFF30bPRM_WORK Eff30bPrm[6] = ",
                   "    static const EFF30bPRM_WORK Eff30bPrm[6] = ", name="311-table")
    new = _replace(new, "    orP = bhSetRapEff(311, (void*)&Eff30bPrm[typ_no], 12);",
                   "    rap_blood_request(mtxP, posP, dirP, typ_no);\n"
                   "    orP = recvx_rap_blood_allocate(311, (void*)&Eff30bPrm[typ_no], 12);",
                   name="311-allocate")
    new = _replace(new, "        pmbP = (PMB_WRK*)((char*)orP + 192);",
                   "        pmbP = &rap_blood_work(orP, 0)->r0b.prm_b;", name="311-pmb")
    new = _replace(new, "        r0bP = (R0B_WORK*)orP->free4;",
                   "        r0bP = &rap_blood_work(orP, 0)->r0b;", name="311-payload")
    new = _replace(new, "        r0bP->texP   = &sys->ef_tlist;",
                   "        /* Native: the SYSTEM effect atlas is selected by texture_group. */\n"
                   "        rap_blood_work(orP, 0)->texture_group = %du;\n"
                   "        r0bP->texP   = NULL;" % GROUP_311, name="311-texlist")
    new = _replace(new, "        r0bP->tex_id = sys->ef_tn[4];",
                   "        r0bP->tex_id = 0; /* relative slot inside group %d */" % GROUP_311,
                   name="311-texslot")
    new = _replace(new, "        r0bP->type = mode;",
                   "        r0bP->type = mode;\n"
                   "        /* Authored rows use two or sixteen 28-particle blocks. */\n"
                   "        if (r0bP->prm_a.vtx_num != 56 && r0bP->prm_a.vtx_num != RECVX_RAP_BLOOD_MAX_QUADS)\n"
                   '            recvx_actor_source_require("rap-blood.311.vtx-buf-span");',
                   name="311-span")
    record_adapt("rySetEffBlood2", old, new, symbol="recvx_rap_blood_set2",
                 caller="bhEne29_SetDmgEffect case 0 (type 2/3 eff_nml_p) and bhEne19 claw damage",
                 owner="shared512 O_WRK pool, native R0B_WORK payload plus shared scratch slots, room/slot generation",
                 texture="SYSTEM effect atlas group 4 plus (time & 3) as the relative slot")

    # ---------------------------------------------------------------- 309 update
    old = extract(particle, "bhEff309")
    new = _replace(old, "void bhEff309(OR_WORK* orP) ", "void bhEff309(O_WRK* orP) ", name="309u-signature")
    new = _replace(new, "    r09P = (R09_WORK*)orP->free4;",
                   "    r09P = &rap_blood_work(orP, 0)->r09;", name="309u-payload")
    # SLUS_201.84 sets anm_no=12 before sampling. The next 16 bytes after
    # Tex5Buv are jump addresses interpreted as positive subnormal UV floats.
    # They all sample (0, 0) at texture precision, so define that first frame
    # without letting the host C code read into the next compiled object.
    new = _replace(new, "Tex5Buv[12]", "Tex5Buv[13]", name="309u-uv-extent")
    new = _replace(new, "\t\t{ 0.0625f, 0.3125f, 0.12109375f, 0.12109375f }\n",
                   """\t\t{ 0.0625f, 0.3125f, 0.12109375f, 0.12109375f },
\t\t{ 0.0f, 0.0f, 0.0f, 0.0f } /* Original first frame (index 12). */
""", name="309u-uv-first-frame")
    new = _replace(new, "            orP->func = (void*)bhEff309Drw;",
                   "            /* Native ef_fnc token publishes the same textured quads. */",
                   name="309u-func")
    new = _replace(new, "njRotateY(lcmat, 182.04445f * (r09P->prm_a.ang_rand * ((-rand() / -2147483648.0f) - 0.5f)));",
                   "njRotateY(lcmat, (int)(182.04445f * (r09P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f))));",
                   name="309u-roty")
    new = _replace(new, "njRotateX(lcmat, 182.04445f * (r09P->prm_a.ang_rand * ((-rand() / -2147483648.0f) - 0.5f)));",
                   "njRotateX(lcmat, (int)(182.04445f * (r09P->prm_a.ang_rand * ((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f))));",
                   name="309u-rotx")
    new = _replace(new, "ryRapDspSet(&pos, &rtP->dsp_wrk, r09P->prm_a.scale);",
                   "tyrant_ryRapDspSet(&pos, &rtP->dsp_wrk, r09P->prm_a.scale);", name="309u-dsp")
    new = _replace(new, "ryRapAnmColSet(&rtP->anm_wrk, r09P->prm_a.col_src, r09P->prm_a.col_dst, 12);",
                   "tyrant_ryRapAnmColSet(&rtP->anm_wrk, (int)r09P->prm_a.col_src, (int)r09P->prm_a.col_dst, 12);",
                   name="309u-colset")
    new = _replace(new, "if (ryRapTexAnm(&rtP->anm_wrk, &rtP->dsp_wrk, 1) >= 0) ",
                   "if (tyrant_ryRapTexAnm(&rtP->anm_wrk, &rtP->dsp_wrk, 1, "
                   "sizeof(Tex5Buv) / sizeof(Tex5Buv[0])) >= 0) ", name="309u-anm")
    new = _replace(new, "        sys->ef_fnc[sys->ef_fncn++] = (O_WRK*)orP;",
                   '        if (sys->ef_fncn >= 512u) recvx_actor_source_invalid("rap-blood.309.queue-capacity");\n'
                   "        sys->ef_fnc[sys->ef_fncn++] = orP;", name="309u-queue")
    new = _replace(new, "        }\n        case 1:\n",
                   "        }\n        /* fall through */\n        case 1:\n", name="309u-fallthrough")
    new = _rand(new)
    if "rand()" in new.replace("recvx_actor_source_rand()", ""):
        raise ValueError("RAP blood 309 rand operand drift")
    record_adapt("bhEff309", old, new, symbol="bhEff309",
                 caller="actor Effect ef_fnc update for id 309 (en29 type1 hits, en19 claws)",
                 owner="native R09_WORK payload in the shared512 effect slot; six rap_tex_typ particles",
                 uv_first_frame={
                     "artifact": "SLUS_201.84",
                     "sha256": "d3e3e77da56e3af5f2048f506d70d51dd88bdb45de0ac535b80ccb92f74d2b12",
                     "table_va": "0x3592b0", "read_va": "0x359370", "animation_index": 12,
                     "raw_le_hex": "d8e92400e8e9240008ea240014ea2400",
                     "native": "zero UV at texture precision; preserve first draw, cursor and color steps",
                 })

    # ------------------------------------------------------------------ 309 draw
    old = extract(particle, "bhEff309Drw")
    new = _replace(old, "void bhEff309Drw(OR_WORK* orP) ", "void recvx_raw_rap_blood309_draw(R09_WORK* r09P) ", name="309d-signature")
    new = _replace(new, "    R09_WORK* r09P;\n\n    r09P = (R09_WORK*)orP->free4;", "", name="309d-payload")
    new = _replace(new, "    \n    njTextureFilterMode(1);\n    \n    njColorBlendingMode(0, 8);\n    njColorBlendingMode(1, 6);",
                   "    /* Filter 1 and blending (0,8)/(1,6) are published with each quad. */", name="309d-state")
    new = _replace(new, "    ryRapTexDrw(r09P->texP, r09P->tex_id + r09P->prm_a.pal_bank, r09P->busyP);",
                   "    recvx_raw_rap_tex_draw(r09P->tex_id + r09P->prm_a.pal_bank, r09P->busyP);",
                   name="309d-call")
    record_adapt("bhEff309Drw", old, new, symbol="recvx_raw_rap_blood309_draw",
                 caller="recvx_actor_source_rap_blood_quads for live id 309",
                 owner="native R09_WORK busy chain; quads published through the shared trail channel")

    # --------------------------------------------------------------- quad writer
    old = extract(particle, "ryRapTexDrw")
    new = _replace(old, "static void ryRapTexDrw(NJS_TEXLIST* texP, int tex_id, rap_tex_typ* rtP)",
                   "static void recvx_raw_rap_tex_draw(int tex_id, rap_tex_typ* rtP)", name="tex-signature")
    body_start = new.index("\tNJS_POINT3 scl;")
    body_end = new.rindex("\n}")
    new = new[:body_start] + '''    /* The SYSTEM atlas list/slot are resolved by the room; each particle is a
     * camera-facing quad with local corners and the original world center. */
    for (; rtP != NULL; rtP = rtP->nextP)
    {
        NJS_TEXTURE_VTX quad[4];
        for (unsigned corner = 0; corner < 4u; ++corner)
        {
            quad[corner] = rtP->dsp_wrk.VtxBuf[corner];
            quad[corner].x *= rtP->dsp_wrk.vtx_scl;
            quad[corner].y *= rtP->dsp_wrk.vtx_scl;
            quad[corner].z *= rtP->dsp_wrk.vtx_scl;
        }
        recvx_actor_emit_rap_blood_quad(quad, &rtP->dsp_wrk.vtx_pos, (unsigned int)tex_id);
    }''' + new[body_end:]
    record_adapt("ryRapTexDrw", old, new, symbol="recvx_raw_rap_tex_draw",
                 caller="recvx_raw_rap_blood309_draw per busy particle",
                 owner="native DSP_WRK particle vertices; texture group carried by the payload",
                 texture="per-particle relative slot forwarded to the quad publication")

    # ---------------------------------------------------------------- 311 update
    old = extract(particle, "bhEff30b")
    new = _replace(old, "void bhEff30b(OR_WORK* orP) ", "void bhEff30b(O_WRK* orP) ", name="311u-signature")
    new = _replace(new, "    r0bP = (R0B_WORK*)orP->free4;",
                   "    r0bP = &rap_blood_work(orP, 0)->r0b;", name="311u-payload")
    new = _replace(new, "        orP->func = (void*)bhEff30bDrw;",
                   "        /* Native ef_fnc token publishes the same textured quads. */", name="311u-func")
    new = _replace(new, "        num = (unsigned int)(r0bP->prm_a.vtx_num + 27) / 28; ",
                   "        num = (int)((unsigned int)(r0bP->prm_a.vtx_num + 27) / 28u); ", name="311u-num")
    alloc = "(eff30b_vtx_buf_typ*)AllocOwork()"
    if new.count(alloc) != 2:
        raise ValueError("RAP blood 311 block allocation drift")
    new = new.replace(alloc, "rap_blood_block_alloc(orP)")
    new = _replace(new, "vbP->flg = 0;", "rap_blood_block_release(orP, vbP);", name="311u-release")
    new = _replace(new, "                    vtxP->time = r0bP->prm_a.vtx_erase / 2;",
                   "                    vtxP->time = (short)(r0bP->prm_a.vtx_erase / 2);", name="311u-time")
    new = _replace(new, "                    vtxP->time += (int)(vtxP->time * (-rand() / -2147483648.0f));",
                   "                    vtxP->time = (short)(vtxP->time + (int)(vtxP->time * (-recvx_actor_source_rand() / -2147483648.0f)));",
                   name="311u-time2")
    new = _replace(new, "                    vtxP->scl_time = vtxP->time / 2;",
                   "                    vtxP->scl_time = (short)(vtxP->time / 2);", name="311u-scltime")
    new = _replace(new, "                    rx = (((-rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f;",
                   "                    rx = (int)((((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f);",
                   name="311u-rx")
    new = _replace(new, "                    ry = (((-rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f;",
                   "                    ry = (int)((((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f);",
                   name="311u-ry")
    new = _replace(new, "                    rz = (((-rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f; ",
                   "                    rz = (int)((((-recvx_actor_source_rand() / -2147483648.0f) - 0.5f) * rng) * 182.04445f); ",
                   name="311u-rz")
    new = _replace(new, "                    vtxP->spd = min + ((max - min) * (-rand() / -2147483648.0f));",
                   "                    vtxP->spd = min + ((max - min) * (-recvx_actor_source_rand() / -2147483648.0f));",
                   name="311u-spd")
    new = _replace(new, "                    vtxP->col = ryLinerColor(r0bP->prm_a.col_src, r0bP->prm_a.col_dst, -rand() / -2147483648.0f);",
                   "                    vtxP->col = tyrant_liner_color((int)r0bP->prm_a.col_src, (int)r0bP->prm_a.col_dst, -recvx_actor_source_rand() / -2147483648.0f);",
                   name="311u-color")
    new = _replace(new, "            sys->ef_fnc[sys->ef_fncn++] = (O_WRK*)orP;",
                   '            if (sys->ef_fncn >= 512u) recvx_actor_source_invalid("rap-blood.311.queue-capacity");\n'
                   "            sys->ef_fnc[sys->ef_fncn++] = orP;", name="311u-queue")
    new = _rand(new)
    if "rand()" in new.replace("recvx_actor_source_rand()", ""):
        raise ValueError("RAP blood 311 rand operand drift")
    record_adapt("bhEff30b", old, new, symbol="bhEff30b",
                 caller="actor Effect ef_fnc update for id 311 (en29 type2/3 or claw blood)",
                 owner="native R0B_WORK payload plus shared512 AllocOwork chain (28 vertices per slot)")

    # ------------------------------------------------------------------ 311 draw
    old = extract(particle, "bhEff30bDrw")
    new = _replace(old, "static void bhEff30bDrw(OR_WORK* orP)",
                   "void recvx_raw_rap_blood30b_draw(R0B_WORK* r0bP)", name="311d-signature")
    new = _replace(new, "    R0B_WORK* r0bP;          \n", "", name="311d-payload")
    new = _replace(new, "    \n    r0bP = (R0B_WORK*)orP->free4;\n", "\n", name="311d-free4")
    new = _replace(new, "    static NJS_TEXTURE_VTX VtxBuf[4] = ",
                   "    static const NJS_TEXTURE_VTX VtxBuf[4] = ", name="311d-table")
    new = _replace(new, """    njColorBlendingMode(0, 8);
    njColorBlendingMode(1, 6);
    
    njTextureFilterMode(0);
    
    njSetMatrix(NULL, cam.mtx);
    njSetTexture(r0bP->texP);
    
    njPushMatrixEx();
    
""", """    /* Blending (0,8)/(1,6) and nearest filtering travel with each quad; the
     * SYSTEM atlas group and tex_id + (time & 3) select the per-particle slot. */
""", name="311d-state")
    new = _replace(new, """                scl = vtxP->scl * r0bP->eff_scale;
                
                njSetMatrix(NULL, cam.mtx);
                
                njTranslateV(NULL, &vtxP->pos);
                njUnitRotPortion(NULL);
                
                njScale(NULL, scl, scl, scl);
                
                VtxBuf[0].col = VtxBuf[1].col = VtxBuf[2].col = VtxBuf[3].col = vtxP->col;
                
                njSetTextureNum(r0bP->tex_id + (vtxP->time & 3));
                
                njDrawTexture3DEx(VtxBuf, 4, 1);
""", """                NJS_TEXTURE_VTX quad[4];
                scl = vtxP->scl * r0bP->eff_scale;
                for (unsigned corner = 0; corner < 4u; ++corner)
                {
                    quad[corner] = VtxBuf[corner];
                    quad[corner].x *= scl;
                    quad[corner].y *= scl;
                    quad[corner].z *= scl;
                    quad[corner].col = (unsigned int)vtxP->col;
                }
                recvx_actor_emit_rap_blood_quad(quad, &vtxP->pos,
                    (unsigned int)(r0bP->tex_id + (vtxP->time & 3)));
""", name="311d-particle")
    new = _replace(new, """    }
    
    njPopMatrixEx();
}""", """    }
}""", name="311d-pop")
    record_adapt("bhEff30bDrw", old, new, symbol="recvx_raw_rap_blood30b_draw",
                 caller="recvx_actor_source_rap_blood_quads for live id 311",
                 owner="native R0B_WORK vertex span; quads published through the shared trail channel",
                 texture="per-particle relative slot tex_id + (time & 3)")

    parts.append("#undef lcmat\n")
