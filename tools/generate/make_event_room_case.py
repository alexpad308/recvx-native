"""Adopt pinned room-case event leaves over borrowed source owners."""
from project_paths import WORKSPACE
from source_inputs import enhanced_source, source_pin
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def mask_deformation_controls():
    def jaw(original):
        a=original.index("                asm volatile")
        b=original.index("            }",a)
        c=original.index("                asm volatile",b)
        d=original.index("            }",c)
        return [(original[a:b].rstrip(),"                face_transform(mat, dvp1, vec);"),
            (original[c:d].rstrip(),"                mask_jaw_compose(mat2, jmat1, jawtrans);\n                face_transform(mat2, dvp1, vec);"),
            ("mat = (NJS_MATRIX*)mt1;","mat = matrix;"),
            ("mat2 = (NJS_MATRIX*)mt2;","mat2 = matrix2;"),
            ("fm->jnum","work->mask->jaw_count"),
            ("fm->param.jawang","work->parameters->values[32]"),
            ("fm->param.jawtrans","work->parameters->values[33]"),
            ("jmat1 = &fm->jmat1;","jmat1 = work->face->jaw_to_local;"),
            ("jmat2 = &fm->jmat2;","jmat2 = work->face->jaw_from_local;"),
            ("njSetMatrix(mat, jmat2);","memcpy(mat, jmat2, sizeof(matrix));"),
            ("njRotateX(mat, (int)(182.04445f * jawang) & 0xFFFF);","if (!face_angle(jawang, &angle)) return RECVX_ROOM_BAD_MODEL;\n        camera_rotate(mat, 1, 2, angle);"),
            ("njTranslate(mat, jawtrans, 0, 0);","/* Translation is composed with the source matrix below. */"),
            ("njMultiMatrix(mat, jmat1);","mask_jaw_compose(mat, jmat1, jawtrans);"),
            ("jaw = fm->jaw;","jaw = work->face->mask_jaw;"),
            ("vofs = fm->vofs;","/* Typed records replace raw PS2 stride. */"),
            ("dvp = (float*)&fm->dst->vlist[fm->vtop];","dvp = work->vertices;"),
            ("i = work->mask->jaw_count","i = (int)work->mask->jaw_count"),
            ("dvp1 = (NJS_POINT4*)&dvp[jaw->id * vofs];","id = u32(jaw);\n            if (id >= work->buffers->count) return RECVX_ROOM_BAD_MODEL;\n            dvp1 = dvp[id].position;"),
            ("jaw->rate","f32(jaw + 4u)"),
            ("njCopyMatrix(mat2, jmat2);","memcpy(mat2, jmat2, sizeof(matrix2));"),
            ("njRotateX(mat2, (int)(182.04445f * (jawang * f32(jaw + 4u))) & 0xFFFF);","if (!face_angle(jawang * f32(jaw + 4u), &angle)) return RECVX_ROOM_BAD_MODEL;\n                camera_rotate(mat2, 1, 2, angle);"),
            ("*(u_long128*)dvp1 = *(u_long128*)&vec;","memcpy(dvp1, vec, sizeof(vec)); /* xyz only: source VU vec.w is not established. */"),
            ("jaw++;","jaw += 8u;"),
            ("fm->toothsrc != NULL","work->face->tooth_node != UINT32_MAX"),
            ("fm->tangorg != NULL","work->face->tongue_node != UINT32_MAX"),
            ("fm->toothsrc->ang[0] = (int)(182.04445f * jawang) & 0xFFFF;","if (work->face->tooth_node >= work->face->count || !face_angle(jawang, &angle)) return RECVX_ROOM_BAD_MODEL;\n            work->pose[work->face->tooth_node].angles[0] = angle;"),
            ("fm->tangorg->ang[0] = (int)(182.04445f * jawang) & 0xFFFF;","if (work->face->tongue_node >= work->face->count || !face_angle(jawang, &angle)) return RECVX_ROOM_BAD_MODEL;\n            work->pose[work->face->tongue_node].angles[0] = angle;")]
    def eye(original):
        a=original.index("            asm volatile");b=original.index("            dx =",a)
        return [(original[a:b].rstrip(),"            if (!mask_eye_vectors(work, (unsigned)i, obj, t3, q3, r3)) return RECVX_ROOM_BAD_MODEL;"),
            ("t3.x","t3[0]"),("t3.y","t3[1]"),("t3.z","t3[2]"),
            ("obj = fm->eyesrc[i];","node = work->face->eye_nodes[i];\n        obj = node == UINT32_MAX ? NULL : (node < work->face->count ? &work->pose[node] : NULL);\n        if (node != UINT32_MAX && !obj) return RECVX_ROOM_BAD_MODEL;"),
            ("njPushMatrix(NULL);","/* Explicit eye matrix; caller matrix stack is unchanged. */"),
            ("q3.x","q3[0]"),("q3.y","q3[1]"),("q3.z","q3[2]"),("r3.z","r3[2]"),
            ("obj->ang","obj->angles"),
            ("njInvertSqrt((dx * dx) + (dz * dz))","(1.0f / sqrtf((dx * dx) + (dz * dz)))"),
            ("njPopMatrix(1);","/* Source-balanced stack pair elided with explicit matrix. */")]
    return [('_fmCnkCalcJaw','    mat = (NJS_MATRIX*)mt1;',
        'static int source__fmCnkCalcJaw(RecvxMaskDeformContext *work)\n{\n    int i, angle;\n    uint32_t id;\n    const unsigned char *jaw;\n    float matrix[16], matrix2[16], *mat, *mat2, *dvp1, vec[3];\n    const float *jmat1, *jmat2;\n    RecvxRoomSkinVertex *dvp;\n    float jawang, jawtrans;\n',jaw,
        'original count/rate==1 versus weighted matrix/vertex/part-angle control; typed matrix/VU xyz seam, raw stride and unestablished vec.w excluded'),
        ('_fmCnkCalcEye','    t3.x = 0;',
        'static int source__fmCnkCalcEye(RecvxMaskDeformContext *work)\n{\n    float dx, dy, dz, t3[3], q3[3], r3[3];\n    RecvxRoomObjectPose *obj;\n    uint32_t node;\n    int i;\n',eye,
        'original nine-eye/null/sign/atan/angle-write control; checked typed VU vector bridge and native libm remain explicit')]


def room_flat_off(out, notice):
    old = extract(source("src/ps2/veronica/prog/njplus.c"), "npCnkFlatOff")
    replacements = [
        ("void npCnkFlatOff(NJS_CNK_OBJECT* objp)", "static int source_npCnkFlatOff(RecvxRoomFlatContext *work, uint32_t objp)"),
        ("    short* plP;", "    size_t plP;\n    RecvxMldObjectView object;\n    uint16_t word;\n    if (room_flat_object(work, objp, &object)) return work->failure;"),
        ("objp->model != NULL", "object.model_offset != UINT32_MAX"),
        ("plP = objp->model->plist;", "if (room_flat_plist(work, &object, &plP)) return work->failure;"),
        ("while (TRUE)", "while (1)"),
        ("head = (unsigned char)*plP++;", "if (room_flat_read(work, plP, &word)) return work->failure;\n            head = (unsigned char)word;\n            plP += 2u;"),
        ("plP[-1] &= ~0x2000;", "room_flat_clear(work, plP - 2u);"),
        ("offset = *plP++;", "if (room_flat_read(work, plP, &word)) return work->failure;\n                offset = (int16_t)word;\n                plP += 2u;"),
        ("plP += offset;", "if (room_flat_advance(work, &plP, offset)) return work->failure;"),
        ("                plP++;", "                if (room_flat_advance(work, &plP, 1)) return work->failure;"),
        ("objp->child != NULL", "object.child_offset != UINT32_MAX"),
        ("objp->sibling != NULL", "object.sibling_offset != UINT32_MAX"),
        ("npCnkFlatOff(objp->child);", "if (source_npCnkFlatOff(work, object.child_offset)) return work->failure;"),
        ("npCnkFlatOff(objp->sibling);", "if (source_npCnkFlatOff(work, object.sibling_offset)) return work->failure;"),
        ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
    new = old
    counts = []
    for before, after in replacements:
        count = new.count(before)
        if count != (3 if before in ("offset = *plP++;", "plP += offset;") else 1):
            raise ValueError("Flat-off source drift: " + before)
        counts.append(count)
        new = new.replace(before, after)
    (out/"room_cnk_flat_off.inc").write_text(notice+new+"\n", encoding="utf-8")
    (out/"room_cnk_flat_off.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="njplus.c:npCnkFlatOff",tofile="room_cnk_flat_off.inc:source_npCnkFlatOff",n=100000)),encoding="utf-8")
    (out/"room_cnk_flat_off.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"npCnkFlatOff","source_file":"njplus.c","complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_symbol":"source_npCnkFlatOff","replacements":replacements,"replacement_counts":counts,
        "caller":"Monitor bhSetRoom main MLD preparation and bhSetDoor owned MPAC model before geometry/runtime decode",
        "owner":"room generation mutable main MLD copy; immutable RDX/cache and entity MLD untouched",
        "scope":"complete original node/plist/child/sibling control; checked offsets replace relocated pointers; source default halfword traversal retained, malformed ranges/cycles reject with prefix retained; geometry unsupported rejection unchanged"}]},indent=2)+"\n",encoding="utf-8")

def room_alpha_material_entered(bodies, rows, patches):
    # New reached typed entry, not another complete-source ledger identity.
    old = extract(source('src/ps2/veronica/prog/objitm.c'), 'bhControlAlphaFadeObject')
    replacements = [('void bhControlAlphaFadeObject(O_WRK* op)', 'static int source_bhControlAlphaFadeObject_entered(RecvxRoomEnteredAlphaOperands *op, RoomAlphaContext *work)'), ('    NJS_CNK_OBJECT* objp;', '    int64_t objp;\n    RecvxMldObjectView object;\n    size_t plist;'), ('    int* iwk;', '    /* Signed pv[0] words are supplied by the entered source owner. */'), ('    float* fwk;', '    /* Float pv[1] words are supplied by that same owner. */'), ('    iwk =   (int*)&op->pv[0];', '    /* Native x64 pv storage is never aliased through int pointers. */'), ('    fwk = (float*)&op->pv[1];', '    /* Scalar values below retain the original source read order. */'), ('jnt_n = iwk[1];', 'jnt_n = op->count;'), ('na    = fwk[0];', 'na    = op->target;'), ('count = fwk[1];', 'count = op->remaining;'), ('objp = &op->mlwP->objP[iwk[0]];', 'if (room_alpha_entered_root(work, op->first, &objp)) return work->failure;'), ('        if ((objp->model != NULL) && (!(objp->evalflags & 0x8)))', '        if (room_alpha_entered_object(work, objp, &object)) return work->failure;\n        if ((object.model_offset != UINT32_MAX) && (!(room_alpha_flags(work, (uint32_t)objp, &object) & 0x8u)))'), ('alpha =  ((unsigned char*)&objp->model->plist[2])[3];', 'if (room_alpha_entered_plist(work, &object, &plist)) return work->failure;\n            if (room_alpha_byte(work, plist + 7u, &alpha)) return work->failure;'), ('npSetAllMatAlphaColor(objp, 1, (unsigned int)alpha);', 'if (room_alpha_value(work, alpha)) return work->failure;\n            if (source_npSetAllMatAlphaColor(work, (uint32_t)objp, 1, (unsigned char)(unsigned int)alpha)) return work->failure;'), ('op->flg', 'op->flags'), ('~0x200000;', '~0x200000u;'), ('fwk[1] = count;', 'op->remaining = count;'), ('\n}', '\n    return RECVX_ROOM_OK;\n}')]
    new, counts = old, []
    for before, after in replacements:
        count = new.count(before)
        if count != 1: raise ValueError('Entered alpha source drift: ' + before)
        counts.append(count)
        new = new.replace(before, after, 1)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count: raise ValueError('Entered alpha inverse drift: ' + after)
        inverse = inverse.replace(after, before, count)
    if inverse != old: raise ValueError('Entered alpha inverse differs')
    bodies.append(new)
    rows.append({'function': 'bhControlAlphaFadeObject:entered-signed-operands', 'source_file': 'objitm.c',
        'complete': False, 'classification': 'existing-source-body-typed-entry-not-new-ledger-identity',
        'source_sha256': hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256': hashlib.sha256(new.encode()).hexdigest(),
        'generated_symbol': 'source_bhControlAlphaFadeObject_entered', 'replacements': replacements,
        'replacement_counts': counts, 'inverse_matches_source': True,
        'caller': 'future entered typed bhControlObjItm item/object alpha seam',
        'owner': 'actual source pv operands, existing room-generation mutable material bytes',
        'scope': 'signed first/count, reached root and per-node material admission; no eligibility gate or range narrowing; caller retains and publishes source prefix on failure'})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile='objitm.c:bhControlAlphaFadeObject', tofile='room_alpha_material.inc:source_bhControlAlphaFadeObject_entered', n=100000))

def room_alpha_material(out, notice):
    rows, bodies, patches = [], [], []
    cases = [
        ('njplus.c', 'npChangeMatAlphaColor', [
            ('void npChangeMatAlphaColor(NJS_CNK_OBJECT* objp, int obj_n, unsigned char alpha)', 'static int source_npChangeMatAlphaColor(RoomAlphaContext *work, uint32_t objp, int obj_n, unsigned char alpha)'),
            ('    unsigned char* pnt;', '    size_t pnt;\n    RecvxMldObjectView object;'),
            ('        if ((objp->model != NULL) && (!(objp->evalflags & 0x8)))', '        if (room_alpha_entered_object(work, objp, &object)) return work->failure;\n        if ((object.model_offset != UINT32_MAX) && (!(room_alpha_flags(work, objp, &object) & 0x8u)))'),
            ('pnt = (unsigned char*)objp->model->plist;', 'if (room_alpha_entered_plist(work, &object, &pnt)) return work->failure;'),
            ('*pnt = alpha;', 'if (room_alpha_write(work, pnt, alpha)) return work->failure;'),
            ('\n}', '\n    return RECVX_ROOM_OK;\n}')]),
        ('njplus.c', 'npSetAllMatAlphaColor', [
            ('void npSetAllMatAlphaColor(NJS_CNK_OBJECT* objp, int obj_n, unsigned char alpha)', 'static int source_npSetAllMatAlphaColor(RoomAlphaContext *work, uint32_t objp, int obj_n, unsigned char alpha)'),
            ('    short* plp;', '    size_t plp;\n    uint16_t word;\n    RecvxMldObjectView object;'),
            ('    unsigned char* mat;', '    size_t mat;'),
            ('        if ((objp->model != NULL) && (!(objp->evalflags & 0x8)))', '        if (room_alpha_object(work, objp, &object)) return work->failure;\n        if ((object.model_offset != UINT32_MAX) && (!(room_alpha_flags(work, objp, &object) & 0x8u)))'),
            ('plp = objp->model->plist;', 'if (room_alpha_plist(work, &object, &plp)) return work->failure;'),
            ('while (TRUE)', 'while (1)'),
            ('head = (unsigned char)*plp++;', 'if (room_alpha_read(work, plp, &word)) return work->failure;\n                head = (unsigned char)word;\n                plp += 2u;'),
            ('offset = *plp++;', 'if (room_alpha_read(work, plp, &word)) return work->failure;\n                    offset = (int16_t)word;\n                    plp += 2u;'),
            ('plp += offset;', 'if (room_alpha_advance(work, &plp, offset)) return work->failure;'),
            ('                    plp++;', '                    if (room_alpha_advance(work, &plp, 1)) return work->failure;'),
            ('mat = (unsigned char*)plp + 2;', 'mat = plp + 2u;'),
            ('mat += 3;', 'mat += 3u;'),
            ('mat += 4;', 'mat += 4u;'),
            ('*mat = alpha;', 'if (room_alpha_write(work, mat, alpha)) return work->failure;'),
            ('\n}', '\n    return RECVX_ROOM_OK;\n}')]),
        ('objitm.c', 'bhControlAlphaFadeObject', [
            ('void bhControlAlphaFadeObject(O_WRK* op)', 'static int source_bhControlAlphaFadeObject(RecvxRoomEntityState *op, RoomAlphaContext *work)'),
            ('    NJS_CNK_OBJECT* objp;', '    uint32_t objp;\n    RecvxMldObjectView object;\n    size_t plist;'),
            ('    int* iwk;', '    /* Source pv[0] range is mapped to the room scalar owner. */'),
            ('    float* fwk;', '    /* Source pv[1] target/count is mapped to the same owner. */'),
            ('    iwk =   (int*)&op->pv[0];', '    /* No x64 overlay of source pointer/int arrays. */'),
            ('    fwk = (float*)&op->pv[1];', '    /* Direct scalar reads retain the source read order. */'),
            ('jnt_n = iwk[1];', 'jnt_n = op->alpha_count;'),
            ('na    = fwk[0];', 'na    = op->alpha_target;'),
            ('count = fwk[1];', 'count = op->alpha_frames;'),
            ('objp = &op->mlwP->objP[iwk[0]];', 'objp = op->alpha_first;'),
            ('        if ((objp->model != NULL) && (!(objp->evalflags & 0x8)))', '        if (room_alpha_object(work, objp, &object)) return work->failure;\n        if ((object.model_offset != UINT32_MAX) && (!(room_alpha_flags(work, objp, &object) & 0x8u)))'),
            ('alpha =  ((unsigned char*)&objp->model->plist[2])[3];', 'if (room_alpha_plist(work, &object, &plist)) return work->failure;\n            if (room_alpha_byte(work, plist + 7u, &alpha)) return work->failure;'),
            ('npSetAllMatAlphaColor(objp, 1, (unsigned int)alpha);', 'if (room_alpha_value(work, alpha)) return work->failure;\n            if (source_npSetAllMatAlphaColor(work, objp, 1, (unsigned char)(unsigned int)alpha)) return work->failure;'),
            ('op->flg', 'op->flags'),
            ('~0x200000;', '~0x200000u;'),
            ('fwk[1] = count;', 'op->alpha_frames = count;'),
            ('\n}', '\n    return RECVX_ROOM_OK;\n}')])]
    for filename, symbol, replacements in cases:
        old = extract(source('src/ps2/veronica/prog/' + filename), symbol)
        new, counts = old, []
        for before, after in replacements:
            count = new.count(before)
            expected = 2 if symbol == 'npChangeMatAlphaColor' and before == '*pnt = alpha;' else 3 if symbol == 'npSetAllMatAlphaColor' and before in ('offset = *plp++;', 'plp += offset;', '*mat = alpha;') else 2 if symbol == 'npSetAllMatAlphaColor' and before == 'mat += 3;' else 1
            if count != expected:
                raise ValueError('Alpha source drift: ' + symbol + ': ' + before + ' count=' + str(count))
            counts.append(count)
            new = new.replace(before, after)
        inverse = new
        for (before, after), count in reversed(list(zip(replacements, counts))):
            if inverse.count(after) != count:
                raise ValueError('Alpha inverse drift: ' + symbol + ': ' + after)
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError('Alpha inverse differs: ' + symbol)
        bodies.append(new)
        rows.append({'function': symbol, 'source_file': filename, 'complete': True,
            'source_sha256': hashlib.sha256(old.encode()).hexdigest(),
            'generated_sha256': hashlib.sha256(new.encode()).hexdigest(),
            'generated_symbol': 'source_' + symbol, 'replacements': replacements,
            'replacement_counts': counts, 'inverse_matches_source': True,
            'caller': 'Monitor object alpha ordered tail; future typed ObjItm seam remains unwired; legacy public atomic API remains independent and byte-identical',
            'owner': 'Monitor room-generation heap-owned object/item MLD bytes, shared by exact original offset/size aliases; GPU-first retirement; renderer consumes the same bytes',
            'scope': 'complete original joint loop/fixed first alpha read/plist halfword branches/material byte writes/tail count-flags; checked offset services retain reached partial writes, signed steps, unknown-header halfword advance and bounded cycle rejection; no input asset writes'})
        if symbol == 'npChangeMatAlphaColor':
            rows[-1].update({'classification': 'complete-body-production-wired-history-dedup-pending',
                'caller': 'Monitor ordinary type4 -> original bhObj004 reached alpha call',
                'scope': 'complete original node loop; NULL/hidden short circuit; fixed plist byte7 then byte11 writes; later failure retains earlier node/byte writes; no full material traversal',
                'remaining': 'historical dedup; type4 SYS.thunder producer remains required'})
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile=filename + ':' + symbol, tofile='room_alpha_material.inc:source_' + symbol, n=100000))
    old = extract(source('src/ps2/veronica/prog/njplus.c'), 'npSetOffsetUV')
    asm_start = old.index('                asm volatile')
    asm_end = old.index('            }', asm_start)
    assembly = old[asm_start:asm_end].rstrip()
    replacements = [
        ('void npSetOffsetUV(NJS_CNK_MODEL* mdlp, short offu, short offv)', 'static int source_npSetOffsetUV(RoomAlphaContext *work, size_t plp, int16_t offu, int16_t offv)'),
        ('    short* plp;', '    uint16_t word;'),
        ('    plp = mdlp->plist;', '    /* The reached model/plist borrow was resolved by the caller. */'),
        ('while (TRUE)', 'while (1)'),
        ('head = (unsigned char)*plp++;', 'if (room_alpha_read(work, plp, &word)) return work->failure;\n        head = (unsigned char)word;\n        plp += 2u;'),
        ('offset = *plp++;', 'if (room_alpha_read(work, plp, &word)) return work->failure;\n            offset = (int16_t)word;\n            plp += 2u;'),
        ('usr_num = (*plp >> 14) & 0x3;', 'if (room_alpha_read(work, plp, &word)) return work->failure;\n            usr_num = ((int16_t)word >> 14) & 0x3;'),
        ('srp_num = *plp++ & ~0xC000;', 'srp_num = word & ~0xC000;\n            plp += 2u;'),
        ('plp += offset;', 'if (room_alpha_advance(work, &plp, offset)) return work->failure;'),
        ('            plp++;', '            if (room_alpha_advance(work, &plp, 1)) return work->failure;'),
        (assembly, '                if (room_uv_strips(work, &plp, offu, offv, usr_num, srp_num)) return work->failure;'),
        ('\n}', '\n    return RECVX_ROOM_OK;\n}')]
    new = old
    counts = []
    for before, after in replacements:
        count = new.count(before)
        expected = 3 if before in ('offset = *plp++;', 'plp += offset;') else 1
        if count != expected: raise ValueError('UV source drift: ' + before[:60])
        counts.append(count); new = new.replace(before, after)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count: raise ValueError('UV inverse drift')
        inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError('UV inverse mismatch')
    bodies.append(new)
    rows.append({'function':'npSetOffsetUV','source_file':'njplus.c','complete':False,
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'assembly_sha256':hashlib.sha256(assembly.encode()).hexdigest(),
        'generated_symbol':'source_npSetOffsetUV','replacements':replacements,
        'replacement_counts':counts,'inverse_matches_source':True,
        'caller':'ordinary type10 reached root model UV',
        'owner':'same room mutable plist bytes; halfword U then V writes; bounded assembly loop adapter',
        'remaining':'runtime/VU/GS parity; no complete-body count for assembly adaptation'})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='njplus.c:npSetOffsetUV',tofile='room_alpha_material.inc:source_npSetOffsetUV',n=100000))
    # npSetOffsetUV2 stops after its first type66 strip group. It does not
    # share npSetOffsetUV's generic stream dispatch or run past that group.
    old = extract(source('src/ps2/veronica/prog/njplus.c'), 'npSetOffsetUV2')
    a = old.index('            asm volatile')
    b = old.index('            );', a) + len('            );')
    assembly = old[a:b]
    replacements = [
        ('void npSetOffsetUV2(NJS_CNK_MODEL* mdlp, short offu, short offv)',
         'static int source_npSetOffsetUV2(RoomAlphaContext *work, size_t plp, int16_t offu, int16_t offv)'),
        ('short* plp;', 'uint16_t word;'),
        ('plp = mdlp->plist;', '/* Caller resolves the reached mutable plist. */'),
        ('while (TRUE)', 'while (1)'),
        ('head = (unsigned char)*plp++;', 'if (room_alpha_read(work,plp,&word)) return work->failure;\n        head=(unsigned char)word;plp+=2u;'),
        ('usr_num = (*++plp >> 14) & 0x3;', 'plp+=2u;\n            if (room_alpha_read(work,plp,&word)) return work->failure;\n            usr_num=((int16_t)word >> 14)&3;'),
        ('srp_num = *plp++ & ~0xC000;', 'srp_num=word & ~0xC000;plp+=2u;'),
        (assembly, '            if (room_uv_strips(work,&plp,offu,offv,usr_num,srp_num)) return work->failure;'),
        ('*plp++;', 'if (room_alpha_advance(work,&plp,1)) return work->failure;'),
        ('\n}', '\n    return RECVX_ROOM_OK;\n}')]
    new=old
    for before,after in replacements:
        if new.count(before)!=1: raise ValueError('UV2 seam drift: '+before[:80])
        new=new.replace(before,after)
    inverse=new
    for before,after in reversed(replacements):
        if inverse.count(after)!=1: raise ValueError('UV2 inverse drift')
        inverse=inverse.replace(after,before)
    if inverse!=old: raise ValueError('UV2 inverse mismatch')
    bodies.append(new)
    rows.append({'function':'npSetOffsetUV2','source_file':'njplus.c','complete':False,
        'source_sha256':hashlib.sha256(old.encode()).hexdigest(),
        'generated_sha256':hashlib.sha256(new.encode()).hexdigest(),
        'assembly_sha256':hashlib.sha256(assembly.encode()).hexdigest(),
        'replacements':replacements,'inverse_matches_source':True,
        'caller':'bhObj005 -> source_object_water_uv -> same room mutable plist',
        'remaining':'assembly loop adapter; VU/GS/runtime parity'})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile='njplus.c:npSetOffsetUV2',tofile='room_alpha_material.inc:source_npSetOffsetUV2',n=100000))
    room_alpha_material_entered(bodies, rows, patches)
    (out/'room_alpha_material.inc').write_text(notice + '\n\n'.join(bodies) + '\n', encoding='utf-8')
    (out/'room_alpha_material.json').write_text(json.dumps({'upstream': PIN, 'functions': rows}, indent=2) + '\n', encoding='utf-8')
    (out/'room_alpha_material.patch').write_text(''.join(patches), encoding='utf-8')

def room_calc_tree(out, notice):
    old = extract(source("src/ps2/veronica/prog/MdlPut.c"), "bhCalcTree")
    replacements = [
        ("void bhCalcTree(NJS_MATRIX* basP, ML_WORK* mlwP)",
         "static int source_bhCalcTree(const float basP[16], const RecvxRoomObjectPose *pose, uint32_t count,\n    const RecvxRoomTreeWorkBorrow *work, char *error, size_t error_size)"),
        ("    O_WORK* owP;", "    const RecvxRoomTreeWorkBorrow *owP;"),
        ("    NJS_CNK_OBJECT* objP;", "    const RecvxRoomObjectPose *objP;"),
        ("    int obj_num;", "    int obj_num;\n    float current[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};\n    float stack[257][16];\n    unsigned depth = 0;"),
        ("owP = mlwP->owP;", "owP = work;"),
        ("objP = mlwP->objP;", "objP = pose;"),
        ("njPushMatrix(basP);", "memcpy(stack[depth], current, sizeof(current));\n    ++depth;\n    if (basP) memcpy(current, basP, sizeof(current));"),
        ("njUnitMatrix(NULL);", "memset(current, 0, sizeof(current));\n        current[0] = current[5] = current[10] = current[15] = 1;"),
        ("obj_num = mlwP->obj_num;", "obj_num = (int)count;"),
        ("objP->sibling != NULL", "objP->sibling != UINT32_MAX"),
        ("njPushMatrixEx();", "memcpy(stack[depth++], current, sizeof(current));"),
        ("njTranslate(NULL, objP->pos[0], objP->pos[1], objP->pos[2]);",
         "for (unsigned axis = 0; axis < 3u; ++axis)\n            current[12u + axis] += objP->position[0] * current[axis] +\n                objP->position[1] * current[4u + axis] + objP->position[2] * current[8u + axis];"),
        ("njRotateXYZ(NULL, objP->ang[0], objP->ang[1], objP->ang[2]);",
         "camera_rotate(current, 0, 1, objP->angles[2]);\n        camera_rotate(current, 2, 0, objP->angles[1]);\n        camera_rotate(current, 1, 2, objP->angles[0]);"),
        ("owP->flg", "(*owP->flags)"),
        ("njGetMatrix(&owP->mtx);", "if (!room_tree_matrix_finite(current, error, error_size)) return RECVX_ROOM_BAD_MODEL;\n            memcpy(owP->matrix, current, sizeof(current));"),
        ("njSetMatrix(NULL, &owP->mtx);", "if (!room_tree_matrix_finite(owP->matrix, error, error_size)) return RECVX_ROOM_BAD_MODEL;\n            memcpy(current, owP->matrix, sizeof(current));"),
        ("objP->child == NULL", "objP->child == UINT32_MAX"),
        ("njPopMatrixEx();", "if (depth) memcpy(current, stack[--depth], sizeof(current));"),
        ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
    new = old
    counts = []
    for before, after in replacements:
        count = new.count(before)
        if count != (2 if before == "njPopMatrixEx();" else 1):
            raise ValueError("Tree source drift: " + before)
        counts.append(count)
        new = new.replace(before, after)
    nested = extract(enhanced_source('src/ps2/veronica/prog/MdlPut.c'), "bhCalcTree")
    if nested != old: raise ValueError("Review enhanced tree source difference")
    (out/"room_calc_tree.inc").write_text(notice+new+"\n", encoding="utf-8")
    (out/"room_calc_tree.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="MdlPut.c:bhCalcTree",tofile="room_calc_tree.inc:source_bhCalcTree",n=100000)),encoding="utf-8")
    (out/"room_calc_tree.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhCalcTree","source_file":"MdlPut.c","complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_symbol":"source_bhCalcTree","replacements":replacements,"replacement_counts":counts,
        "selected_nested_exact":True,
        "caller":"Monitor bhFinishRoom and original actor bhCalcModel service; existing independent room tree consumers share the body through staged work",
        "owner":"call-scoped borrowed O_WORK flag/matrix fields from the authoritative room or actor model; no retained view or pose/controller",
        "scope":"complete original preorder/stack/locked-work control; typed links replace pointers, existing native matrix arithmetic; finite rejection at per-node read/write preserves ordered prefix; independent API stages work"}]},indent=2)+"\n",encoding="utf-8")

def room_calc_model(out, notice):
    old = extract(source("src/ps2/veronica/prog/MdlPut.c"), "bhCalcModel")
    replacements = [
        ("void bhCalcModel(BH_PWORK* ewP)",
         "static int source_bhCalcModel(RecvxRoomEntityState *ewP, const RecvxRoomObjectPose *pose, uint32_t count,\n    RecvxRoomObjectWork *work, const RecvxRoomObjectWork *parent_work, uint32_t parent_count,\n    const RoomEntityModelBinding *binding, char *error, size_t error_size)"),
        ("\n{", "\n{\n    int result;"),
        ("ewP->flg", "ewP->flags"),
        ("njSetMatrix(ewP->mtx, &((BH_PWORK*)ewP->lkwkp)->mlwP->owP[ewP->lkono].mtx);",
         "if ((result = room_model_set_link(ewP, parent_work, parent_count, binding, error, error_size)) != RECVX_ROOM_OK) return result;"),
        ("njTranslate(ewP->mtx, ewP->lox, ewP->loy, ewP->loz);",
         "room_model_translate(ewP->matrix, ewP->link_offset[0], ewP->link_offset[1], ewP->link_offset[2]);"),
        ("njUnitRotPortion(ewP->mtx);", "room_model_unit_rotation(ewP->matrix);"),
        ("njRotateXYZ(ewP->mtx, ewP->ax, ewP->ay, ewP->az);",
         "room_model_rotate_xyz(ewP->matrix, ewP->angles[0], ewP->angles[1], ewP->angles[2]);"),
        ("njUnitMatrix(ewP->mtx);", "room_model_identity(ewP->matrix);"),
        ("njTranslate(ewP->mtx, ewP->px, ewP->py, ewP->pz);",
         "room_model_translate(ewP->matrix, ewP->position[0], ewP->position[1], ewP->position[2]);"),
        ("bhCalcTree(ewP->mtx, ewP->mlwP);",
         "return room_model_tree(ewP, pose, count, work, binding, error, error_size);")]
    new = old
    counts = []
    for before, after in replacements:
        count = new.count(before)
        expected = 3 if before == "ewP->flg" else 2 if before.startswith("njRotateXYZ(") else 1
        if count != expected:
            raise ValueError("Model source drift: " + before)
        counts.append(count)
        new = new.replace(before, after)
    inverse = new
    for (before, after), count in reversed(list(zip(replacements, counts))):
        if inverse.count(after) != count:
            raise ValueError("Model inverse drift: " + after)
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("Model source inverse differs")
    nested = extract(enhanced_source('src/ps2/veronica/prog/MdlPut.c'), "bhCalcModel")
    if nested != old: raise ValueError("Review enhanced model source difference")
    (out/"room_calc_model.inc").write_text(notice+new+"\n", encoding="utf-8")
    (out/"room_calc_model.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="MdlPut.c:bhCalcModel",tofile="room_calc_model.inc:source_bhCalcModel",n=100000)),encoding="utf-8")
    (out/"room_calc_model.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhCalcModel","source_file":"MdlPut.c","complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_symbol":"source_bhCalcModel","replacements":replacements,"replacement_counts":counts,
        "inverse_matches_source":True,"selected_nested_exact":True,"already_registered_no_recount":True,
        "caller":"Monitor ordinary object4+/item reached bhControlObjItm model tail only; independent atomic model APIs unchanged",
        "owner":"authoritative room entity root matrix and O_WORK; synchronous accepted-MDL binding/pose/parent borrows, no retained or duplicate source owner",
        "scope":"complete original linked/ordinary/keep-root branch and root-before-tree order; typed immediate native affine services, reached accepted-MDL/live-work admission including proven zero-node source tree; strict standalone API and ordered failure prefixes retained; scalar/libm/VU/W-lane parity open"}]},indent=2)+"\n",encoding="utf-8")


def main():
    if source_pin() != PIN:
        raise ValueError("Review room-case family before changing the PS2 pin")
    original = source("src/ps2/veronica/prog/event.c")
    bodies, evidence, patches = [], [], []
    signatures = {
        "bhRoomCaseNo": "const unsigned char **cursor, uint8_t *room_case",
        "bhRoomSoundCase": "const unsigned char **cursor, void (*set_case)(int)",
        "bhSetDoorCall": "const unsigned char **cursor, void (*set_door)(unsigned, int, int, unsigned, unsigned)",
    }
    for name, arguments in signatures.items():
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
                          "static unsigned int source_" + name + "(" + arguments + ")")
        new = new.replace("bhScePtr", "(*cursor)")
        new = new.replace("sys->rcase", "(*room_case)")
        new = new.replace("(*room_case) = v0;", "(*room_case) = (uint8_t)v0;")
        new = new.replace("SetRoomSoundCaseNo", "set_case")
        new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
        new = new.replace("bhSetDoorDemo", "set_door")
        bodies.append(new)
        evidence.append({"function": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_room_case.inc:" + name))
    old = extract(original, "bhPlayerChangeSet")
    replacements = [
        ("unsigned int bhPlayerChangeSet()", "static unsigned int source_bhPlayerChangeSet(const unsigned char **cursor, int32_t *player_change, uint32_t *callback_flags)"),
        ("bhScePtr", "(*cursor)"),
        ("sys->cng_pid", "(*player_change)"),
        ("sys->cb_flg", "(*callback_flags)"),
    ]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("PlayerChangeSet source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("PlayerChangeSet source inverse drift")
    bodies.append(new)
    evidence.append({"function":"bhPlayerChangeSet", "source_file":"event.c", "complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements, "inverse_matches_source":True,
        "caller":"event opcode89 -> mode4 FinishRoom deferred player-change consumer",
        "owner":"live SYS.cng_pid/cb_flg; request only, no same-room profile mutation"})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhPlayerChangeSet",tofile="event_room_case.inc:source_bhPlayerChangeSet"))
    old = extract(original, "bhMutekiSetPl")
    replacements = [
        ("unsigned int bhMutekiSetPl()",
         "static unsigned int source_bhMutekiSetPl(const unsigned char **cursor, uint32_t *player_flags)"),
        ("bhScePtr", "(*cursor)"),
        ("plp->flg", "(*player_flags)"),
        ("~0x4;", "~0x4u;"),
    ]
    new = old
    for before, after in replacements:
        if before not in new:
            raise ValueError("MutekiSetPl source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("MutekiSetPl source inverse drift")
    bodies.append(new)
    evidence.append({"function":"bhMutekiSetPl", "source_file":"event.c", "complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements, "inverse_matches_source":True,
        "caller":"bhScenarioJmpT opcode 3a, including RM7080 sewer return",
        "owner":"event flags[13] and the existing player flag publication path"})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhMutekiSetPl",tofile="event_room_case.inc:source_bhMutekiSetPl"))
    old = extract(original, "bhPlayerPoisonCk")
    replacements = [
        ("unsigned int bhPlayerPoisonCk()",
         "static unsigned int source_bhPlayerPoisonCk(const unsigned char **cursor, const uint32_t *player_status)"),
        ("bhScePtr", "(*cursor)"),
        ("plp->stflg", "(*player_status)"),
    ]
    new = old
    for before, after in replacements:
        if before not in new:
            raise ValueError("PlayerPoisonCk source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("PlayerPoisonCk source inverse drift")
    bodies.append(new)
    evidence.append({"function":"bhPlayerPoisonCk", "source_file":"event.c", "complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements, "inverse_matches_source":True,
        "caller":"bhScenarioJmpT opcode 8a, including RM6100 scenario1",
        "owner":"read live plp->stflg through the event player status binding"})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhPlayerPoisonCk",tofile="event_room_case.inc:source_bhPlayerPoisonCk"))
    old = extract(original, "bhPlayerPoison2Cr")
    replacements = [
        ("unsigned int bhPlayerPoison2Cr()",
         "static int source_bhPlayerPoison2Cr(const unsigned char **cursor, uint32_t *saved_status)"),
        ("bhScePtr", "(*cursor)"),
        ("sys->ply_stflg[0] &= ~0x200000;", "*saved_status &= ~0x200000u;"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("PlayerPoison2Cr source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before)
    if inverse != old:
        raise ValueError("PlayerPoison2Cr source inverse drift")
    bodies.append(new)
    evidence.append({"function": "bhPlayerPoison2Cr", "source_file": "event.c", "complete": True,
        "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
        "replacements": replacements, "inverse_matches_source": True,
        "caller": "opcode ae, RM9150 scd1 after consuming the serum",
        "owner": "live SYS.ply_stflg[0] saved Claire status"})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhPlayerPoison2Cr", tofile="event_room_case.inc:source_bhPlayerPoison2Cr"))
    old = extract(original, "bhEneLookFlgSet")
    replacements = [
        ("unsigned int bhEneLookFlgSet()", "static unsigned int source_bhEneLookFlgSet(const unsigned char **cursor, RecvxRoomRuntimeView *room)"),
        ("BH_PWORK* e_ep;", "RecvxRoomEntityState* e_ep;"),
        ("ETTY_WORK* enep;", "const uint32_t* enep;"),
        ("bhScePtr", "(*cursor)"),
        ("&rom->enep[v2]", "&room->enemy_pool_slot[v2]"),
        ("&ene[enep->wrk_no]", "&room->enemy_state[*enep]"),
        ("e_ep->flg", "e_ep->flags")]
    new = old
    spans = []
    for before, after in replacements:
        assert before in new, before
        spans.append((before, after, new.count(before)))
        new = new.replace(before, after)
    inverse = new
    for before, after, count in reversed(spans):
        assert inverse.count(after) == count, after
        inverse = inverse.replace(after, before)
    assert inverse == old
    bodies.append(new)
    evidence.append({"function":"bhEneLookFlgSet", "source_file":"event.c", "complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":spans, "inverse_matches_source":True,
        "caller":"bhScenarioJmpT opcode cc, including RM3140 scenario0",
        "owner":"room enemy_pool_slot resolves ETTY to live enemy state; event_changes publishes to same actor source owner"})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhEneLookFlgSet",tofile="event_room_case.inc:source_bhEneLookFlgSet"))
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text() + "*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    room_flat_off(out, notice)
    room_calc_tree(out, notice)
    room_calc_model(out, notice)
    room_alpha_material(out, notice)
    (out / "event_room_case.inc").write_text(notice + "\n".join(bodies), encoding="utf-8")
    (out / "event_room_case.patch").write_text("".join(patches), encoding="utf-8")
    old = extract(source("src/ps2/veronica/prog/room.c"), "bhSetDoorDemo")
    new = old.replace("void bhSetDoorDemo(", "static void source_bhSetDoorDemo(RecvxDoorRequestState *state, ")
    fields = {"sp_flg":"special", "cb_flg":"callback", "st_flg":"state",
              "ddmd":"demo_mode", "gm_flg":"game", "pt_flg":"point",
              "door.flg":"request.attributes", "door.stg_no":"request.stage",
              "door.rom_no":"request.room", "door.pos_no":"request.position", "door.dor_tp":"request.type"}
    for before, after in fields.items():
        new = new.replace("sys->" + before, "state->" + after)
    new = new.replace("plp->stflg", "state->player_status")
    for value in ("stg_no", "rom_no", "pos_no", "dor_tp"):
        new = new.replace("= " + value + ";", "= (uint8_t)" + value + ";")
    (out / "door_request.inc").write_text(notice + new + "\n", encoding="utf-8")
    (out / "door_request.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="room.c:bhSetDoorDemo",tofile="door_request.inc:bhSetDoorDemo")),encoding="utf-8")
    evidence.append({"function":"bhSetDoorDemo", "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
                     "generated_sha256":hashlib.sha256(new.encode()).hexdigest()})
    # Complete source initialization spine; services reject at their original call.
    old = extract(original, "bhInitEvent")
    replacements = [
        ("void bhInitEvent()", "static int source_bhInitEvent(RecvxEventRuntime *r, const RecvxRoomEventView *event)"),
        ("bhEtask[v6].status", "r->tasks[v6].active"),
        ("bhEtask[v6].wpnl_no", "r->tasks[v6].weapon_panel_number"),
        ("SendSoundCommand(3);", 'event_init_stage = "sound-begin";\n    if (recvx_game_sound_command(3) != 0) return 0;'),
        ("bhControlEnemy();", 'event_init_stage = "enemy-control";\n    if (!monitor_init_event_enemies()) return 0;'),
        ("bhScdPtr = rom->evtp->scd0;", "r->scenario[0] = event->scd0_offset;"),
        ("bhScd2Ptr = rom->evtp->scd1;", "r->scenario[1] = event->scd1_offset;"),
        ("bhEvdPtr = (unsigned char*)rom->evtp->evd;", "r->event_data_offset = event->evd_offset;"),
        ("bhCetask = bhEtask;", "r->current_work_task = 0;"),
        ("bhIfelFlg = 0;", "r->branch_depth = 0;"),
        ("Event_T_timer = 0;", "r->timer = 0;"),
        ("swork.pip = &sys->itm[sys->ply_id * 16];", "inventory_work.pip = &sys->itm[(unsigned char)sys->ply_id * 16u];\n    r->player_items = inventory_work.pip;"),
        ("bhScenarioCheck((unsigned char*)bhScdPtr);", 'event_init_stage = "scenario0";\n    if (!monitor_init_event_scenario(r)) return 0;'),
        ("sys->sp_flg |= 0x10;", "sys->sp_flg |= 0x10u;"),
        ("bhEventScheduler2();", 'event_init_stage = "scheduler";\n    if (recvx_event_schedule(r, (sys->sp_flg & 0x10u) != 0u, 2048) != RECVX_EVENT_DONE) return 0;'),
        ("sys->sp_flg &= ~0x10;", "sys->sp_flg &= ~0x10u;"),
        ("SendSoundCommand(4);", 'event_init_stage = "sound-finish";\n    if (recvx_game_sound_command(4) != 0) return 0;'),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("Event initialization source drift: " + before)
        new = new.replace(before, after)
    new = new[:new.rfind('}')] + "    return 1;\n}"
    init_body = new
    init_patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhInitEvent", tofile="event_init.inc:source_bhInitEvent"))
    evidence.append({"function":"bhInitEvent", "source_file":"event.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements, "return_suffix":"checked completion; first refusal retains the original accepted prefix",
        "source_scope":"complete control body; shared Event tasks, SYS flags/items and existing enemy/audio/scenario/scheduler services",
        "offset_mapping":"validated event-block-relative offsets replace PS2 script pointers; event_data_offset preserves the original currently unread bhEvdPtr"})
    # Original MTN publication/track walk over checked disk offsets. Raw PS2
    # pointer relocation is represented by immutable borrowed views, not writes.
    old = extract(source("src/ps2/veronica/prog/binfunc.c"), "bhMnbBinRealize")
    replacements = [
        ("int bhMnbBinRealize(void* bin_datP, MN_WORK* mnwP)",
         "static int source_bhMnbBinRealize(const unsigned char *bin_datP, size_t size, RecvxRoomMotionWork *mnwP)"),
        ("NJS_MOTION* mtnP;", "const unsigned char *mtnP;"),
        ("NJS_MDATA2_MOD* md2P;", "const unsigned char *md2P;"),
        ("void* dat_topP;", "const unsigned char *dat_topP;\n    size_t payload_size;\n    uint32_t tracks, attributes, frames;"),
        ("dat_topP = (void*)((int)bin_datP + ((unsigned short*)bin_datP)[2]);",
         'if (size < 16u || memcmp(bin_datP, "MTN", 3) || u16(bin_datP + 4) != 16u) return 0;\n    dat_topP = bin_datP + u16(bin_datP + 4);\n    payload_size = size - 16u;'),
        ("mtnP = (NJS_MOTION*)((int)dat_topP + ((int*)bin_datP)[2]);",
         "if (!range_ok(u32(bin_datP + 8), 12u, payload_size)) return 0;\n    mtnP = dat_topP + u32(bin_datP + 8);"),
        ("md2P = (NJS_MDATA2_MOD*)((int)mtnP->mdata + (int)dat_topP);",
         "tracks = u32(mtnP); frames = u32(mtnP + 4); attributes = u32(bin_datP + 12);\n    if (!u16(bin_datP + 6) || !frames || u16(mtnP + 8) != 3u || u16(mtnP + 10) != 2u ||\n        !range_ok(tracks, (size_t)u16(bin_datP + 6) * 8u, payload_size)) return 0;\n    md2P = dat_topP + tracks;"),
        ("mtnP->mdata = md2P;", "/* Immutable disk mdata is already represented by the checked tracks offset. */"),
        ("mnwP->flg = ((char*)bin_datP)[3];", "mnwP->flags = bin_datP[3];"),
        ("mnwP->obj_num = ((unsigned short*)bin_datP)[3];", "mnwP->object_count = u16(bin_datP + 6);"),
        ("mnwP->frm_num = mtnP->nbFrame;", "mnwP->frame_count = frames;"),
        ("mnwP->datP = bin_datP;", "mnwP->data = bin_datP; mnwP->size = size;"),
        ("mnwP->md2P = (NJS_MDATA2_MOD*)md2P;", "mnwP->tracks_offset = tracks;"),
        ("mnwP->atrP = NULL;", "mnwP->attributes_offset = UINT32_MAX;"),
        ("((int*)bin_datP)[3] != -1", "attributes != UINT32_MAX"),
        ("mnwP->atrP = (unsigned short*)((int)dat_topP + ((int*)bin_datP)[3]);",
         "if (!range_ok(attributes, (size_t)frames * 2u, payload_size)) return 0;\n        mnwP->attributes_offset = attributes;"),
        ("((unsigned short*)bin_datP)[3]", "(int)u16(bin_datP + 6)"),
        ("i++, md2P++", "i++, md2P += 8u"),
        ("md2P->p[0] == (void*)-1", "u32(md2P) == UINT32_MAX"),
        ("md2P->p[0] = NULL;", "/* Missing position channel remains the disk sentinel. */"),
        ("md2P->p[0] = (void*)((char*)md2P->p[0] + (int)dat_topP);",
         "if (!range_ok(u32(md2P), (size_t)frames * 12u, payload_size)) return 0;"),
        ("md2P->p[1] == (void*)-1", "u32(md2P + 4) == UINT32_MAX"),
        ("md2P->p[1] = NULL;", "/* Missing angle channel remains the disk sentinel. */"),
        ("md2P->p[1] = (void*)((char*)md2P->p[1] + (int)dat_topP);",
         "if (!range_ok(u32(md2P + 4), (size_t)frames * 6u, payload_size)) return 0;"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("MNB source drift: " + before)
        new = new.replace(before, after)
    row = {"function":"bhMnbBinRealize", "source_file":"binfunc.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(), "replacements":replacements,
        "classification":"partial-source-production-wired",
        "scope":"original metadata publication and two-channel walk; raw pointer relocation excluded",
        "abi":"PS2 MN_WORK24 / MDATA2 8 / motion12; native work stores borrowed disk offsets, no disk pointer writes",
        "failure":"bounded header admission then source work-field prefix retained on attribute/track refusal; caller controls atomicity"}
    (out / "room_mnb_realize.inc").write_text(notice + new + "\n", encoding="utf-8")
    (out / "room_mnb_realize.json").write_text(json.dumps({"upstream":PIN,"functions":[row]},indent=2)+"\n",encoding="utf-8")
    (out / "room_mnb_realize.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="binfunc.c:bhMnbBinRealize",tofile="room_mnb_realize.inc:source_bhMnbBinRealize")),encoding="utf-8")

    # Complete MNB relocation control over the actual native bridge owner.
    # The immutable disk view and x64 pointer channels retain separate layouts.
    old = extract(source("src/ps2/veronica/prog/binfunc.c"), "bhMnbBinRealize")
    replacements = [
        ("int bhMnbBinRealize(void* bin_datP, MN_WORK* mnwP)",
         "static int source_bhMnbBinRealizeBridge(const RecvxRoomMotionWork *raw, MN_WORK *mnwP, RecvxRoomMotionBridgeSlot *dst)"),
        ("NJS_MOTION* mtnP;", "RecvxRoomBridgeMotion* mtnP;"),
        ("void* dat_topP;", "unsigned char* dat_topP;"),
        ("dat_topP = (void*)((int)bin_datP + ((unsigned short*)bin_datP)[2]);",
         "dat_topP = dst->payload;"),
        ("mtnP = (NJS_MOTION*)((int)dat_topP + ((int*)bin_datP)[2]);",
         "mtnP = &dst->motion;"),
        ("md2P = (NJS_MDATA2_MOD*)((int)mtnP->mdata + (int)dat_topP);",
         "md2P = dst->channels;"),
        ("mnwP->flg = ((char*)bin_datP)[3];", "mnwP->flg = raw->flags;"),
        ("mnwP->obj_num = ((unsigned short*)bin_datP)[3];", "mnwP->obj_num = raw->object_count;"),
        ("mnwP->datP = bin_datP;", "mnwP->datP = dst->channels; /* Existing non-NULL clip marker. */"),
        ("((int*)bin_datP)[3] != -1", "raw->attributes_offset != UINT32_MAX"),
        ("mnwP->atrP = (unsigned short*)((int)dat_topP + ((int*)bin_datP)[3]);",
         "if (!bridge_motion_attribute(raw, dst, dat_topP, &mnwP->atrP)) return 0;"),
        ("((unsigned short*)bin_datP)[3]", "(int)raw->object_count"),
        ("md2P->p[0] == (void*)-1",
         "bridge_motion_channel_offset(raw, (unsigned)i, 0u) == UINT32_MAX"),
        ("md2P->p[0] = (void*)((char*)md2P->p[0] + (int)dat_topP);",
         "if (!bridge_motion_channel(raw, dst, dat_topP, (unsigned)i, 0u, &md2P->p[0])) return 0;"),
        ("md2P->p[1] == (void*)-1",
         "bridge_motion_channel_offset(raw, (unsigned)i, 1u) == UINT32_MAX"),
        ("md2P->p[1] = (void*)((char*)md2P->p[1] + (int)dat_topP);",
         "if (!bridge_motion_channel(raw, dst, dat_topP, (unsigned)i, 1u, &md2P->p[1])) return 0;"),
    ]
    new = old
    replacement_counts = []
    for before, after in replacements:
        count = new.count(before)
        if count != 1: raise ValueError("MNB native bridge source drift: " + before)
        replacement_counts.append(count)
        new = new.replace(before, after)
    row = {"function":"bhMnbBinRealize", "source_file":"binfunc.c",
        "generated_symbol":"source_bhMnbBinRealizeBridge", "complete":True,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements, "replacement_counts":replacement_counts,
        "classification":"complete-source-production-wired",
        "scope":"complete original metadata, attribute and ordered two-channel relocation control on native bridge work",
        "caller":"import_motion_bridge_slot -> create_motion_bridge -> actual room/enemy/player source motion owners",
        "owner":"MN_WORK, native motion header and pointer channels share one bridge slot; immutable payload offsets are checked services",
        "abi":"PS2 motion12 / MDATA2 8 / MN_WORK24; x64 typed motion/channel/work kept separate from copied payload; datP remains existing non-NULL clip marker",
        "failure":"native allocation/admission remains with caller; original metadata/attribute/channel write order retained; failed candidate is retired without publishing"}
    (out / "room_mnb_bridge.inc").write_text(notice + new + "\n", encoding="utf-8")
    (out / "room_mnb_bridge.json").write_text(json.dumps({"upstream":PIN,"functions":[row]},indent=2)+"\n",encoding="utf-8")
    (out / "room_mnb_bridge.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="binfunc.c:bhMnbBinRealize",tofile="room_mnb_bridge.inc:source_bhMnbBinRealizeBridge")),encoding="utf-8")

    # Same complete source helper already adopted by FILE; real room models
    # publish their authoritative O_WORK pointer directly, without a proxy owner.
    old = extract(source("src/ps2/veronica/prog/dread.c"), "bhKeepObjWork")
    replacements = [
        ("unsigned char* bhKeepObjWork(ML_WORK* mp, unsigned char* sp)",
         "static unsigned char* room_bhKeepObjWork(RecvxRoomObjectWork **workP, uint32_t object_count, unsigned char* sp)"),
        ("((int)sp + 15) & ~0xF", "((uintptr_t)sp + 15u) & ~(uintptr_t)0xFu"),
        ("mp->owP = (O_WORK*)sp;", "*workP = (RecvxRoomObjectWork*)sp;"),
        ("mp->obj_num * 80", "(size_t)object_count * sizeof(RecvxRoomObjectWork)"),
    ]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Room O_WORK source drift: " + before)
        new = new.replace(before, after)
    obj_original = extract(source("src/ps2/veronica/prog/room.c"), "bhSetObjMdl")
    obj_fragment = obj_original[obj_original.index("        if (((unsigned char*)datp[0]"):obj_original.index("        epp->mlwP")].rstrip()
    obj_replacements = [
        ("(unsigned char*)datp[0] == (unsigned char*)'M'", "datp[0] == 'M'"),
        ("(unsigned char*)datp[1] == (unsigned char*)'D'", "datp[1] == 'D'"),
        ("(unsigned char*)datp[2] == (unsigned char*)'L'", "datp[2] == 'L'"),
        ("bhMlbBinRealize(datp, epp->mdl);", "if (recvx_effect_parse_mld(datp, (size_t)(end-datp), block)) return 0;"),
        ("sz = *(unsigned int*)datp;", "if ((size_t)(end-datp) < 8u || memcmp(datp+4u, \"SKIN\", 4u)) return 0;\n            sz = u32(datp);\n            if (sz < 4u || sz > (size_t)(end-datp)-8u) return 0;"),
        ("epp->skp[0] = (int*)&datp[8];", "*skin = datp + 8u; *skin_size = sz - 4u;"),
        ("npSkinConvert(epp->mdl->objP, epp->skp[0]);", "if (recvx_room_skin_parse(block, *skin, *skin_size, checked_skin, NULL, 0)) return 0;"),
    ]
    obj_adapted = obj_fragment
    for before, after in obj_replacements:
        if before not in obj_adapted: raise ValueError("Object SKIN source drift: " + before)
        obj_adapted = obj_adapted.replace(before, after)
    obj_prefix = "static int source_room_object_model(const unsigned char *datp, const unsigned char *end,\n    RecvxMldBlockView *block, const unsigned char **skin, uint32_t *skin_size, RecvxRoomSkinView *checked_skin)\n{\n    uint32_t sz;\n"
    obj_suffix = "\n    return 1;\n}"
    obj_body = obj_prefix + obj_adapted + obj_suffix
    inverse = obj_adapted
    for before, after in reversed(obj_replacements): inverse = inverse.replace(after, before)
    if inverse != obj_fragment: raise ValueError("Object SKIN source inverse mismatch")
    (out / "room_model_work.inc").write_text(notice + new + "\n" + obj_body + "\n", encoding="utf-8")
    (out / "room_object_skin.json").write_text(json.dumps({"upstream":PIN,"function":"bhSetObjMdl","source_file":"room.c","complete":False,
        "source_scope":"contiguous direct MDL / SKIN size+8 / realize / convert branch; placement remains existing source owner",
        "source_sha256":hashlib.sha256(obj_fragment.encode()).hexdigest(),"generated_sha256":hashlib.sha256(obj_body.encode()).hexdigest(),
        "replacements":obj_replacements,"wrapper_prefix":obj_prefix,"wrapper_suffix":obj_suffix,"inverse_matches_source":True,
        "adaptation":"immutable descriptor preflight validates original conversion operands; actual bind conversion at Monitor material initialization and skin draw evaluation use existing source adapters"},indent=2)+"\n",encoding="utf-8")
    (out / "room_object_skin.patch").write_text("".join(difflib.unified_diff(obj_fragment.splitlines(True),obj_body.splitlines(True),fromfile="room.c:bhSetObjMdl.branch",tofile="room_model_work.inc:source_room_object_model")),encoding="utf-8")
    (out / "room_model_work.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhKeepObjWork", "source_file":"dread.c", "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),"replacements":replacements,
        "scope":"complete body; existing FILE registration reused, no new complete count",
        "owner":"actual enemy model / room object / item object_work pointer; caller-owned aligned O_WORK80",
        "admission":"nonempty model counts, total capacity/alignment and address overflow checked by room binder"}]},indent=2)+"\n",encoding="utf-8")
    (out / "room_model_work.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="dread.c:bhKeepObjWork",tofile="room_model_work.inc:room_bhKeepObjWork")),encoding="utf-8")


    # Source dynamic palette-bank allocation is shared across room streams.
    texture_source = extract(source("src/ps2/veronica/prog/ps2_texture.c"), "bhSetMemPvpTexture")
    a = texture_source.index("                    if (bk_id == 255)")
    b = texture_source.index("                    gidx &=", a)
    old = texture_source[a:b].rstrip()
    replacements = [("sys->ef_pbnk", "(*dynamic_bank)"), ("et_ct", "word_count"),
        ("bk_id = (*dynamic_bank);", "bk_id = (uint16_t)(*dynamic_bank);")]
    new = old
    for before, after in replacements:
        new = new.replace(before, after)
    prefix = ("static uint16_t source_effect_palette_bank(uint16_t bk_id, int32_t *dynamic_bank, uint16_t word_count)\n{\n")
    suffix = "\n    return bk_id;\n}"
    body = prefix + new + suffix
    fork = extract(enhanced_source('src/ps2/veronica/prog/ps2_texture.c'), "bhSetMemPvpTexture")
    if old not in fork: raise ValueError("Review nested dynamic palette allocation difference")
    (out/"room_effect_palette_cursor.inc").write_text(notice+body+"\n",encoding="utf-8")
    (out/"room_effect_palette_cursor.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhSetMemPvpTexture", "source_file":"ps2_texture.c", "complete":False,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "source_fragment":old,"replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "scope":"dynamic bank selection/advance/wrap only; no raw PLI/TIM2 relocation or device ABI",
        "caller":"Monitor case2 room effect stream -> live parser -> source_effect_palette_bank",
        "owner":"live TitleSYS ef_pbnk; parser publishes resolved_bank and staging consumes it without replay",
        "classification":"partial-source-production-wired"}]},indent=2)+"\n",encoding="utf-8")
    (out/"room_effect_palette_cursor.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="ps2_texture.c:bhSetMemPvpTexture.dynamic-bank",tofile="room_effect_palette_cursor.inc",n=10000)),encoding="utf-8")

    # Original registration tail consumes real accepted slot counts/banks.
    # SYS slot identities remain distinct from the native room stream map.
    room_set = extract(source("src/ps2/veronica/prog/room.c"), "bhSetRoom")
    start = room_set.index("    efp = rom->effp;")
    stop = room_set.index("    for (i = 0; i < rom->eff_n; i++, efp++)", room_set.index("    for (i = 30;", start))
    clear = room_set[start:stop].rstrip()
    start = room_set.index("    for (i = 0; i < rom->eff_n; i++, efp++)", stop)
    stop = room_set.index("    sys->memp = reladr;", start)
    register = room_set[start:stop].rstrip()
    fragments = [clear, register]
    old = "\n\n".join(fragments)
    replacements = [
        ("rom->effp", "view->data + offset"),
        ("i < rom->eff_n; i++, efp++", "i < view->counts[5]; i++, efp += 68u"),
        ("efp->id", "u16(efp + 4u)"),
        ("        if (((u16(efp + 4u) >= 30)",
         "        if (u16(efp + 4u) >= 450u) return fail(error, error_size, \"room effect texture id invalid\", RECVX_ROOM_BAD_CHUNK);\n        if (((u16(efp + 4u) >= 30)"),
        ("sys->efm[u16(efp + 4u)].flg &= ~0x200;", "room->effect_texture_stream[u16(efp + 4u)] = UINT32_MAX;"),
        ("(!(sys->efm[u16(efp + 4u)].flg & 0x200))", "(room->effect_texture_stream[u16(efp + 4u)] == UINT32_MAX)"),
        ("sys->efm[u16(efp + 4u)].flg |= 0x200;", "room->effect_texture_stream[u16(efp + 4u)] = texdat;\n            ++room->effect_texture_total;"),
        ("texhed = (unsigned int*)&sys->rdtp[*(unsigned int*)texdat];",
         "const int stream_result = room_effect_texture_stream_at(view, texdat, &texhed, error, error_size);\n            if (stream_result) return stream_result;"),
        ("texdat += 4;", "texdat++;"),
        ("nbTex = bhSetMemPvpTexture(&sys->ef_tlist, (unsigned char*)texhed, sys->ef_ct);",
         "RecvxRoomEffectTextureAccepted accepted = {0};\n            const int published = step(context, u16(efp + 4u), texdat - 1u, texhed, &accepted, error, error_size);\n            if (published) return published;\n            ++room->effect_texture_accepted;\n            if (!accepted.slot_count || sys->ef_ct < 0 || sys->ef_ct > 450 || accepted.slot_count > 450u - (uint32_t)sys->ef_ct)\n                return fail(error, error_size, \"room effect accepted slot count invalid\", RECVX_ROOM_REQUIRED);\n            nbTex = (int32_t)accepted.slot_count;"),
        ("            nbt--;", "            /* Native table validation replaces the disk remaining-count cursor. */"),
        ("sys->efm[u16(efp + 4u)].obj_num", "owner->efm_obj_num[u16(efp + 4u)]"),
        ("*(unsigned char*)(sys->ef_tlist.textures[sys->ef_tn[u16(efp + 4u)]].texaddr + 4)", "accepted.first_bank"),
        ("sys->ef_tlist.nbTexture", "owner->nbTexture"),
        ("sys->ef_tn", "owner->ef_tn"), ("sys->ef_pbkb", "owner->ef_pbkb"),
        ("sys->ef_ct", "owner->ef_ct"), ("sys->ef_extn", "owner->ef_extn"),
        ("            owner->ef_pbkb[u16(efp + 4u)] = accepted.first_bank;",
         "            owner->ef_pbkb[u16(efp + 4u)] = accepted.first_bank;\n            owner->slot_count[u16(efp + 4u)] = accepted.slot_count;")]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Room effect registration source drift: " + before)
        new = new.replace(before, after)
    prefix = ("static int source_bhSetRoomEffectTextures(RecvxRoomRuntimeView *room, uint32_t offset,\n"
        "    uint32_t texdat, RecvxRoomEffectTextureStep step, void *context, char *error, size_t error_size)\n"
        "{\n    const RecvxRoomResourceView *view = room->resource;\n"
        "    RecvxEffectTextureOwner *owner = room->effect_textures;\n"
        "    const unsigned char *efp;\n    uint32_t i, texhed;\n    int32_t nbTex;\n")
    suffix = "\n    return RECVX_ROOM_OK;\n}"
    body = prefix + new + suffix
    fork = extract(enhanced_source('src/ps2/veronica/prog/room.c'), "bhSetRoom")
    # The fork stores a host pointer in PC_SLOT. Its bank is still byte 4.
    # Normalize that one read only for comparison, never in generated code.
    address = "sys->ef_tlist.textures[sys->ef_tn[efp->id]].texaddr"
    bank = f"PC_SLOT(unsigned char*, &{address}, 0)[4]"
    if fork.count(bank) != 1:
        raise ValueError("Review enhanced effect bank slot")
    reviewed_fork = fork.replace(bank, f"*(unsigned char*)({address} + 4)", 1)
    for fragment in fragments:
        if fragment not in reviewed_fork: raise ValueError("Review selected enhanced effect-registration difference")
    row = {"function":"bhSetRoom", "source_function":"bhSetRoom",
        "generated_symbol":"source_bhSetRoomEffectTextures",
        "source_file":"room.c", "complete":False, "source_fragments":fragments,
        "source_function_sha256":hashlib.sha256(room_set.encode()).hexdigest(),
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "replacements":replacements, "wrapper_prefix":prefix, "wrapper_suffix":suffix,
        "scope":"source clear-ID, ef_tn reset and first-registration/count/slot/bank tail; typed efm obj_num mapping only, raw efm/TEXLIST ABI and memp tail excluded",
        "owner":"live SYS effect_textures; room borrows it and derives ID->stream; real CPU/GPU acceptance supplies slot count/first bank, source tail retains accepted prefixes",
        "selected_fork":"both fragments match after one PC_SLOT bank read projection; PS2 controls registration"}
    (out/"room_effect_registration.inc").write_text(notice+body+"\n",encoding="utf-8")
    (out/"room_effect_registration.json").write_text(json.dumps({"upstream":PIN,"functions":[row]},indent=2)+"\n",encoding="utf-8")
    (out/"room_effect_registration.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="room.c:bhSetRoom.effect-texture-registration",tofile="room_effect_registration.inc:source_bhSetRoomEffectTextures",n=100000)),encoding="utf-8")

    # Original live effect-list retirement view; the checked registry release
    # consumes these writes and refusal retains them before the source restore.
    release_source = source("src/ps2/veronica/prog/ps2_texture.c")
    release = extract(release_source, "bhReleaseMainTexture")
    start = release.index("    if (sys->ef_extn != 0)")
    fragment = release[start:release.index("    if (sys->ren_tlist.nbTexture", start)].rstrip()
    replacements = [
        ("sys->ef_tlist.textures = (NJS_TEXNAME*)&sys->ef_tex[sys->ef_ctb].filename;",
         "owner->first_slot = (uint32_t)sys->ef_ctb;"),
        ("njReleaseTexture(&sys->ef_tlist);", "if (!monitor_room_effect_registry_retire()) return 0;"),
        ("sys->ef_tlist.textures = (NJS_TEXNAME*)&sys->ef_tex[0].filename;", "owner->first_slot = 0;"),
        ("sys->ef_tlist.nbTexture", "owner->nbTexture"),
        ("sys->ef_extn", "owner->ef_extn"),
        ("sys->ef_ctb", "owner->ef_ctb"),
    ]
    adapted = fragment
    for before, after in replacements:
        if before not in adapted: raise ValueError("Effect retirement source drift: " + before)
        adapted = adapted.replace(before, after)
    prefix = ("static int source_bhReleaseMainTextureEffects(void)\n{\n"
              "    RecvxEffectTextureOwner *owner = &sys->effect_textures;\n")
    suffix = "\n    return 1;\n}"
    body = prefix + adapted + suffix
    nested = extract(enhanced_source('src/ps2/veronica/prog/ps2_texture.c'), "bhReleaseMainTexture")
    if fragment not in nested: raise ValueError("Effect retirement nested fragment drift")
    (out/"room_effect_retirement.inc").write_text(notice+body+"\n",encoding="utf-8")
    (out/"room_effect_retirement.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhReleaseMainTexture", "source_file":"ps2_texture.c", "complete":False,
        "generated_symbol":"source_bhReleaseMainTextureEffects", "source_fragments":[fragment],
        "source_function_sha256":hashlib.sha256(release.encode()).hexdigest(),
        "source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"replacements":replacements,
        "caller":"Monitor room replacement/session checked texture retirement",
        "owner":"live SYS effect_textures first_slot/nbTexture; checked source effect release consumes the source view after GPU and model retirement",
        "scope":"contiguous effect TEXLIST view/release/restore only; main/entity release loops, render texture and garbage/ring excluded",
        "selected_nested_exact":True}]},indent=2)+"\n",encoding="utf-8")
    (out/"room_effect_retirement.patch").write_text("".join(difflib.unified_diff(fragment.splitlines(True),body.splitlines(True),
        fromfile="ps2_texture.c:bhReleaseMainTexture.effect-view",tofile="room_effect_retirement.inc:source_bhReleaseMainTextureEffects",n=100000)),encoding="utf-8")
    # FinishRoom model-control slice. Native callbacks consume the real room
    # model owner at each original calculation/MASK point, retaining refusals.
    finish_models = extract(source("src/ps2/veronica/prog/room.c"), "bhFinishRoom")
    a = finish_models.index("    pwp = ene;", finish_models.index("sys->lspp = NULL;"))
    b = finish_models.index("    bhInitLight();", a)
    old = finish_models[a:b].rstrip()
    replacements = [
        ("    pwp = ene;", "    /* Actual room record/model indices replace packed PS2 work strides. */"),
        ("i < rom->ene_n; i++, pwp++", "i < runtime->enemy_count; i++"),
        ("j < pwp->mdl_n", "j < runtime->enemy_models[i].model_count"),
        ("sys->memp = bhKeepObjWork(&pwp->mdl[j], sys->memp);",
         "result = room_keep_model_work(allocation, &runtime->enemy_models[i].models[j].object_work,\n                runtime->enemy_models[i].models[j].object_count, error, error_size);\n            if (result) return result;"),
        ("bhCalcModel(pwp);", "if (model_step && !model_step(context, i, j, error, error_size)) return RECVX_ROOM_REQUIRED;"),
        ("pwp->id > 90", "runtime->enemies[i].id > 90u"),
        ("bhInitMask(pwp);", "if (mask_step && !mask_step(context, i, error, error_size)) return RECVX_ROOM_REQUIRED;"),
        ("    owp = sys->obwp + 4;", "    /* Source reserves object records0..3 for player equipment. */"),
        ("i < rom->obj_n; i++, owp++", "i < runtime->object_count; i++"),
        ("sys->memp = bhKeepObjWork(owp->mlwP, sys->memp);   ",
         "result = room_keep_model_work(allocation, &runtime->objects[i].object_work, runtime->objects[i].model_object_count, error, error_size);\n        if (result) return result;"),
        ("    owp = sys->itwp;", "    /* Item records start at zero. */"),
        ("i < rom->itm_n; i++, owp++", "i < runtime->item_count; i++"),
        ("sys->memp = bhKeepObjWork(owp->mlwP, sys->memp);",
         "result = room_keep_model_work(allocation, &runtime->items[i].object_work, runtime->items[i].model_object_count, error, error_size);\n        if (result) return result;"),
    ]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("FinishRoom model source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(replacements): inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("FinishRoom model inverse drift")
    prefix = "static int source_bhFinishRoomModels(RecvxRoomRuntimeView *runtime, RoomModelWorkAllocation *allocation,\n    RecvxRoomModelWorkStep model_step, RecvxRoomMaskWorkStep mask_step, void *context,\n    char *error, size_t error_size)\n{\n    uint32_t i, j;\n    int result;\n"
    suffix = "\n    return RECVX_ROOM_OK;\n}"
    body = prefix + new + suffix
    (out / "room_finish_models.inc").write_text(notice + body + "\n",encoding="utf-8")
    (out / "room_finish_models.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhFinishRoom.model-control", "source_file":"room.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "inverse_matches_source":True,
        "scope":"partial FinishRoom control; existing symbol not recounted; production allocation reads/writes the live SYS arena cursor at each source keep before model/MASK callbacks; independent caller storage remains contiguous; refusal retains accepted allocation/model/MASK prefix"}]},indent=2)+"\n",encoding="utf-8")
    (out / "room_finish_models.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="room.c:bhFinishRoom.model-control",tofile="room_finish_models.inc:source_bhFinishRoomModels")),encoding="utf-8")

    # Adopt only bhInitMask's absent-data mutations. Original exp0/1/2
    # allocations and continuous face control remain an explicit open boundary.
    original_mask = extract(source("src/ps2/veronica/prog/face.c"), "bhInitMask")
    a = original_mask.index("        pp->mdflg &= ~0x100;")
    b = original_mask.index("        return;", a)
    old = original_mask[a:b].rstrip()
    replacements = [("pp->mdflg", "state->model_flags"), ("~0x100", "~0x100u")]
    replacements += [("pp->mlwP->owP["+str(i)+"].flg", "model->object_work["+str(i)+"].flags") for i in range(6,11)]
    replacements += [("0x4;", "0x4u;")]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Absent MASK source drift: " + before)
        new = new.replace(before, after)
    prefix = "static void source_bhInitMaskAbsent(RecvxRoomEntityState *state, RecvxRoomEnemyModel *model)\n{\n"
    suffix = "\n}"
    body = prefix + new + suffix
    (out / "room_mask_absent.inc").write_text(notice+body+"\n",encoding="utf-8")
    (out / "room_mask_absent.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhInitMask.absent-data-writes", "source_file":"face.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "scope":"partial original body; mdflg disable + O_WORK nodes6..10; no exp0/1/2 or continuous-control claim",
        "caller":"accepted FinishRoom per-enemy MASK callback", "owner":"real room enemy state/model work; actor graph borrows derived flag"}]},indent=2)+"\n",encoding="utf-8")
    (out / "room_mask_absent.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="face.c:bhInitMask.absent-data-writes",tofile="room_mask_absent.inc:source_bhInitMaskAbsent")),encoding="utf-8")

    finish = extract(source("src/ps2/veronica/prog/room.c"), "bhFinishRoom")
    # FinishRoom motion control and source publication prefixes; the bounded
    # MNB decoder remains a checked native service, so these are slices only.
    motion_bodies, motion_patches, motion_rows = [], [], []
    def motion_slice(name, old, replacements, prefix, suffix):
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("FinishRoom motion source drift: "+before)
            new = new.replace(before, after)
        body = prefix+new+suffix
        motion_bodies.append(body)
        motion_patches.extend(difflib.unified_diff(old.splitlines(True), body.splitlines(True),
            fromfile="room.c:"+name,tofile="room_finish_motion.inc:"+name))
        motion_rows.append({"function":name,"source_file":"room.c",
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_slice_sha256":hashlib.sha256(new.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
            "replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
            "scope":"source control/publication slice, not complete function",
            "owner":"existing room motion banks/cache and actual actor current/previous pointers; prefix writes retained"})
    room_source = source("src/ps2/veronica/prog/room.c")
    # Entire FinishRoom saved/POS branch on the actual prepared player and EXP0.
    # This is one slice of the existing partial symbol, not another full body.
    placement_start = finish.index("    if ((sys->cb_flg & 0x800000))")
    placement_end = finish.index("    if ((sys->ss_flg & 0x100))", placement_start)
    placement_original = finish[placement_start:placement_end].rstrip()
    placement_replacements = [
        ("plp->", "player->"),
        ("((EXP_WORK*)player->exp0)->", "expansion->"),
        ("sys->cb_flg", "(*binding->callback_flags)"),
        ("sys->flr_no", "(char)*binding->saved_floor"),
        ("sys->ply_stflg", "binding->saved_status"),
        ("sys->ply_wno", "binding->saved_weapon"),
        ("sys->ply_id", "(unsigned char)*binding->player_id"),
        ("sys->ply_pos.x", "binding->saved_position[0]"),
        ("sys->ply_pos.y", "binding->saved_position[1]"),
        ("sys->ply_pos.z", "binding->saved_position[2]"),
        ("sys->ply_ang", "(*binding->saved_angle)"),
        ("rom->pos_n", "binding->room->position_count"),
        ("rom->posp[sys->pos_no].px", "binding->room->positions[*binding->position].x"),
        ("rom->posp[sys->pos_no].py", "binding->room->positions[*binding->position].y"),
        ("rom->posp[sys->pos_no].pz", "binding->room->positions[*binding->position].z"),
        ("rom->posp[sys->pos_no].ay", "binding->room->positions[*binding->position].angle_y"),
        ("rom->grand", "binding->room->grand"),
        ("bhSetFloorNum(plp);",
         "const int floor_result = recvx_actor_source_player_floor(&owner->source, binding->room->grand);\n        if (floor_result) return floor_result == RECVX_ACTOR_SOURCE_INVALID ? RECVX_ROOM_BAD_ARGUMENT : RECVX_ROOM_REQUIRED;")]
    placement_adapted = placement_original
    for before, after in placement_replacements:
        if before not in placement_adapted:
            raise ValueError("FinishRoom player placement source drift: " + before)
        placement_adapted = placement_adapted.replace(before, after)
    placement_prefix = ("static int source_finish_player_placement(RecvxActorGraphRoomOwner *owner,\n"
        "    const RecvxPlayerPlacementBindings *binding)\n{\n"
        "    BH_PWORK *player = &owner->source.player;\n"
        "    EXP_WORK *expansion = owner->source.player_expansion;\n")
    placement_suffix = "\n    return RECVX_ROOM_OK;\n}"
    placement_body = placement_prefix + placement_adapted + placement_suffix
    # The pinned enhanced nested fork adds an optional PC slope snap here.
    # Review that delta explicitly; authored PS2 branch/order remains baseline.
    placement_fork_path = "deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/room.c"
    placement_fork_source = enhanced_source("src/ps2/veronica/prog/room.c")
    placement_fork_function = extract(placement_fork_source, "bhFinishRoom")
    fork_start = placement_fork_function.index("    if ((sys->cb_flg & 0x800000))")
    fork_end = placement_fork_function.index("    if ((sys->ss_flg & 0x100))", fork_start)
    placement_fork_slice = placement_fork_function[fork_start:fork_end].rstrip()
    fork_optional = re.findall(r"#ifdef TARGET_PC\n.*?#endif\n", placement_fork_slice, re.S)
    if len(fork_optional) != 1 or "PC_ROOM_SLOPES" not in fork_optional[0] or "pc_slope_ground" not in fork_optional[0]:
        raise ValueError("FinishRoom player placement selected fork optional-feature drift")
    if placement_fork_slice.replace(fork_optional[0], "", 1) != placement_original:
        raise ValueError("FinishRoom player placement selected fork differs beyond reviewed slope feature")
    (out / "room_finish_player_placement.inc").write_text(notice + placement_body + "\n", encoding="utf-8")
    (out / "room_finish_player_placement.patch").write_text("".join(difflib.unified_diff(
        placement_original.splitlines(True), placement_body.splitlines(True),
        fromfile="room.c:bhFinishRoom.player-placement",
        tofile="room_finish_player_placement.inc:source_finish_player_placement")), encoding="utf-8")
    (out / "room_finish_player_placement.json").write_text(json.dumps({"upstream":PIN,
        "source_function_sha256":hashlib.sha256(finish.encode()).hexdigest(),
        "functions":[{"function":"bhFinishRoom.player-placement", "symbol":"source_finish_player_placement",
            "source_function":"bhFinishRoom", "source_file":"room.c", "complete":False,
            "source_start_offset":placement_start, "source_end_offset":placement_start + len(placement_original),
            "source_sha256":hashlib.sha256(placement_original.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(placement_body.encode()).hexdigest(),
            "replacements":placement_replacements, "wrapper_prefix":placement_prefix, "wrapper_suffix":placement_suffix,
            "scope":"entire contiguous saved/POS placement branch; existing partial bhFinishRoom counted once",
            "owner":"actual prepared graph source.player and live SYS.plexwp EXP_WORK; host placement/collision/action views derive afterwards",
            "boundary":"checked shared bhSetFloorNum service; saved callback clear and accepted player/EXP0 prefix survive later refusal"}],
        "selected_fork":{"path":placement_fork_path,
            "source_function_sha256":hashlib.sha256(placement_fork_function.encode()).hexdigest(),
            "source_slice_sha256":hashlib.sha256(placement_fork_slice.encode()).hexdigest(),
            "review":"only TARGET_PC PC_ROOM_SLOPES/pc_slope_ground block differs; optional enhancement excluded",
            "without_optional_block_matches_ps2":True},
        "exclusions":"remaining FinishRoom/model/resource/tail/reset, full player mode0 timing and cross-room single-player lifetime"},
        indent=2)+"\n", encoding="utf-8")
    effect_original = extract(room_source, "bhSetEffectTable")
    effect_replacements = [
        ("void bhSetEffectTable()", "static int source_bhSetEffectTable(RecvxRoomEffectBinding *binding)"),
        ("EF_WRK* ep;", "RecvxRoomEffectRecord* ep;"),
        ("    int i;", "    unsigned i;\n    int result;"),
        ("rom->effp", "binding->records"),
        ("rom->eff_n", "binding->count"),
        ("sys->efid[i] = bhSetEffectTb((EF_WORK*)ep, NULL, NULL, 0);",
         "result = room_effect_create(binding, ep, i);\n        if (result) return result;"),
        ("bhSetEffectLink(ep, i);", "result = room_effect_link(binding, ep, i);\n        if (result) return result;"),
        ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
    effect_body = effect_original
    for before, after in effect_replacements:
        if effect_body.count(before) != 1:
            raise ValueError("Room effect table source drift: " + before)
        effect_body = effect_body.replace(before, after, 1)
    (out/"room_effect_table.inc").write_text(notice+effect_body+"\n", encoding="utf-8")
    (out/"room_effect_table.patch").write_text("".join(difflib.unified_diff(
        effect_original.splitlines(True), effect_body.splitlines(True),
        fromfile="room.c:bhSetEffectTable", tofile="room_effect_table.inc:source_bhSetEffectTable")), encoding="utf-8")
    (out/"room_effect_table.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhSetEffectTable", "source_file":"room.c", "complete":True,
        "source_sha256":hashlib.sha256(effect_original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(effect_body.encode()).hexdigest(),
        "generated_symbol":"source_bhSetEffectTable", "replacements":effect_replacements,
        "owner":"live room effects/efid projection and shared effect pool; decode/create then link per source record",
        "boundary":"checked host create/link services retained; refusal keeps published prefix; complete helper semantics not claimed"}]},indent=2)+"\n",encoding="utf-8")
    link_original = extract(room_source, "bhSetEffectLink")
    link_replacements = [
        ("void bhSetEffectLink(EF_WRK* efp, int efid)",
         "static int source_bhSetEffectLink(RecvxRoomEffectBinding *binding, RecvxRoomEffectRecord* efp, unsigned efid)"),
        ("BH_PWORK* pwp;", "RecvxRoomEffectTarget target = {0};\n    RecvxRoomEffectTarget* pwp = NULL;"),
        ("O_WRK* op;", "RecvxEffectInstance* op;"),
        ("pwp = plp;", "if (room_effect_target(binding, efp, 1u, &target)) return RECVX_ROOM_BAD_MODEL;\n        pwp = &target;"),
        ("pwp = &ene[efp->lkno];", "if (room_effect_target(binding, efp, 2u, &target)) return RECVX_ROOM_BAD_MODEL;\n        pwp = &target;"),
        ("pwp = (BH_PWORK*)&sys->obwp[efp->lkno];", "if (room_effect_target(binding, efp, 3u, &target)) return RECVX_ROOM_BAD_MODEL;\n        pwp = &target;"),
        ("pwp = (BH_PWORK*)&sys->itwp[efp->lkno];", "if (room_effect_target(binding, efp, 4u, &target)) return RECVX_ROOM_BAD_MODEL;\n        pwp = &target;"),
        ("pwp = (BH_PWORK*)&eff[sys->efid[efp->lkno]];", "if (room_effect_target(binding, efp, 5u, &target)) return RECVX_ROOM_BAD_MODEL;\n        pwp = &target;"),
        ("        pwp = &target;\n        break;\n    }", "        pwp = &target;\n        break;\n    default:\n        return fail(binding->error, binding->error_size, \"room effect link operand invalid\", RECVX_ROOM_BAD_MODEL);\n    }"),
        ("rom->ene_n", "(int32_t)binding->room->enemy_count"),
        ("rom->obj_n", "(int32_t)binding->room->object_count"),
        ("rom->itm_n", "(int32_t)binding->room->item_count"),
        ("rom->eff_n", "(int32_t)binding->count"),
        ("op = &eff[sys->efid[efid]];", "op = &binding->pool->instances[binding->records[efid].slot];"),
        ("pwp->flg", "pwp->state->flags"),
        ("op->flg", "op->flags"),
        ("~0x80", "~0x80u"),
        ("op->lkwkp = (unsigned char*)pwp;", "op->link_kind = (uint32_t)efp->lkflg;\n            op->link_index = (uint32_t)efp->lkno;\n            op->enemy_slot = efp->lkflg == 2 ? (uint32_t)efp->lkno : UINT32_MAX;"),
        ("if (pwp->mlwP->obj_num <= efp->lkono)", "if (room_effect_target_model(binding, pwp, efp)) return RECVX_ROOM_BAD_MODEL;\n            if (pwp->count <= (uint32_t)efp->lkono)"),
        ("op->lkono = efp->lkono;", "op->link_node = (uint32_t)efp->lkono;"),
        ("op->lox = efp->lx;", "op->link_offset[0] = efp->lx;"),
        ("op->loy = efp->ly;", "op->link_offset[1] = efp->ly;"),
        ("op->loz = efp->lz;", "op->link_offset[2] = efp->lz;"),
        ("njCalcPoint(pwp->mtx, (NJS_POINT3*)&efp->lx, (NJS_POINT3*)&efp->px);", "if (room_effect_point(binding, pwp, 0u, efp)) return RECVX_ROOM_BAD_MODEL;"),
        ("njCalcPoint((NJS_MATRIX*)pwp->mlwP->owP[efp->lkono].mtx, (NJS_POINT3*)&efp->lx, (NJS_POINT3*)&efp->px);", "if (room_effect_point(binding, pwp, (uint32_t)efp->lkono, efp)) return RECVX_ROOM_BAD_MODEL;"),
        ("efp->lkflg", "efp->link_kind"),
        ("efp->lkono", "efp->link_node"),
        ("efp->lkno", "efp->link_index"),
        ("efp->lx", "efp->link_offset[0]"),
        ("efp->ly", "efp->link_offset[1]"),
        ("efp->lz", "efp->link_offset[2]"),
        ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
    link_body = link_original
    for before, after in link_replacements:
        if before not in link_body:
            raise ValueError("Room effect link source drift: " + before)
        link_body = link_body.replace(before, after)
    (out/"room_effect_link.inc").write_text(notice+link_body+"\n", encoding="utf-8")
    (out/"room_effect_link.patch").write_text("".join(difflib.unified_diff(
        link_original.splitlines(True), link_body.splitlines(True),
        fromfile="room.c:bhSetEffectLink", tofile="room_effect_link.inc:source_bhSetEffectLink")), encoding="utf-8")
    (out/"room_effect_link.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhSetEffectLink", "source_file":"room.c", "complete":True,
        "source_sha256":hashlib.sha256(link_original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(link_body.encode()).hexdigest(),
        "generated_symbol":"source_bhSetEffectLink", "replacements":link_replacements,
        "owner":"same live room effect record and shared pool; target descriptor borrows actual room state/model work",
        "boundary":"all original control branches retained; checked player/effect target services remain refused; model/point failure retains source flags/link prefix"}]},indent=2)+"\n",encoding="utf-8")
    # Room-return player slices run on existing owners. Missing ancillary
    # services and unrepresented radius/texture/PlyFlip fields remain excluded.
    player_source = source("src/ps2/veronica/prog/player.c")
    change = extract(player_source, "bhInitRoomChangePlayer")
    player_rows, player_bodies, player_patches = [], [], []
    def player_slice(name, old, replacements, prefix, suffix):
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("Room player source drift: " + before)
            new = new.replace(before, after)
        body = prefix+new+suffix
        player_bodies.append(body)
        player_patches.extend(difflib.unified_diff(old.splitlines(True), body.splitlines(True),
            fromfile="player.c:"+name, tofile="room_player_change.inc:"+name))
        player_rows.append({"function":name,"source_function":"bhInitRoomChangePlayer",
            "source_file":"player.c","complete":False,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
            "replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
            "scope":"partial original function; existing shared player owners, no complete initializer claim"})
    flags = change[change.index("    plp->flg &="):change.index("    plp->ar =")].rstrip()
    player_slice("bhInitRoomChangePlayer.flags-attack", flags,
        [("plp->flg","work->flags"),("plp->stflg","work->status"),
         ("plp->mdflg","entity->model_flags"),("plp->at_flg","(*attack_flags)")],
        "static void source_room_player_flags(RecvxPlayerActionWork *work, RecvxRoomEntityState *entity, uint32_t *attack_flags)\n{\n",
        "\n    entity->flags = work->flags;\n    entity->status_flags = work->status;\n}")
    mode = "    *(int*)&plp->mode0 = 1;"
    if mode not in change:raise ValueError("Room player mode drift")
    player_slice("bhInitRoomChangePlayer.mode", mode,
        [("*(int*)&plp->mode0 = 1;", "actor->mode[0] = 1;\n    actor->mode[1] = actor->mode[2] = actor->mode[3] = 0;")],
        "static void source_room_player_mode(RecvxRoomActorState *actor)\n{\n", "\n}")
    head = change[change.index("    ((int*)plp->exp1)[0] = 1;"):change.index("    plp->mlwP->texP")].rstrip()
    head_replacements = []
    for line in head.splitlines():
        match = re.fullmatch(r"    \(\((int|short|char)\*\)plp->exp1\)\[(\d+)\] (=|&=) (-?0x[0-9a-fA-F]+|-?\d+|~0x[0-9a-fA-F]+);", line)
        if not match:continue
        kind,index,op,value=match.groups();width={"int":4,"short":2,"char":1}[kind]
        if op=="&=":replacement="room_player_head_and(workspace, "+str(int(index)*width)+"u, "+value+"u);"
        else:replacement="room_player_head_write(workspace, "+str(int(index)*width)+"u, "+str(width)+"u, (uint32_t)("+value+"));"
        head_replacements.append((line.strip(),replacement))
    if len(head_replacements)!=21:raise ValueError("Room player head write count drift: "+str(len(head_replacements)))
    player_slice("bhInitRoomChangePlayer.exp1", head, head_replacements,
        "static void source_room_player_head(unsigned char *workspace)\n{\n", "\n}")
    enable="    plp->flg |= 0x800;"
    if enable not in change:raise ValueError("Room player floor flag drift")
    player_slice("bhInitRoomChangePlayer.floor-flag",enable,[("plp->flg","work->flags")],
        "static void source_room_player_floor_flag(RecvxPlayerActionWork *work, RecvxRoomEntityState *entity)\n{\n",
        "\n    entity->flags = work->flags;\n}")
    motion=change[change.index("    ((EXP_WORK*)plp->exp0)->bpx ="):change.index("    (void*)plp->mtn_tp;")].rstrip()
    motion_replacements=[
        ("((EXP_WORK*)plp->exp0)->bpx", "probe->probe[0]"),
        ("((EXP_WORK*)plp->exp0)->bpy", "probe->probe[1]"),
        ("((EXP_WORK*)plp->exp0)->bpz", "probe->probe[2]"),
        ("plp->px","entity->position[0]"),("plp->py","entity->position[1]"),("plp->pz","entity->position[2]"),
        ("plp->hokan_count","actor->interpolation_count"),("plp->hokan_rate","actor->interpolation_rate"),
        ("plp->frm_no","actor->frame"),("plp->frm_mode","actor->frame_mode"),
        ("plp->mtn_no = PlMtnAct[((EXP_WORK*)plp->exp0)->wpntp][((EXP_WORK*)plp->exp0)->dmlvl][0];",
         "if (work->weapon_type > 1u || work->damage_level > 2u) return RECVX_ROOM_BAD_ARGUMENT;\n    actor->motion_number = room_player_motions[work->weapon_type][work->damage_level][0];"),
        ("plp->mtn_add","actor->motion_add"),("plp->mtn_md","actor->motion_mode"),
        ("plp->mtn_tp = (unsigned char*)PlyFlip;", "actor->motion_type = recvx_player_motion_remap_table();")]
    player_slice("bhInitRoomChangePlayer.probe-motion",motion,motion_replacements,
        "static int source_room_player_motion(RecvxRoomActorState *actor, const RecvxPlayerActionWork *work, const RecvxRoomEntityState *entity, RecvxPlayerCollisionProbe *probe)\n{\n",
        "\n    return RECVX_ROOM_OK;\n}")
    table = re.search(r"const unsigned short PlMtnAct\[2\]\[3\]\[7\]\s*=\s*\{.*?\};",player_source,re.S)
    if table is None:raise ValueError("Room player source motion table missing")
    native_table=table[0].replace("const unsigned short PlMtnAct", "static const unsigned short room_player_motions")
    (out/"room_player_change.inc").write_text(notice+native_table+"\n\n"+"\n\n".join(player_bodies)+"\n",encoding="utf-8")
    (out/"room_player_change.patch").write_text("".join(player_patches),encoding="utf-8")
    (out/"room_player_change.json").write_text(json.dumps({"upstream":PIN,"functions":player_rows,
        "source_function_sha256":hashlib.sha256(change.encode()).hexdigest(),
        "motion_table_sha256":hashlib.sha256(table[0].encode()).hexdigest(),
        "exclusions":"radius/texture/shadow/kdnp/MothEgg/SubPack/hair/pouch/arm tail; PlyFlip identity included; full initializer not adopted"},indent=2)+"\n",encoding="utf-8")

    # Initial player slices share the production owners with room-return. Each
    # entry is a contiguous original range; excluded services remain explicit.
    initial = extract(player_source, "bhSetPlayer")
    initial_rows, initial_bodies, initial_patches = [], [], []
    def initial_slice(scope, symbol, old, replacements, arguments, suffix="\n}", result="void", prologue=""):
        if old not in initial: raise ValueError("Initial player source slice missing: " + scope)
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("Initial player source drift: " + before)
            new = new.replace(before, after)
        prefix = "static " + result + " " + symbol + "(" + arguments + ")\n{\n" + prologue
        body = prefix + new + suffix
        initial_bodies.append(body)
        initial_patches.extend(difflib.unified_diff(old.splitlines(True), body.splitlines(True),
            fromfile="player.c:bhSetPlayer." + scope, tofile="room_player_initial.inc:" + symbol))
        initial_rows.append({"function":"bhSetPlayer." + scope, "symbol":symbol,
            "source_function":"bhSetPlayer", "source_file":"player.c", "complete":False,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
            "replacements":replacements, "wrapper_prefix":prefix, "wrapper_suffix":suffix,
            "scope":"partial original function; live player owners; no complete initializer claim"})
    def initial_range(start, end):
        a = initial.index(start)
        return initial[a:initial.index(end, a)].rstrip()
    initial_slice("flags-id", "source_initial_player_flags",
        initial_range("    plp->flg = 0x119;", "    plp->param = 0;"),
        [("plp->flg", "work->flags"), ("plp->wpnr_no", "weapon"),
         ("plp->mdflg", "entity->model_flags"), ("plp->id", "actor->id"), ("plp->type", "actor->type")],
        "RecvxRoomActorState *actor, RecvxPlayerActionWork *work, RecvxRoomEntityState *entity, unsigned weapon",
        "\n    entity->flags = work->flags;\n    entity->status_flags = work->status;\n}")
    initial_slice("link-offset", "source_initial_player_link_offset",
        "    plp->lox = plp->loy = plp->loz = 0;",
        [("plp->lox", "entity->link_offset[0]"), ("plp->loy", "entity->link_offset[1]"),
         ("plp->loz", "entity->link_offset[2]")], "RecvxRoomEntityState *entity")
    initial_slice("mode-counters", "source_initial_player_mode",
        initial_range("    *(int*)&plp->mode0 = 1;", "    plp->lkwkp = NULL;"),
        [("*(int*)&plp->mode0 = 1;", "actor->mode[0] = 1;\n    actor->mode[1] = actor->mode[2] = actor->mode[3] = 0;"),
         ("plp->ct0", "actor->counters[0]"), ("plp->ct1", "actor->counters[1]"),
         ("plp->ct2", "actor->counters[2]"), ("plp->ct3", "actor->counters[3]")], "RecvxRoomActorState *actor")
    initial_slice("parent", "source_initial_player_parent", "    plp->lkwkp = NULL;",
        [("plp->lkwkp = NULL;", "entity->link_valid = 0;")], "RecvxRoomEntityState *entity")
    initial_slice("frame-model", "source_initial_player_frame",
        initial_range("    plp->frm_no = 0;", "    plp->at_flg = 0;"),
        [("plp->frm_no", "actor->frame"), ("plp->mtn_no", "actor->motion_number"),
         ("plp->mdl_no", "actor->model_number")], "RecvxRoomActorState *actor")
    initial_slice("attack", "source_initial_player_attack", "    plp->at_flg = 0;",
        [("plp->at_flg", "(*attack_flags)")], "uint32_t *attack_flags")
    initial_slice("scale", "source_initial_player_scale",
        initial_range("    plp->sx = plp->sxb = 1.0f;", "    plp->kdnp = NULL;"),
        [("plp->sxb", "actor->previous_scale[0]"), ("plp->syb", "actor->previous_scale[1]"),
         ("plp->szb", "actor->previous_scale[2]"), ("plp->sx", "actor->scale[0]"),
         ("plp->sy", "actor->scale[1]"), ("plp->sz", "actor->scale[2]")], "RecvxRoomActorState *actor")
    initial_slice("weapon", "source_initial_player_weapon",
        initial_range("    if (plp->wpnr_no < 10)", "    plp->clp_jno[0] = 0;"),
        [("plp->wpnr_no", "weapon"), ("((EXP_WORK*)plp->exp0)->wpntp", "work->weapon_type")],
        "RecvxPlayerActionWork *work, unsigned weapon")
    initial_slice("clip-nodes", "source_initial_player_clips",
        initial_range("    plp->clp_jno[0] = 0;", "    plp->cpcl = PlyCapColTab;"),
        [("plp->clp_jno", "actor->clip_nodes")], "RecvxRoomActorState *actor")
    initial_slice("exp1", "source_initial_player_head",
        initial_range("    ((int*)plp->exp1)[0] = 1;", "    bhSetShadow("),
        [("((int*)plp->exp1)[0] = 1;", "memcpy(workspace, &initial_head_flags, sizeof(initial_head_flags));"),
         ("((short*)plp->exp1)[34] = -1;", "memcpy(workspace + 68u, &initial_head_sentinel, sizeof(initial_head_sentinel));")],
        "unsigned char *workspace", prologue="    const uint32_t initial_head_flags = 1u;\n    const int16_t initial_head_sentinel = -1;\n")
    initial_slice("floor-flag", "source_initial_player_floor_flag", "    plp->flg |= 0x800;",
        [("plp->flg", "work->flags")], "RecvxPlayerActionWork *work, RecvxRoomEntityState *entity",
        "\n    entity->flags = work->flags;\n}")
    initial_slice("damage-level", "source_initial_player_damage",
        initial_range("    if (plp->hp >= 120)", "    plp->hokan_count = 0;"),
        [("plp->hp", "hp"), ("plp->stflg", "work->status"),
         ("((EXP_WORK*)plp->exp0)->dmlvl", "work->damage_level")],
        "RecvxPlayerActionWork *work, int32_t hp")
    initial_slice("motion", "source_initial_player_motion",
        initial_range("    plp->hokan_count = 0;", "    (void*)plp->mtn_tp;"),
        [("plp->hokan_count", "actor->interpolation_count"), ("plp->hokan_rate", "actor->interpolation_rate"),
         ("plp->frm_mode", "actor->frame_mode"),
         ("plp->mtn_no = PlMtnAct[((EXP_WORK*)plp->exp0)->wpntp][((EXP_WORK*)plp->exp0)->dmlvl][0];",
          "if (work->weapon_type > 1u || work->damage_level > 2u) return RECVX_ROOM_BAD_ARGUMENT;\n    actor->motion_number = initial_player_motions[work->weapon_type][work->damage_level][0];"),
         ("plp->mtn_add", "actor->motion_add"), ("plp->mtn_md", "actor->motion_mode"),
         ("plp->mtn_tp = (unsigned char*)PlyFlip;", "actor->motion_type = recvx_player_motion_remap_table();")],
        "RecvxRoomActorState *actor, const RecvxPlayerActionWork *work", "\n    return RECVX_ROOM_OK;\n}", result="int")
    initial_table = table[0].replace("const unsigned short PlMtnAct", "static const unsigned short initial_player_motions")
    (out/"room_player_initial.inc").write_text(notice+initial_table+"\n\n"+"\n\n".join(initial_bodies)+"\n",encoding="utf-8")
    (out/"room_player_initial.patch").write_text("".join(initial_patches),encoding="utf-8")
    (out/"room_player_initial.json").write_text(json.dumps({"upstream":PIN, "functions":initial_rows,
        "source_function_sha256":hashlib.sha256(initial.encode()).hexdigest(),
        "motion_table_sha256":hashlib.sha256(table[0].encode()).hexdigest(),
        "owner":"actual player actor/action/entity/head/attack owners; independent atomic API stages the same generated helpers",
        "exclusions":"param/radius/ofx-aox/resource pointers/matrix pointer/kdnp/cpcl/hair/shadow/camera/MothEgg/SubPack/pouch/snapshot/arm tail and full mode0 scheduling; source motion/tree is a checked caller service"},indent=2)+"\n",encoding="utf-8")
    # Reuse the full floor source on the real player at the exact initial
    # caller. Only py snaps here; gpy and EXP probes retain placement values.
    floor_fork_path = "deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/player.c"
    floor_fork = extract(enhanced_source("src/ps2/veronica/prog/player.c"), "bhSetPlayer")
    if floor_fork != initial: raise ValueError("Initial floor selected fork differs from PS2")
    floor_old = initial_range("    bhSetFloorNum(plp);", "    if (plp->hp >= 120)")
    if floor_old != "    bhSetFloorNum(plp);\n    \n    plp->py = rom->grand[plp->flr_no + 2];":
        raise ValueError("Initial floor caller extent drift")
    floor_prefix = "static int source_initial_player_floor(BH_PWORK *player, const float ground[31], RecvxActorSourceState *live)\n{\n"
    floor_suffix = "\n    return RECVX_ACTOR_SOURCE_OK;\n}"
    floor_replacements = [
        ("bhSetFloorNum(plp);", "const int floor_result = source_initial_player_floor_select(player, ground, live);\n    if (floor_result) return floor_result;"),
        ("plp->", "player->"), ("rom->grand", "ground")]
    floor_new = floor_old
    for before, after in floor_replacements:
        if before not in floor_new: raise ValueError("Initial floor source drift: " + before)
        floor_new = floor_new.replace(before, after)
    floor_body = floor_prefix + floor_new + floor_suffix
    (out/"room_initial_player_floor.inc").write_text(notice+floor_body+"\n",encoding="utf-8")
    (out/"room_initial_player_floor.patch").write_text("".join(difflib.unified_diff(
        floor_old.splitlines(True),floor_body.splitlines(True),
        fromfile="player.c:bhSetPlayer.floor",tofile="room_initial_player_floor.inc:source_initial_player_floor")),encoding="utf-8")
    (out/"room_initial_player_floor.json").write_text(json.dumps({"upstream":PIN,
        "source_function_sha256":hashlib.sha256(initial.encode()).hexdigest(),
        "selected_fork":{"path":floor_fork_path,"equal_to_ps2":True,
            "source_function_sha256":hashlib.sha256(floor_fork.encode()).hexdigest(),
            "optional_features_adopted":False},
        "functions":[{"function":"bhSetPlayer.floor", "symbol":"source_initial_player_floor",
            "source_function":"bhSetPlayer", "source_file":"player.c", "complete":False,
            "source_sha256":hashlib.sha256(floor_old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(floor_body.encode()).hexdigest(),
            "replacements":floor_replacements,"wrapper_prefix":floor_prefix,"wrapper_suffix":floor_suffix}],
        "owner":"prepared graph player at production initial callback; explicit local BH_PWORK for independent atomic API",
        "service":"existing complete bhSetFloorNum; explicit-ground full body shared by isolated and scoped source callers",
        "writes":"floor/previous-floor, then py only; gpy and EXP probes unchanged; refusal retains earlier source prefix",
        "exclusions":"full bhSetPlayer, shadow, forced CUT timing, saved mode0 dispatch and cross-room player lifetime"},indent=2)+"\n",encoding="utf-8")
    # Complete bhInitPlayer runs on the real source player and live SYS refs.
    # Narrow native allocation refusals retain the source-authored prefix.
    startup = extract(player_source, "bhInitPlayer")
    startup_signature = "static int source_bhInitPlayer(BH_PWORK *player, const RecvxPlayerStartupBindings *startup)"
    startup_replacements = [
        ("void bhInitPlayer()", startup_signature),
        ("npSetMemory((unsigned char*)plp, sizeof(BH_PWORK), 0);",
         "memset((unsigned char*)player, 0, sizeof(BH_PWORK));")]
    allocation_rows = re.findall(r"    sys->(\w+) = bhGetFreeMemory\((\d+), 32\);", startup)
    if len(allocation_rows) != 11: raise ValueError("Player startup allocation count drift")
    for index, (field, _) in enumerate(allocation_rows):
        startup_replacements.append(("sys->" + field, "(*startup->workspace[" + str(index) + "])"))
    for index, (_, size) in enumerate(allocation_rows):
        slot = "(*startup->workspace[" + str(index) + "])"
        startup_replacements.append((
            slot + " = bhGetFreeMemory(" + size + ", 32);",
            slot + " = startup->allocate(" + str(index) + "u, " + size + ", 32);\n    if (!" + slot + ") return 0;"))
    startup_replacements.extend([
        ("sys->mempb", "(*startup->checkpoint)"),
        ("sys->memp", "(*startup->cursor)"),
        ("sys->ss_flg", "(*startup->save_flags)"),
        ("sys->ply_stflg", "startup->saved_status"),
        ("sys->ply_hp", "startup->saved_hp"),
        ("sys->ply_wno", "startup->saved_weapon"),
        ("sys->ply_id", "(unsigned char)*startup->player_id"),
        ("sys->cb_flg", "(*startup->callback_flags)"),
        ("sys->gm_mode", "(*startup->game_mode)"),
        ("plp->", "player->"),
        ("\n}", "\n    return 1;\n}")])
    startup_body = startup
    for before, after in startup_replacements:
        if before not in startup_body: raise ValueError("Player startup source drift: " + before)
        startup_body = startup_body.replace(before, after)
    restored = startup_body
    for before, after in reversed(startup_replacements):
        if after not in restored: raise ValueError("Player startup inverse drift: " + after)
        restored = restored.replace(after, before)
    if restored != startup: raise ValueError("Complete player startup inverse differs from source")
    if "sys->" in startup_body or "plp" in startup_body:
        raise ValueError("Complete player startup retains an unbound source global")
    startup_row = {"function":"bhInitPlayer", "symbol":"source_bhInitPlayer",
        "source_function":"bhInitPlayer", "source_file":"player.c", "complete":True,
        "source_sha256":hashlib.sha256(startup.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(startup_body.encode()).hexdigest(),
        "replacements":startup_replacements,
        "scope":"complete original function with native work size and checked allocation/service refs; no omitted source statement"}
    (out/"player_startup.inc").write_text(notice+startup_body+"\n", encoding="utf-8")
    (out/"player_startup.patch").write_text("".join(difflib.unified_diff(
        startup.splitlines(True), startup_body.splitlines(True),
        fromfile="player.c:bhInitPlayer", tofile="player_startup.inc:source_bhInitPlayer")), encoding="utf-8")
    (out/"player_startup.json").write_text(json.dumps({"upstream":PIN, "functions":[startup_row],
        "source_function_sha256":hashlib.sha256(startup.encode()).hexdigest(),
        "owner":"actual graph source.player; live SYS workspace/checkpoint/save refs; host HP/status/right weapon are derived views",
        "exclusions":"full mode0/FinishRoom scheduling, cross-room player lifetime and remaining native field/hair controllers remain open; no initialization-body omissions",
        "abi":{"ps2_BH_PWORK_bytes":0x580, "native_BH_PWORK_bytes":0x790,
            "clear":"source sizeof(BH_PWORK) clears the native actual work, not a PS2 byte overlay",
            "saved_weapon":"source char to native int promotion retained; host view narrows only after checked production admission"},
        "allocation_boundary":"all11 source-order requests publish immediately to live SYS refs; checked native callback failure retains original clear/pointers/arena prefix"},indent=2)+"\n", encoding="utf-8")
    # Continuous/return binding borrows the same native session EXP0/head
    # and opaque EXP3 work. It is a subset of the complete startup body above.
    work_bind_start = startup.index("    plp->exp0 = sys->plexwp;")
    work_bind_old = startup[work_bind_start:startup.index("    sys->mempb =", work_bind_start)].rstrip()
    work_bind_replacements = [
        ("plp->exp0", "player->exp0"), ("sys->plexwp", "(unsigned char *)expansion"),
        ("plp->exp1", "player->exp1"), ("sys->plhdwp", "head"),
        ("plp->exp3", "player->exp3"), ("sys->pletcp", "etc")]
    work_bind_new = work_bind_old
    for before, after in work_bind_replacements:
        if work_bind_new.count(before) != 1: raise ValueError("Player work binding source drift: " + before)
        work_bind_new = work_bind_new.replace(before, after)
    work_bind_prefix = "static void source_player_work_bind(BH_PWORK *player, EXP_WORK *expansion, unsigned char *head, unsigned char *etc)\n{\n"
    work_bind_suffix = "\n}"
    work_bind_body = work_bind_prefix + work_bind_new + work_bind_suffix
    (out/"player_work_bind.inc").write_text(notice + work_bind_body + "\n", encoding="utf-8")
    (out/"player_work_bind.patch").write_text("".join(difflib.unified_diff(
        work_bind_old.splitlines(True), work_bind_body.splitlines(True),
        fromfile="player.c:bhInitPlayer.exp0-exp1-exp3-binding", tofile="player_work_bind.inc:source_player_work_bind")), encoding="utf-8")
    (out/"player_work_bind.json").write_text(json.dumps({"upstream":PIN,
        "source_function_sha256":hashlib.sha256(startup.encode()).hexdigest(),
        "functions":[{"function":"bhInitPlayer.exp0-exp1-exp3-binding", "symbol":"source_player_work_bind",
            "source_function":"bhInitPlayer", "source_file":"player.c", "complete":False,
            "source_sha256":hashlib.sha256(work_bind_old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(work_bind_body.encode()).hexdigest(),
            "replacements":work_bind_replacements, "wrapper_prefix":work_bind_prefix, "wrapper_suffix":work_bind_suffix,
            "source_start_offset":work_bind_start, "source_end_offset":work_bind_start + len(work_bind_old),
            "source_first_line_in_function":startup[:work_bind_start].count("\n") + 1,
            "source_statements":["plp->exp0 = sys->plexwp;", "plp->exp1 = sys->plhdwp;", "plp->exp3 = sys->pletcp;"],
            "scope":"three contiguous original assignments; subset of complete bhInitPlayer, no additional function registration"}],
        "owner":"native session SYS.plexwp, SYS.plhdwp and opaque SYS.pletcp borrowed directly; source and explicit native field adapters share the same EXP0/head bytes",
        "exclusions":"BH_PWORK memset, source startup timing and full bhInitPlayer remain outside this binding slice; native action/collision field projections remain explicit writers; EXP3 is opaque work, not a HAIR_WORK overlay or migrated hair controller",
        "abi":"EXP_WORK has 31 checked 32-bit scalar fields with asserted offsets/types/0x7c extent/alignment4; exp0 borrows native session work after extent/alignment/identity admission; exp1 borrows the same session head; exp3 borrows opaque native32768-byte SYS.pletcp, never disk/raw32 pointer storage or an independent copy"}, indent=2) + "\n", encoding="utf-8")
    # Complete original auxiliary-track selector. Byte offsets replace raw
    # pointer arithmetic; checked headers preserve each original read/advance.
    trans_old = extract(player_source, "bhGetTransZ")
    trans_replacements = [
        ("void* bhGetTransZ(int mtn_no)", "static int source_bhGetTransZ(const RecvxPlayerResource *resource, int mtn_no, RecvxPlayerTransZView *output)"),
        ("unsigned char* datp, *retp;", "size_t datp, retp = (SIZE_MAX);"),
        ("unsigned int sz;", "unsigned int sz = 0;"),
        ("datp = sys->plzmtp;", "datp = 0;"),
        ("sz = *(unsigned int*)datp;", "if (datp > resource->auxiliary_bytes || resource->auxiliary_bytes - datp < 4u) return RECVX_ROOM_TRUNCATED;\n        sz = word(resource->data + resource->auxiliary_offset + datp);"),
        ("sz == -1", "sz == UINT32_MAX"),
        ("retp = NULL;", "retp = SIZE_MAX;"),
        ("datp = &datp[sz];", "if ((sz & 3u) || sz > resource->auxiliary_bytes - datp) return RECVX_ROOM_TRUNCATED;\n        datp += sz;"),
        ("return retp;", "if (retp == SIZE_MAX) return RECVX_ROOM_REQUIRED;\n    output->data = resource->data + resource->auxiliary_offset + retp;\n    output->size = sz;\n    return RECVX_ROOM_OK;")]
    trans_new = trans_old
    for before, after in trans_replacements:
        if trans_new.count(before) != 1: raise ValueError("TransZ source operand drift: " + before)
        trans_new = trans_new.replace(before, after, 1)
    trans_inverse = trans_new
    for before, after in reversed(trans_replacements):
        trans_inverse = trans_inverse.replace(after, before, 1)
    if trans_inverse != trans_old: raise ValueError("TransZ complete-body inverse drift")
    (out/"player_trans_z.inc").write_text(notice+trans_new+"\n",encoding="utf-8")
    (out/"player_trans_z.patch").write_text("".join(difflib.unified_diff(
        trans_old.splitlines(True),trans_new.splitlines(True),fromfile="player.c:bhGetTransZ",
        tofile="player_trans_z.inc:source_bhGetTransZ")),encoding="utf-8")
    (out/"player_trans_z.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhGetTransZ","source_file":"player.c","complete":True,
        "source_sha256":hashlib.sha256(trans_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(trans_new.encode()).hexdigest(),
        "generated_symbol":"source_bhGetTransZ","replacements":trans_replacements,
        "inverse_matches_source":True,
        "owner":"immutable installed player auxiliary bytes; call-local checked track view",
        "boundary":"bounded nonnegative track before source; checked header/payload at original access; absent remains required, output untouched"}]},indent=2)+"\n",encoding="utf-8")
    # Original dimensions are a shared table, not one function per row.
    dimensions = re.search(r"const float PlyInfo\[4\]\[2\]\s*=\s*\{.*?\};", player_source, re.S)
    if dimensions is None: raise ValueError("Player dimensions table missing")
    dimensions_old = dimensions[0]
    dimensions_new = dimensions_old.replace("const float PlyInfo", "static const float source_player_dimensions")
    (out/"player_dimensions.inc").write_text(notice+dimensions_new+"\n", encoding="utf-8")
    (out/"player_dimensions.patch").write_text("".join(difflib.unified_diff(
        dimensions_old.splitlines(True), dimensions_new.splitlines(True),
        fromfile="player.c:PlyInfo", tofile="player_dimensions.inc:source_player_dimensions")), encoding="utf-8")
    (out/"player_dimensions.json").write_text(json.dumps({"upstream":PIN,
        "source_file":"player.c", "table":"PlyInfo[4][2]", "source_sha256":hashlib.sha256(dimensions_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(dimensions_new.encode()).hexdigest(),
        "replacement":["const float PlyInfo", "static const float source_player_dimensions"],
        "owner":"immutable original four-character dimensions; SYS ply_id selects derived actor/collision views",
        "scope":"source data table; no new complete or partial function identity"},indent=2)+"\n",encoding="utf-8")
    flip = re.search(r"const char PlyFlip\[23\]\s*=\s*\{.*?\};", player_source, re.S)
    if flip is None: raise ValueError("Player motion remap table missing")
    flip_old=flip[0]
    flip_new=flip_old.replace("const char PlyFlip", "static const signed char source_player_flip")
    (out/"player_motion_remap.inc").write_text(notice+flip_new+"\n",encoding="utf-8")
    (out/"player_motion_remap.patch").write_text("".join(difflib.unified_diff(
        flip_old.splitlines(True),flip_new.splitlines(True),fromfile="player.c:PlyFlip",
        tofile="player_motion_remap.inc:source_player_flip")),encoding="utf-8")
    (out/"player_motion_remap.json").write_text(json.dumps({"upstream":PIN,"table":"PlyFlip[23]",
        "source_sha256":hashlib.sha256(flip_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(flip_new.encode()).hexdigest(),
        "replacement":["const char PlyFlip","static const signed char source_player_flip"],
        "scope":"immutable source data; single definition in player_control.c; sentinel -1 explicit"},indent=2)+"\n",encoding="utf-8")
    # Complete source allocation at FinishRoom; the real room allocator advances
    # by the native PP_WORK extent and zeroes before the source publishes exp2.
    pouch_old = extract(source("src/ps2/veronica/prog/playpch.c"), "PlyPchInit")
    pouch_replacements = [
        ("void PlyPchInit(BH_PWORK* ewP)", "static void source_PlyPchInit(RecvxActorGraphRoomOwner *owner, RecvxRoomActorAllocator allocate)"),
        ("ewP->exp2", "owner->source.player.exp2"),
        ("bhGetFreeMemory(1712, 32)", "room_player_pouch_memory(owner, allocate, 1712, 32)")]
    pouch_new = pouch_old
    for before, after in pouch_replacements:
        if pouch_new.count(before) != 1: raise ValueError("PlyPchInit source drift: " + before)
        pouch_new = pouch_new.replace(before, after)
    (out/"room_player_pouch.inc").write_text(notice+pouch_new+"\n", encoding="utf-8")
    (out/"room_player_pouch.patch").write_text("".join(difflib.unified_diff(
        pouch_old.splitlines(True), pouch_new.splitlines(True),
        fromfile="playpch.c:PlyPchInit", tofile="room_player_pouch.inc:source_PlyPchInit")), encoding="utf-8")
    (out/"room_player_pouch.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"PlyPchInit","source_file":"playpch.c","complete":True,
        "source_sha256":hashlib.sha256(pouch_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(pouch_new.encode()).hexdigest(),
        "replacements":pouch_replacements,"generated_symbol":"source_PlyPchInit",
        "owner":"actual room arena source.player_pouch_owner; checked1712/32 maps to sizeof(PP_WORK), allocate/zero then publish exp2",
        "scope":"complete source body; native allocation service, not PS2 layout or complete player initializer"}]},indent=2)+"\n",encoding="utf-8")
    # Complete original bank callers; checked disk-offset services replace only
    # raw reads/relocation. The same original slot loop serves atomic callers.
    bank_bodies, bank_rows, bank_patches = [], [], []
    bank_loop_replacements = [
        ("(sz = *(unsigned int*)datp) != -1",
         "(sz = room_motion_read_size(stream, bank, datp)) != UINT32_MAX"),
        ("mtnp++, mno++", "mtnp++, mno++, ++bank->slot_count"),
        ("bhMnbBinRealize(datp, mtnp);",
         "if (room_motion_realize_slot(stream, bank, datp, sz, mtnp)) return stream->failure;"),
        ("datp = &datp[sz];", "datp += sz;")]
    for name in ["bhSetEneMtn", "bhSetRoomMtn"]:
        old = extract(room_source, name)
        if name == "bhSetEneMtn":
            signature = ("static int source_bhSetEneMtn(RecvxRoomMotionStream *stream, "
                "RecvxRoomRuntimeView *runtime, RecvxRoomActorState *actor, unsigned id, "
                "size_t datp, RecvxRoomMotionBankAllocator allocate, void *context)")
        else:
            signature = ("static int source_bhSetRoomMtn(RecvxRoomMotionStream *stream, "
                "RecvxRoomRuntimeView *runtime, size_t datp, "
                "RecvxRoomMotionBankAllocator allocate, void *context)")
        replacements = [
            (old[:old.index("\n{")], signature),
            (old[old.index("    MN_WORK* mtnp;"):old.index("    memp =")],
             "    RecvxRoomMotionWork* mtnp;\n    RecvxRoomMotionBank *bank;\n    uint32_t sz;\n    unsigned mno;\n\n"),
            ("    memp = (unsigned int*)&sys->memp;\n    \n    *memp = (*memp + 7) & ~0x7;",
             "    /* Native allocator advances the actual arena with checked alignment. */"),
            ("sys->memp += sizeof(MN_WORK) * 512;",
             "/* Allocation above already advanced the arena by the native bank extent. */")]
        if name == "bhSetEneMtn":
            replacements += [
                ("ep->mnwPb", "actor->previous_motion_bank"),
                ("ep->mnwP", "actor->motion_bank"),
                ("actor->motion_bank = (MN_WORK*)sys->memp;",
                 'actor->motion_bank = bank = allocate(context);\n    if (!bank) return fail(stream->error, stream->error_size, "motion bank arena allocation required", RECVX_ROOM_REQUIRED);'),
                ("mtnp = actor->motion_bank;", "mtnp = bank->slots;"),
                ("npSetMemory((unsigned char*)actor->motion_bank, sizeof(MN_WORK) * 512, 0);",
                 "memset(bank, 0, sizeof(*bank));"),
                ("sys->emtp[id] = actor->motion_bank;", "runtime->motion.enemy_id_cache[id] = bank;")]
        else:
            replacements += [
                ("sys->rmthp = (MN_WORK*)sys->memp;",
                 'runtime->motion.room_bank = bank = allocate(context);\n    if (!bank) return fail(stream->error, stream->error_size, "motion bank arena allocation required", RECVX_ROOM_REQUIRED);'),
                ("mtnp = sys->rmthp;", "mtnp = bank->slots;"),
                ("npSetMemory((unsigned char*)sys->rmthp, sizeof(MN_WORK) * 512, 0);",
                 "memset(bank, 0, sizeof(*bank));")]
        replacements += bank_loop_replacements
        replacements += [("\n}", "\n    (void)mno; /* Original iteration number has no host consumer. */\n    return stream->failure;\n}")]
        new = old
        for before, after in replacements:
            if new.count(before) != (5 if before == "ep->mnwP" else 1): raise ValueError("Complete motion bank source drift: " + name + " / " + before)
            new = new.replace(before, after)
        bank_bodies.append(new)
        bank_rows.append({"function":name, "source_file":"room.c", "complete":True,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
            "generated_symbol":"source_"+name, "replacements":replacements,
            "replacement_counts":[5 if before == "ep->mnwP" else 1 for before, after in replacements],
            "owner":"real actor current/previous/cache or room bank; allocator advances shared room arena",
            "scope":"complete original allocation/publication and size/sentinel/zero-slot realization loop; checked native disk-offset services",
            "boundary":"MNB raw32 relocation remains partial below this complete caller; source accepted prefixes retained"})
        bank_patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="room.c:"+name,tofile="room_motion_bank.inc:source_"+name))
    room_bank = extract(room_source, "bhSetRoomMtn")
    old = room_bank[room_bank.index("    for (mno"):room_bank.rfind("}")].rstrip()
    new = old
    for before, after in bank_loop_replacements:
        if new.count(before) != 1: raise ValueError("Shared motion bank loop source drift: " + before)
        new = new.replace(before, after)
    prefix = ("static int source_bhSetRoomMtnSlots(RecvxRoomMotionStream *stream, "
        "RecvxRoomMotionBank *bank, size_t datp)\n{\n    RecvxRoomMotionWork *mtnp = bank->slots;\n"
        "    unsigned mno;\n    uint32_t sz;\n")
    suffix = "\n    (void)mno;\n    return stream->failure;\n}"
    body = prefix + new + suffix
    bank_bodies.append(body)
    bank_rows.append({"function":"bhSetRoomMtn.slot-loop", "source_file":"room.c", "complete":False,
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_slice_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "generated_symbol":"source_bhSetRoomMtnSlots", "replacements":bank_loop_replacements,
        "wrapper_prefix":prefix, "wrapper_suffix":suffix,
        "scope":"same original slot loop for independent/atomic parse; subset of complete bhSetRoomMtn, no extra registration"})
    bank_patches.extend(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="room.c:bhSetRoomMtn.slot-loop",tofile="room_motion_bank.inc:source_bhSetRoomMtnSlots"))
    (out/"room_motion_bank.inc").write_text(notice+"\n\n".join(bank_bodies)+"\n",encoding="utf-8")
    (out/"room_motion_bank.json").write_text(json.dumps({"upstream":PIN,"functions":bank_rows},indent=2)+"\n",encoding="utf-8")
    (out/"room_motion_bank.patch").write_text("".join(bank_patches),encoding="utf-8")
    a=finish.index("    for (i = 0; i < 128; i++)")
    old=finish[a:finish.index("    pwp = ene;", finish.index("    sys->lspp = NULL;", a))].rstrip()
    dead_flags=old[old.index("    sys->en_flg[3]"):old.index("    for (i = 0; i < rom->ene_n;")].rstrip()
    replacements=[
        ("sys->emtp","room_runtime.motion.enemy_id_cache"),
        ("mtnhed = (unsigned int*)&sys->rdtp[rh->hed02];","mtnhed = offsets;"),
        ("pwp = ene;","/* Actual actor pointers were admitted by record before source writes. */"),
        (dead_flags,"    /* en_flg has no production consumer in the pinned source; not imported. */"),
        ("i < rom->ene_n; i++, pwp++","i < (int)room_runtime.enemy_count; i++"),
        ("bhStFlg(sys->en_flg, pwp->id);","/* Unconsumed en_flg bookkeeping excluded, not a host gameplay owner. */"),
        ("pwp->mnwPb","actors[i]->previous_motion_bank"),("pwp->mnwP","actors[i]->motion_bank"),
        ("pwp->id","actors[i]->id"),
        ("bhSetEneMtn(&sys->rdtp[*mtnhed++], pwp, actors[i]->id);",
         "if (!monitor_finish_motion_set(actors[i], (unsigned)actors[i]->id, *mtnhed++)) return 0;"),
        ("sys->memp = (unsigned char*)(((int)sys->memp + 7) & ~0x7);",
         "/* Native allocator advances the shared arena with checked alignment. */"),
        ("actors[i]->motion_bank = (MN_WORK*)sys->memp;",
         "actors[i]->motion_bank = bank = monitor_finish_motion_allocate();\n                if (!bank) return 0;"),
        ("sys->memp += 12288;","/* Native allocation already advanced the arena. */"),
        ("npSetMemory((unsigned char*)actors[i]->motion_bank, 12288, 0);",
         "memset(bank, 0, sizeof(*bank));"),
        ("bhSetRoomMtn(&sys->rdtp[*mtnhed++]);","if (!monitor_finish_motion_set(NULL, 0, *mtnhed++)) return 0;"),
        ("sys->memp = (unsigned char*)(((int)sys->memp + 0x7) & ~0x7);",
         "/* Native room-bank allocator advances the shared arena with checked alignment. */"),
        ("sys->rmthp = (MN_WORK*)sys->memp;",
         "room_runtime.motion.room_bank = monitor_finish_motion_allocate();\n        if (!room_runtime.motion.room_bank) return 0;"),
        ("npSetMemory((unsigned char*)sys->rmthp, 12288, 0);",
         "memset(room_runtime.motion.room_bank, 0, sizeof(*room_runtime.motion.room_bank));"),
        ("sys->mspp = &sys->rdtp[*mtnhed++];",
         "if (!monitor_finish_stream_publish(&room_runtime.motion.msp_offset, *mtnhed++)) return 0;"),
        ("sys->mspp = NULL;", "room_runtime.motion.msp_offset = 0u;"),
        ("sys->lspp = &sys->rdtp[*mtnhed++];",
         "if (!monitor_finish_stream_publish(&room_runtime.motion.lsp_offset, *mtnhed++)) return 0;"),
        ("sys->lspp = NULL;", "room_runtime.motion.lsp_offset = 0u;")]
    replacements.append(("room_runtime.motion.enemy_id_cache[actors[i]->id] = actors[i]->motion_bank;",
        "room_runtime.motion.enemy_id_cache[actors[i]->id] = bank;"))
    # Publish the per-record derived view after the source current/previous work
    # has accepted it. Earlier actors retain their bank when the ID cache changes.
    end="            mtnhed++;\n        }\n    }"
    assert old.count(end)==1
    replacements.append((end,"            mtnhed++;\n        }\n        room_runtime.motion.enemy_banks[i] = room_runtime.motion.enemy_id_cache[actors[i]->id];\n    }"))
    prefix=("static int source_bhFinishRoomMotion(void)\n{\n    int i;\n    RecvxRoomMotionBank *bank;\n    uint32_t offsets[RECVX_ROOM_RUNTIME_MAX_ENEMIES + 3u], *mtnhed;\n"
        "    RecvxRoomActorState *actors[RECVX_ROOM_RUNTIME_MAX_ENEMIES];\n"
        "    if (!monitor_finish_motion_admit(offsets, actors)) return 0;\n")
    motion_slice("bhFinishRoom.motion-control",old,replacements,prefix,"\n    room_runtime.motion.streams_pending = 0;\n    return 1;\n}")
    (out/"room_finish_motion.inc").write_text(notice+"\n\n".join(motion_bodies)+"\n",encoding="utf-8")
    (out/"room_finish_motion.patch").write_text("".join(motion_patches),encoding="utf-8")
    (out/"room_finish_motion.json").write_text(json.dumps({"upstream":PIN,"functions":motion_rows,
        "excluded":"unconsumed en_flg bookkeeping and later FinishRoom model/light/effect/player stages; existing partial FinishRoom identity, no new function registration"},indent=2)+"\n",encoding="utf-8")

    a = finish.index("    sys->gm_flg &= ~(0x8 | 0x1);")
    old = finish[a:finish.index("    if ((sys->cb_flg & 0x800000))", a)].rstrip()
    replacements = [("~(0x8 | 0x1)", "~(0x8u | 0x1u)"),
        ("~(0x8 | 0x4 | 0x2 | 0x1)", "~(0x8u | 0x4u | 0x2u | 0x1u)"),
        ("bhResetAtariAttr();", "if (!monitor_finish_collision_bind()) return 0;")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("FinishRoom collision order source drift: " + before)
        new = new.replace(before, after)
    prefix = "static int source_bhFinishRoomCollision(void)\n{\n"
    suffix = "\n    return 1;\n}"
    body = prefix + new + suffix
    (out / "event_init.inc").write_text(notice + init_body + "\n\n" + body + "\n", encoding="utf-8")
    (out / "event_init.patch").write_text(init_patch + "".join(difflib.unified_diff(old.splitlines(True),body.splitlines(True),
        fromfile="room.c:bhFinishRoom.collision-prefix", tofile="event_init.inc:source_bhFinishRoomCollision")), encoding="utf-8")
    evidence.append({"function":"bhFinishRoom.collision-prefix", "source_file":"room.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_slice_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "replacements":replacements, "wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "source_scope":"three contiguous source statements only; complete FinishRoom remains partial",
        "owner":"live SYS gm_flg/pad_on before generation-bound room collision import/reset; successful retry reuses same mutable records"})
    # Both accepted entry paths execute this common source tail at their own
    # existing completion point; no second SYS publication controller remains.
    a = finish.rindex("    sys->sp_flg = 0xFFFFFFFF;")
    old = finish[a:finish.rfind("}")].rstrip()
    replacements = [("0xFFFFFFFF", "0xFFFFFFFFu"), ("0x800;", "0x800u;"), ("0x180;", "0x180u;"),
        ("sys->pos_nob = sys->pos_no;", "sys->pos_nob = (char)sys->pos_no;")]
    new = old
    for before, after in replacements:
        if new.count(before) != 1: raise ValueError("FinishRoom common tail source drift: " + before)
        new = new.replace(before, after)
    prefix = "static void source_bhFinishRoomCommonTail(void)\n{\n"
    suffix = "\n}"
    body = prefix + new + suffix
    restored = new
    for before, after in reversed(replacements):
        restored = restored.replace(after, before)
    if restored != old: raise ValueError("FinishRoom common tail inverse differs")
    with (out / "event_init.inc").open("a", encoding="utf-8") as stream:
        stream.write("\n" + body + "\n")
    with (out / "event_init.patch").open("a", encoding="utf-8") as stream:
        stream.write("".join(difflib.unified_diff(old.splitlines(True), body.splitlines(True),
            fromfile="room.c:bhFinishRoom.common-tail", tofile="event_init.inc:source_bhFinishRoomCommonTail")))
    evidence.append({"function":"bhFinishRoom.common-tail", "source_function":"bhFinishRoom", "source_file":"room.c",
        "complete":False, "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "replacements":replacements, "wrapper_prefix":prefix, "wrapper_suffix":suffix,
        "source_scope":"seven final SYS writes only; same existing partial bhFinishRoom identity",
        "owner":"live SYS shared by initial/saved/room-change callers; per-caller acceptance receipt follows source writes"})
    # FinishRoom collision initialization consumes decoded mutable records.
    old = extract(source("src/ps2/veronica/prog/hitchk.c"), "bhResetAtariAttr")
    replacements = [
        ("void bhResetAtariAttr()", "static void source_bhResetAtariAttr(RecvxRoomCollisionView *room, RecvxRoomCollisionView *dynamic)"),
        ("ATR_WORK", "RecvxRoomCollisionRecord"),
    ]
    for group, fields in enumerate((("wal_n","walp","mwal_n","mwalp"),
                                    ("etc_n","etcp","metc_n","metcp"),
                                    ("flr_n","flrp","mflr_n","mflrp"))):
        count, records, extra_count, extra_records = fields
        replacements.extend([("rom->"+count, "(int)room->counts["+str(group)+"]"),
            ("rom->"+records, "room->records["+str(group)+"]"),
            ("sys->"+extra_count, "(int)dynamic->counts["+str(group)+"]"),
            ("sys->"+extra_records, "dynamic->records["+str(group)+"]")])
    replacements.extend([("*(int*)&hp->attr = (unsigned short)hp->attr;", "hp->attr = (uint16_t)hp->attr;"),
        ("hp->attr", "hp->attributes"), ("hp->flg", "hp->flags"),
        ("hp->w", "hp->extent[0]"), ("hp->d", "hp->extent[2]")])
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("Collision reset source drift: "+before)
        # Do not remap the already expanded attributes identifier twice.
        if before == "hp->attr": new = re.sub(r"hp->attr\b", after, new)
        else: new = new.replace(before, after)
    (out / "room_collision_reset.inc").write_text(notice+new+"\n",encoding="utf-8")
    (out / "room_collision_reset.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="hitchk.c:bhResetAtariAttr",tofile="room_collision_reset.inc:source_bhResetAtariAttr")),encoding="utf-8")
    evidence.append({"function":"bhResetAtariAttr", "source_file":"hitchk.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "replacements":replacements,"source_scope":"complete body; decoded room/dynamic views are explicit borrowed parameters",
        "owner":"caller-owned mutable collision records; source walls/misc/floors and static-then-dynamic order retained"})
    # Event retirement follows YT, RY, YG group order over the shared slot owner.
    clear_bodies, clear_patches = [], []
    for filename, name in (("effect.c", "bhClrEff_YT"), ("effsub3.c", "bhClrEff_RY"),
                           ("effsub2.c", "bhClrEff_YG"), ("effect.c", "bhClearEventEffect")):
        old = extract(source("src/ps2/veronica/prog/" + filename), name)
        replacements = [("void " + name + "()", "static int source_" + name + "(RecvxActorSourceState *s, RecvxEffectInstancePool *pool, const RecvxEffectClearServices *services)")]
        if name != "bhClearEventEffect":
            variable = "oP" if name == "bhClrEff_RY" else "opp"
            replacements += [("O_WRK* " + variable + ";", "RecvxEffectClearView view;\n    RecvxEffectClearView* " + variable + " = &view;"),
                (variable + " = eff;", "/* Each index resolves its authoritative source or native owner. */"),
                ("i++, " + variable + "++", "i++"),
                ("        if ((" + variable + "->flg & 0x1))", "        if (effect_clear_view(s, pool, (unsigned)i, &view)) return -2;\n        if (((*" + variable + "->flags) & 0x1))"),
                (variable + "->flg = 0;", "(*" + variable + "->flags) = 0;")]
            if "if (" + variable + "->exp0 != NULL)" in old:
                replacements.append(("if (" + variable + "->exp0 != NULL)",
                    "if (!" + variable + "->source_owned || " + variable + "->exp0 != NULL)"))
            for field, kind in (("exp0", 0), ("exp1", 1)):
                for scalar in ("int", "unsigned int"):
                    needle = "*(" + scalar + "*)" + variable + "->" + field + " = 0;"
                    if needle in old:
                        replacements.append((needle, "if (effect_clear_expansion(s, pool, services, " + variable + ", " + str(kind) + ")) return -2;"))
        else:
            for child in ("bhClrEff_YT", "bhClrEff_RY", "bhClrEff_YG"):
                replacements.append((child + "();", "if (source_" + child + "(s, pool, services)) return -2;"))
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("Event effect clear drift: " + before)
            new = new.replace(before, after)
        new = new[:new.rfind('}')] + "    return 0;\n}"
        clear_bodies.append(new)
        clear_patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile=filename+":"+name,tofile="event_effect_clear.inc:"+name))
        evidence.append({"function":name,"source_file":filename,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
            "replacements":replacements,"return_suffix":"checked service result; original writes/order retained",
            "source_scope":"complete control body over per-slot authoritative owner; expansion writes dispatch to checked live source or external owner"})
    (out / "event_effect_clear.patch").write_text("".join(clear_patches), encoding="utf-8")
    (out / "event_effect_clear.inc").write_text(notice + "\n\n".join(clear_bodies) + "\n", encoding="utf-8")
    (out / "event_room_case.json").write_text(json.dumps({"upstream": PIN, "functions": evidence,
        "state": "borrow SYS.rcase byte; source RoomSoundCaseNo has a single sound-service owner",
        "lifecycle": "SetRoomSoundCaseNo persists across rooms; GetRoomSoundCaseNo consumes once at bank request"}, indent=2) + "\n")

    # Complete source request bodies over the existing typed face owner.
    request_rows, request_patches, request_bodies = [], [], []
    for name, is_mask in (("bhSetMask", True), ("bhSetLip", False)):
        old = extract(source("src/ps2/veronica/prog/face.c"), name)
        kind = "MASK_WORK" if is_mask else "LIP_WORK"
        variable = "fm" if is_mask else "lip"
        number = "msk_no" if is_mask else "mls_no"
        offset = "msp_offset" if is_mask else "lsp_offset"
        field = "pending_expression" if is_mask else "lip_data"
        size_field = "pending_expression_size" if is_mask else "lip_size"
        index = "266" if is_mask else "268"
        args = "RecvxRoomMaskControl *control, const RecvxRoomRuntimeView *room, uint8_t " + number
        if is_mask: args += ", uint32_t frm_no"
        replacements = [
            (old[:old.index("\n{")], "static int source_" + name + "(" + args + ")"),
            (kind + "* " + variable + ";", "RecvxRoomMaskControl* " + variable + ";"),
            ("unsigned char* datp;", "const unsigned char* datp;\n    size_t remaining;\n    int admission;"),
            (variable + " = (" + kind + "*)pp->exp" + ("1" if is_mask else "2") + ";", variable + " = control;"),
            ("datp = sys->" + ("mspp" if is_mask else "lspp") + ";",
             "admission = room_mask_request_data(room, room->motion." + offset + ", &datp, &remaining);\n    if (admission) return -admission;"),
            ("sz = *(unsigned int*)datp;", "if (remaining < 4u) return -2;\n        sz = u32(datp);"),
            ("sz == -1", "sz == UINT32_MAX"),
            ("datp += 4;", "datp += 4;\n        remaining -= 4u;"),
            ("((int*)pp->exp0)[" + index + "] = (int)datp;",
             "if (sz > remaining) return -2;\n        control->" + field + " = datp;\n        control->" + size_field + " = sz;"),
            ("datp = &datp[sz];", "datp = &datp[sz];\n        remaining -= sz;")]
        if is_mask:
            replacements += [("((int*)pp->exp0)[5] = frm_no;", "control->requested_frame = frm_no;"),
                ("((int*)pp->exp0)[2] = msk_no;", "control->mask_number = msk_no;"),
                ("((int*)pp->exp0)[0] |= 0x8;", "control->flags |= 0x8u;")]
        else:
            replacements += [("((int*)pp->exp0)[3] = mls_no;", "control->lip_number = mls_no;")]
        new = old
        for before, after in replacements:
            if new.count(before) != 1: raise ValueError("MASK request source drift: " + before)
            new = new.replace(before, after)
        request_bodies.append(new)
        request_rows.append({"function": name, "source_file": "face.c",
            "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
            "replacements": replacements,
            "scope": "complete source control body; typed native pointers, checked RDT extent; negative host admission results added",
            "owner": "existing RecvxRoomMaskControl, no copied controller; accepted prefix writes retained"})
        request_patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="face.c:" + name, tofile="room_mask_request.inc:source_" + name))
    (out / "room_mask_request.inc").write_text(notice + "\n\n".join(request_bodies) + "\n", encoding="utf-8")
    (out / "room_mask_request.json").write_text(json.dumps({"upstream": PIN, "functions": request_rows,
        "host_boundary": "required/malformed return -1/-2; source absent/terminator return 0, selected return 1"}, indent=2) + "\n", encoding="utf-8")
    (out / "room_mask_request.patch").write_text("".join(request_patches), encoding="utf-8")

    # Source Event MASK control callers retain complete operand/cursor order.
    control_rows, control_patches, control_bodies = [], [], []
    for name in ("bhMaskStart", "bhLipStart", "bhFacePauseSet", "bhFaceReSet", "bhFaceRep"):
        old = extract(original, name)
        record = "v0" if name == "bhFaceRep" else "v1"
        declarations = re.search(r"[ \t]*ETTY_WORK\* enep;[^\n]*", old).group(0)
        replacements = [
            ("unsigned int " + name + "()", "static int source_" + name + "(RecvxEventRuntime *r, const unsigned char **cursor)"),
            ("BH_PWORK* pp;", "RecvxRoomMaskControl* pp;"),
            (declarations, "    int admission;"),
            ("bhScePtr", "(*cursor)"),
            ("enep = &rom->enep[" + record + "];", "admission = event_mask_control(r, (unsigned)" + record + ", &pp);"),
            ("pp = &ene[enep->wrk_no];", "if (admission) return admission;"),
            ("((int*)pp->exp0)[0]", "pp->flags")]
        if name in ("bhMaskStart", "bhLipStart"):
            replacements.append(("v0 = *(*cursor);", "v0 = *(*cursor);\n    (void)v0; /* Source's unused kind operand. */"))
        bit = {"bhMaskStart":"0x1", "bhLipStart":"0x4", "bhFacePauseSet":"0x10", "bhFaceReSet":"0x20", "bhFaceRep":"0x2"}[name]
        replacements += [("|= " + bit + ";", "|= " + bit + "u;")]
        if name != "bhFaceReSet": replacements += [("&= ~" + bit + ";", "&= ~" + bit + "u;")]
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("MASK Event source drift: " + before)
            new = new.replace(before, after)
        control_bodies.append(new)
        control_rows.append({"function":name,"source_file":"event.c",
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),"replacements":replacements,
            "scope":"complete Event body; source cursor reads and flag writes, checked record/pool/context admission",
            "owner":"existing actor mask_context->control; Enemy MASK service consumes same object"})
        control_patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="room_mask_controls.inc:source_"+name))
    (out/"room_mask_controls.inc").write_text(notice+"\n\n".join(control_bodies)+"\n",encoding="utf-8")
    (out/"room_mask_controls.json").write_text(json.dumps({"upstream":PIN,"functions":control_rows},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_controls.patch").write_text("".join(control_patches),encoding="utf-8")


    # Complete source MASK scheduler; lower-level sampling/deformation stay
    # checked host services, while accepted gameplay writes use the live owner.
    old = extract(source("src/ps2/veronica/prog/face.c"), "bhControlMask")
    replacements = [
        ("void bhControlMask(BH_PWORK* pp)", "static int source_bhControlMask(RecvxRoomFaceHierarchy *face, RecvxRoomMaskControl *control, uint32_t *entity_flags2, uint32_t game_flags, int last_loop, char *error, size_t error_size)"),
        ("MASK_WORK* fm;", "RecvxRoomMaskControl* fm;"),
        ("LIP_WORK* lip;", "RecvxRoomLipWork* lip;"),
        ("void* fbak;", "RecvxMaskFaceBorrow fbak;\n    int service_result;"),
        ("pp->mskp != NULL", "face->mask.data != NULL"),
        ("fm = (MASK_WORK*)pp->exp1;", "fm = control;"),
        ("lip = (LIP_WORK*)pp->exp2;", "lip = control->lip;"),
        ("((int*)pp->exp0)[272]++;", "if (control->idle_count == INT32_MAX) return mask_control_invalid(error, error_size, \"idle count overflow\");\n                control->idle_count++;"),
        ("if ((*(unsigned char*)((int*)pp->exp0)[266] == 0) || ((*(unsigned char*)((int*)pp->exp0)[266] & 0xFF) == pp->id))",
         "if (!control->pending_expression || control->pending_expression_size < 1u) return mask_control_invalid(error, error_size, \"pending expression missing\");\n                if ((control->pending_expression[0] == 0) || ((control->pending_expression[0] & 0xFF) == control->actor_id))"),
        ("fm->fnum = *(int*)(((int*)pp->exp0)[266] + 4);", "if (control->pending_expression_size < 8u) return mask_control_invalid(error, error_size, \"MSP header truncated\");\n                    fm->active_expression_count = u32(control->pending_expression + 4);"),
        ("fm->face = (PARAM_WORK*)(((int*)pp->exp0)[266] + 8);", "fm->active_expression = control->pending_expression + 8;\n                    fm->active_expression_size = control->pending_expression_size - 8u;"),
        ("fm->head->nFace = fm->fnum;", "face->mask.face_count = fm->active_expression_count;"),
        ("((int*)pp->exp0)[6] = ((int*)pp->exp0)[5];", "if (control->requested_frame > INT32_MAX) return mask_control_invalid(error, error_size, \"requested frame overflow\");\n                    control->frame = (int32_t)control->requested_frame;"),
        ("((int*)pp->exp0)[7] = fmCnkGetLastFrame(fm);", "if (mask_control_last_frame(fm, &control->last_frame, error, error_size)) return 2;"),
        ("lip->top = (unsigned char*)((int*)pp->exp0)[268];", "lip->lip_active = control->lip_data;\n                    lip->lip_active_size = control->lip_size;"),
        ("lip->ptr = lip->top;", "lip->lip_cursor = 0;"),
        ("lip->cnt", "lip->lip_count"),
        ("lip->time", "lip->lip_time"),
        ("lip->flag", "lip->lip_flags"),
        ("fmCnkSetCurrentFrame(fm, ((int*)pp->exp0)[6]);", "service_result = mask_control_sample(face, fm, error, error_size);\n            if (service_result) return service_result;"),
        ("fbak = fm->face;", "fbak = mask_control_face_borrow(fm);"),
        ("fm->face = (PARAM_WORK*)((int*)pp->exp0)[267];", "fm->active_expression = control->lip_face;\n                fm->active_expression_size = (size_t)control->original_face_count * 164u;"),
        ("fmSetLipSyncParam(fm, (PARAM_WORK*)((unsigned char*)fm->face + (((int*)pp->exp0)[4] * 984)), lip, 0x3FFF000);", "if (face_lip_tick(fm, error, error_size)) return 2;"),
        ("fm->face = fbak;", "mask_control_face_restore(fm, fbak);"),
        ("((int*)pp->exp0)[6]++;", "if (control->frame == INT32_MAX) return mask_control_invalid(error, error_size, \"frame overflow\");\n                control->frame++;"),
        ("fm->fnum = ((int*)pp->exp0)[8];", "fm->active_expression_count = control->original_face_count;"),
        ("fm->face = (PARAM_WORK*)((int*)pp->exp0)[265];", "fm->active_expression = control->original_face;\n                fm->active_expression_size = (size_t)control->original_face_count * 164u;"),
        ("((int*)pp->exp0)[267] = ((int*)pp->exp0)[265];", "control->lip_face = control->original_face;"),
        ("sys->loop_now == (sys->loop_ct - 1)", "last_loop"),
        ("fmCnkCalcFace(fm);", "if (mask_control_deform(face, fm, error, error_size)) return 2;"),
        ("pp->mlwP->objP", "RECVX_ROOM_FACE_POSE(face)"),
        ("].ang[", "].angles["),
        ("fm->toothsrc->ang", "RECVX_ROOM_FACE_POSE(face)[face->tooth_node].angles"),
        ("fm->tangorg->ang", "RECVX_ROOM_FACE_POSE(face)[face->tongue_node].angles"),
        ("fm->eyesrc[0]->ang", "RECVX_ROOM_FACE_POSE(face)[face->eye_nodes[0]].angles"),
        ("fm->eyesrc[1]->ang", "RECVX_ROOM_FACE_POSE(face)[face->eye_nodes[1]].angles"),
        ("pp->flg2", "(*entity_flags2)"),
        ("sys->gm_flg", "game_flags"),
        ("((unsigned int*)pp->exp0)[0]", "mask_control_flags(control)"),
        ("((int*)pp->exp0)[0]", "control->flags"),
        ("((int*)pp->exp0)[1]", "control->mode"),
        ("((int*)pp->exp0)[6]", "control->frame"),
        ("((int*)pp->exp0)[7]", "control->last_frame"),
        ("((int*)pp->exp0)[272]", "control->idle_count"),
        ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("MASK continuous source drift: " + before)
        new = new.replace(before, after)
    for literal in ("0x80", "0x200", "0x8", "0xFF", "0x4", "0x1", "0x10", "0x2", "0x20", "0x31"):
        if not re.search(r"\b" + literal + r"\b", new): raise ValueError("MASK literal source drift: " + literal)
        new = re.sub(r"\b" + literal + r"\b", literal + "u", new)
        replacements.append((literal, literal + "u"))
    row = {"function":"bhControlMask", "source_file":"face.c", "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(), "replacements":replacements,
        "scope":"complete original control body; checked host sampling/lip/deformation services, typed pointers and live accepted writes",
        "owner":"existing actor mask_context->control, current face view and actual source flags2; no temporary controller",
        "boundaries":"full bhInitMask remains partial; lower-level face services keep existing checked adaptation and atomic deformation"}
    (out/"room_mask_continuous.inc").write_text(notice+new+"\n",encoding="utf-8")
    (out/"room_mask_continuous.json").write_text(json.dumps({"upstream":PIN,"functions":[row]},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_continuous.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="face.c:bhControlMask",tofile="room_mask_continuous.inc:source_bhControlMask",n=100000)),encoding="utf-8")


    # Complete current-frame family. Disk keys stay immutable; the invocation
    # binding points straight at the caller's authoritative parameter fields.
    sample_bodies, sample_rows, sample_patches = [], [], []
    for name in ("fmCnkSetParam", "fmCnkSetInterParam", "fmCnkSetCurrentFrame"):
        old = extract(source("src/ps2/veronica/prog/face_bh.c"), name)
        if name == "fmCnkSetParam":
            replacements = [
                ("void fmCnkSetParam(MASK_WORK* fm, PARAM_WORK* param)",
                 "static void source_fmCnkSetParam(RecvxMaskSampleContext* fm, const unsigned char* param)"),
                ("njMemCopy(&fm->param, param, sizeof(PARAM_WORK));", "mask_sample_copy(fm, param);")]
        elif name == "fmCnkSetInterParam":
            replacements = [
                ("void fmCnkSetInterParam(MASK_WORK* fm, PARAM_WORK* p1, PARAM_WORK* p2, float t, float lv, unsigned int mask)",
                 "static int source_fmCnkSetInterParam(RecvxMaskSampleContext* fm, const unsigned char* p1, const unsigned char* p2, float t, float lv, unsigned int mask)"),
                ("p1->flag", "mask_sample_flag(p1)"),
                ("njSqrt(t)", "sqrtf(t)"),
                ("njCos((65536 / 2) * t)", "cosf((float)(int)(32768.0f * t) * 0.00009587379924f)"),
                ("(1 << i)", "(1u << i)")]
            for field, slot in [("muscle[i]", "i"), ("jawang", "32"), ("jawtrans", "33"),
                                ("eye.x", "34"), ("eye.y", "35"), ("eye.z", "36"),
                                ("tangx", "37"), ("tangy", "38"), ("tangz", "39")]:
                replacements += [("fm->param."+field, "fm->values["+slot+"]"),
                    ("p1->"+field, "mask_sample_value(fm, p1, "+("(unsigned)i" if slot == "i" else slot)+")"),
                    ("p2->"+field, "mask_sample_value(fm, p2, "+("(unsigned)i" if slot == "i" else slot)+")")]
            # Checked arithmetic refuses immediately after its source write;
            # earlier accepted parameters remain authoritative on failure.
            for slot in ["i", "32", "33", "34", "35", "36", "37", "38", "39"]:
                line = next(line.strip() for line in old.splitlines() if line.strip().startswith(
                    "fm->param." + ("muscle[i]" if slot == "i" else
                    {"32":"jawang", "33":"jawtrans", "34":"eye.x", "35":"eye.y", "36":"eye.z",
                     "37":"tangx", "38":"tangy", "39":"tangz"}[slot]) + " ="))
                for before, after in replacements:
                    line = line.replace(before, after)
                replacements.append((line, line + "\n" + ("            " if slot == "i" else "    ") +
                    "if (!isfinite(fm->values["+slot+"])) return RECVX_ROOM_BAD_MODEL;"))
            replacements.append(("\n}", "\n    return RECVX_ROOM_OK;\n}"))
        else:
            replacements = [
                ("void fmCnkSetCurrentFrame(MASK_WORK* fm, float frame)",
                 "static int source_fmCnkSetCurrentFrame(RecvxMaskSampleContext* fm, float frame)"),
                ("fm->face", "fm->keys"),
                ("fm->keys[i].frame", "(uint32_t)mask_sample_frame_at(fm, (unsigned)i)"),
                ("fm->keys[key + 1].frame", "mask_sample_frame_at(fm, key + 1u)"),
                ("fm->keys[key].frame", "mask_sample_frame_at(fm, key)"),
                ("&fm->keys[fm->fnum - 1]", "fm->keys + (size_t)(fm->count - 1u) * 164u"),
                ("&fm->keys[key + 1]", "fm->keys + (size_t)(key + 1u) * 164u"),
                ("&fm->keys[key]", "fm->keys + (size_t)key * 164u"),
                ("fm->fnum", "(int)fm->count"),
                ("key = i - 1;", "key = (unsigned int)(i - 1);"),
                ("1.0f, -1);", "1.0f, UINT32_MAX);"),
                ("fmCnkSetParam(", "source_fmCnkSetParam("),
                ("fmCnkSetInterParam(", "source_fmCnkSetInterParam("),
                ("        source_fmCnkSetInterParam(", "        return source_fmCnkSetInterParam("),
                ("\n}", "\n    return RECVX_ROOM_OK;\n}")]
        new = old
        for before, after in replacements:
            if before not in new: raise ValueError("MASK sample source drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(replacements):
            if after not in inverse: raise ValueError("MASK sample inverse drift: " + after)
            inverse = inverse.replace(after, before)
        if inverse != old: raise ValueError("MASK sample complete body inverse differs: " + name)
        sample_bodies.append(new)
        sample_rows.append({"function":name, "generated_symbol":"source_"+name,
            "source_file":"face_bh.c", "complete":True,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest(), "replacements":replacements,
            "inverse_matches_source":True,
            "scope":"complete original current-frame family body; checked immutable disk key access and host libm services",
            "owner":"invocation-local references into actual control parameters/frame/flag; public atomic API supplies its own staged output"})
        sample_patches.extend(difflib.unified_diff((old+"\n").splitlines(True),(new+"\n").splitlines(True),
            fromfile="face_bh.c:"+name,tofile="room_mask_sample.inc:source_"+name,n=100000))
    (out/"room_mask_sample.inc").write_text(notice+"\n\n".join(sample_bodies)+"\n",encoding="utf-8")
    (out/"room_mask_sample.json").write_text(json.dumps({"upstream":PIN,"functions":sample_rows},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_sample.patch").write_text("".join(sample_patches),encoding="utf-8")

    # bhInitMask state publication after prepared context/mode, before ko_num.
    # Allocation prefix follows below; context construction and ko_num stay open.
    original = extract(source("src/ps2/veronica/prog/face.c"), "bhInitMask")
    start = original.index("    ((int*)pp->exp0)[8] = fm->head->nFace;")
    end = original.index("    pp->ko_num = 0;", start)
    prefix_start = original.index("    for (i = 0, j = 0; i < 256; j += 4)")
    prefix_end = original.index("    fm = (MASK_WORK*)pp->exp1;", prefix_start)
    list_source = original[prefix_start:prefix_end].rstrip()
    fragments = [original[start:end].rstrip()]
    old = "\n\n".join(fragments)
    replacements = [
        ("((int*)pp->exp0)[8] = fm->head->nFace;", "control->original_face_count = face->mask.face_count;"),
        ("((int*)pp->exp0)[265] = (unsigned int)fm->face;", "control->original_face = face->mask.data + face->mask.parameters_offset;"),
        ("((int*)pp->exp0)[267] = (unsigned int)fm->face;", "control->lip_face = control->original_face;"),
        ("*(int*)(&pp->exp0[(*(int*)(pp->exp0 + 8)) * 4] + 36) = (int)fm->list;",
         "if (control->mask_number >= 256u) return -2;\n    control->lists[control->mask_number] = face->mask.data + face->mask.connections_offset;"),
        ("((LIP_WORK*)pp->exp2)->flag = 0;", "control->lip->lip_flags = 0;"),
        ("bhSetLip(pp, ((int*)pp->exp0)[3]);", "const int lip_result = source_bhSetLip(control, room, (uint8_t)control->lip_number);\n    if (lip_result < 0) return lip_result;")]
    replacements += [("pp->mlwP->owP["+str(i)+"].flg |= 0x4;", "RECVX_ROOM_FACE_WORK(face)["+str(i)+"].flags |= 0x4u;") for i in range(6,15)]
    replacements += [("((int*)pp->exp0)["+str(i)+"]", "control->"+field) for i,field in
        [(3,"lip_number"),(0,"flags"),(4,"lip_base"),(6,"frame"),(7,"last_frame"),(1,"mode"),(272,"idle_count")]]
    new = old
    for before, after in replacements:
        if before not in new: raise ValueError("MASK init state source drift: " + before)
        new = new.replace(before,after)
    prefix = "static int source_bhInitMaskState(RecvxRoomFaceHierarchy *face, const RecvxRoomRuntimeView *room)\n{\n    RecvxRoomMaskControl *control = face->control;\n"
    suffix = "\n    return 0;\n}"
    body = prefix+new+suffix
    list_replacements = [
        ("((int*)&pp->exp0[j])[9] = 0;", "control->lists[j / 4] = NULL;"),
        ("((int*)pp->exp0)[2]", "control->mask_number"),
        ("((int*)pp->exp0)[5]", "control->requested_frame")]
    list_prefix = "static void source_bhInitMaskListPrefix(RecvxRoomMaskControl *control)\n{\n    int i;\n    int j;\n"
    list_suffix = "\n}"
    list_body = list_source
    for before, after in list_replacements:
        if before not in list_body: raise ValueError("MASK list prefix source drift")
        list_body = list_body.replace(before, after)
    list_body = list_prefix + list_body + list_suffix
    list_row = {"function":"bhInitMask.list-prefix", "source_file":"face.c",
        "source_fragments":[list_source],"source_sha256":hashlib.sha256(list_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(list_body.encode()).hexdigest(),"replacements":list_replacements,
        "wrapper_prefix":list_prefix,"wrapper_suffix":list_suffix,
        "scope":"partial source prefix executed before context construction; not another function registration",
        "owner":"allocated exp0; caller records acceptance only after original writes"}
    # Actual three-allocation prefix; host sizes replace PS2 raw layouts.
    a = original.index("    pp->exp0 = bhGetFreeMemory(")
    b = original.index("    if (pp->mskp == NULL)", a)
    allocation_source = original[a:b].rstrip()
    allocation_replacements = [
        ("pp->exp0 = bhGetFreeMemory(1092, 32);", "model->mask_control = (RecvxRoomMaskControl *)allocate((int)sizeof(*model->mask_control), 32);\n    if (!model->mask_control) return 1;"),
        ("pp->exp1 = bhGetFreeMemory(sizeof(MASK_WORK), 32);", "model->mask_workspace = (RecvxRoomFaceHierarchy *)allocate((int)sizeof(*model->mask_workspace), 32);\n    if (!model->mask_workspace) return 1;"),
        ("pp->exp2 = bhGetFreeMemory(sizeof(LIP_WORK), 32);", "model->mask_control->lip = (RecvxRoomLipWork *)allocate((int)sizeof(*model->mask_control->lip), 32);\n    if (!model->mask_control->lip) return 1;")]
    allocation_body = allocation_source
    for before, after in allocation_replacements:
        if before not in allocation_body: raise ValueError("MASK allocation source drift")
        allocation_body = allocation_body.replace(before, after)
    allocation_prefix = "static int source_bhInitMaskAllocate(RecvxRoomEnemyModel *model, RecvxRoomMaskAllocator allocate)\n{\n"
    allocation_suffix = "\n    return 0;\n}"
    allocation_body = allocation_prefix + allocation_body + allocation_suffix
    allocation_row = {"function":"bhInitMask.allocation-prefix", "source_file":"face.c",
        "source_sha256":hashlib.sha256(allocation_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(allocation_body.encode()).hexdigest(),
        "source_fragments":[allocation_source], "replacements":allocation_replacements,
        "wrapper_prefix":allocation_prefix, "wrapper_suffix":allocation_suffix,
        "scope":"partial source prefix; real exp0/exp1/exp2 allocations precede absent branch; host typed layouts",
        "owner":"model mask_control, mask_workspace and mask_control->lip; accepted allocations retained"}
    (out/"room_mask_init_state.inc").write_text(notice+allocation_body+"\n\n"+list_body+"\n\n"+body+"\n",encoding="utf-8")
    (out/"room_mask_init_state.json").write_text(json.dumps({"upstream":PIN,"functions":[{
        "function":"bhInitMask.present-state-publication","source_file":"face.c",
        "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
        "source_fragments":fragments,
        "replacements":replacements,"wrapper_prefix":prefix,"wrapper_suffix":suffix,
        "scope":"partial source body: original-face/list/node writes then LIP request then mode/frame reset; not expansion/context/ko_num",
        "owner":"actual face->control and O_WORK; request failure retains prefix and does not publish initialized"},allocation_row,list_row]},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_init_state.patch").write_text("".join(difflib.unified_diff((old+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face.c:bhInitMask.present-state-publication",tofile="room_mask_init_state.inc:source_bhInitMaskState",n=100000)),encoding="utf-8")
    (out/"room_mask_init_allocation.patch").write_text("".join(difflib.unified_diff((allocation_source+"\n").splitlines(True),(allocation_body+"\n").splitlines(True),
        fromfile="face.c:bhInitMask.allocation-prefix",tofile="room_mask_init_state.inc:source_bhInitMaskAllocate",n=100000)),encoding="utf-8")


    (out/"room_mask_init_list.patch").write_text("".join(difflib.unified_diff((list_source+"\n").splitlines(True),(list_body+"\n").splitlines(True),
        fromfile="face.c:bhInitMask.list-prefix",tofile="room_mask_init_state.inc:source_bhInitMaskListPrefix",n=100000)),encoding="utf-8")

    # Complete mode transition, including its 128-bit normal copy before mode.
    mode_source = extract(source("src/ps2/veronica/prog/face_bh.c"), "fmCnkSetMode")
    mode_replacements = [
        ("void fmCnkSetMode(MASK_WORK* fm, unsigned int mode)", "static void source_fmCnkSetMode(RecvxRoomFaceBuffers *fm, uint32_t mode)"),
        ("float* snp, *dnp;", "const RecvxRoomSkinVertex *snp;\n    RecvxRoomSkinVertex *dnp;"),
        ("snp = (float*)&fm->src->vlist[fm->ntop];", "snp = fm->source;"),
        ("dnp = (float*)&fm->dst->vlist[fm->ntop];", "dnp = fm->destination;"),
        ("fm->src->vlist[1] >> 16", "(int)fm->count"),
        ("snp += 8, dnp += 8", "snp++, dnp++"),
        ("*(u_long128*)dnp = *(u_long128*)snp;", "memcpy(dnp->normal, snp->normal, sizeof(dnp->normal));"),
        ("0x1", "0x1u")]
    mode_body = mode_source
    for before, after in mode_replacements:
        if before not in mode_body: raise ValueError("MASK mode source drift")
        mode_body = mode_body.replace(before, after)
    mode_row = {"function":"fmCnkSetMode", "source_file":"face_bh.c",
        "source_sha256":hashlib.sha256(mode_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(mode_body.encode()).hexdigest(),"replacements":mode_replacements,
        "scope":"complete original body; checked native vertex array/normal128 mapping; not full context closure",
        "owner":"actual face buffer destination normals and mode, mode published after source loop"}
    (out/"room_mask_mode.inc").write_text(notice+mode_body+"\n",encoding="utf-8")
    (out/"room_mask_mode.json").write_text(json.dumps({"upstream":PIN,"functions":[mode_row]},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_mode.patch").write_text("".join(difflib.unified_diff((mode_source+"\n").splitlines(True),(mode_body+"\n").splitlines(True),
        fromfile="face_bh.c:fmCnkSetMode",tofile="room_mask_mode.inc:source_fmCnkSetMode",n=100000)),encoding="utf-8")

    tail_source = original[original.index("    pp->ko_num = 0;"):].rsplit("}",1)[0].rstrip()
    tail_prefix = "static void source_bhInitMaskActorTail(BH_PWORK *pp)\n{\n"
    tail_suffix = "\n}"
    tail_body = tail_prefix+tail_source+tail_suffix
    tail_row = {"function":"bhInitMask.actor-tail", "source_file":"face.c",
        "source_fragments":[tail_source],"source_sha256":hashlib.sha256(tail_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(tail_body.encode()).hexdigest(),"replacements":[],
        "wrapper_prefix":tail_prefix,"wrapper_suffix":tail_suffix,
        "scope":"partial original tail; deferred import when actual BH_PWORK exists, before source consumers",
        "owner":"actual source actor ko_num; no duplicate native scalar"}
    (out/"room_mask_init_actor_tail.inc").write_text(notice+tail_body+"\n",encoding="utf-8")
    (out/"room_mask_init_actor_tail.json").write_text(json.dumps({"upstream":PIN,"functions":[tail_row]},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_init_actor_tail.patch").write_text("".join(difflib.unified_diff((tail_source+"\n").splitlines(True),(tail_body+"\n").splitlines(True),
        fromfile="face.c:bhInitMask.actor-tail",tofile="room_mask_init_actor_tail.inc:source_bhInitMaskActorTail",n=100000)),encoding="utf-8")


    # Context object resolution reads the changing source tree, not a frozen
    # geometry-index list. Pointer nodes are ephemeral read-only host views.
    search_source = extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkSearchObject")
    search_replacements = [
        ("NJS_CNK_OBJECT*", "RecvxMaskSearchObject*"),
        ("RecvxMaskSearchObject* _fmCnkSearchObject(MASK_WORK* fm, RecvxMaskSearchObject* root, char id)", "static RecvxMaskSearchObject* source__fmCnkSearchObject(RecvxMaskSearchContext* fm, RecvxMaskSearchObject* root, int id)")]
    search_body = search_source
    for before, after in search_replacements:
        if before not in search_body: raise ValueError("MASK object search source drift")
        search_body = search_body.replace(before, after)
    search_row = {"function":"_fmCnkSearchObject","source_file":"face_bh.c",
        "source_sha256":hashlib.sha256(search_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(search_body.encode()).hexdigest(),"replacements":search_replacements,
        "scope":"complete original search body; int retains signed disk int8 IDs on host",
        "owner":"checked current hierarchy; read-only pointer projection rebuilt before every part search"}

    clone_original = extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmSetObjP")
    clone_replacements = [
        ("void _fmSetObjP(ML_WORK* mlwP)",
         "static int source__fmSetObjP(RecvxMaskCopyContext *copy, RecvxMaskSearchObject *root, char *error, size_t error_size)"),
        ("NJS_CNK_OBJECT* obj;", "RecvxMaskSearchObject* obj;"),
        ("NJS_CNK_OBJECT* obj2;", "uint32_t obj2 = 0;"),
        ("NJS_CNK_OBJECT* stack[256];", "RecvxMaskSearchObject* stack[256];"),
        ("obj = mlwP->objP;", "obj = root;"),
        ("obj2 = mlwP->objP = (NJS_CNK_OBJECT*)bhGetFreeMemory(mlwP->obj_num * sizeof(NJS_CNK_OBJECT), 64);",
         "if (mask_context_publish_pose(copy, error, error_size)) return RECVX_ROOM_REQUIRED;"),
        ("mlwP->owP = (O_WORK*)bhGetFreeMemory(mlwP->obj_num * sizeof(O_WORK), 64);",
         "if (mask_context_publish_work(copy, error, error_size)) return RECVX_ROOM_REQUIRED;"),
        ("njMemCopy(obj2, obj, sizeof(NJS_CNK_OBJECT));",
         "if (mask_context_copy_visit(copy, obj->index, obj2, error, error_size)) return RECVX_ROOM_BAD_MODEL;"),
        ("stack[sp++] = obj->sibling;", "if (sp >= 256) return fail(error, error_size, \"MASK context stack overflow\", RECVX_ROOM_BAD_MODEL);\n            stack[sp++] = obj->sibling;")]
    clone_body = clone_original
    for before, after in clone_replacements:
        if before not in clone_body: raise ValueError("MASK complete object/work source drift: " + before)
        clone_body = clone_body.replace(before, after)
    clone_body = clone_body[:-1] + "    return RECVX_ROOM_OK;\n}"
    restored = clone_body.replace("    return RECVX_ROOM_OK;\n}", "}")
    for before, after in reversed(clone_replacements): restored = restored.replace(after, before)
    if restored != clone_original: raise ValueError("MASK complete object/work inverse differs from pinned body")
    clone_row = {"function":"_fmSetObjP", "source_file":"face_bh.c", "complete":True,
        "source_sha256":hashlib.sha256(clone_original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(clone_body.encode()).hexdigest(),"replacements":clone_replacements,
        "generated_symbol":"source__fmSetObjP", "inverse_matches_source":True,
        "checked_return_suffix":"    return RECVX_ROOM_OK;\n",
        "scope":"complete original two-allocation/publication and preorder-copy control; native typed arrays replace PS2 object/work ABI",
        "owner":"actual room-arena owned_pose/owned_work on exp1; detached API uses embedded storage; refusal retains allocation/copy prefixes"}
    (out/"room_mask_context_walk.inc").write_text(notice+search_body+"\n\n"+clone_body+"\n",encoding="utf-8")
    (out/"room_mask_context_walk.json").write_text(json.dumps({"upstream":PIN,"functions":[search_row,clone_row]},indent=2)+"\n",encoding="utf-8")
    for label,old,new,symbol in [("search",search_source,search_body,"source__fmCnkSearchObject"),("clone",clone_original,clone_body,"source__fmSetObjP")]:
        (out/("room_mask_context_"+label+".patch")).write_text("".join(difflib.unified_diff((old+"\n").splitlines(True),(new+"\n").splitlines(True),
            fromfile="face_bh.c:"+label,tofile="room_mask_context_walk.inc:"+symbol,n=100000)),encoding="utf-8")


    # Source-authored part insertion publishes directly on the room face work.
    part_rows, part_bodies, part_patches = [], [], []
    for symbol, part, slot in [("_fmCnkSetToothObject", "tooth", 0),
                               ("_fmCnkSetTangObject", "tang", 1)]:
        original_part = extract(source("src/ps2/veronica/prog/face_bh.c"), symbol)
        if slot == 0:
            fragment = original_part
            prefix, suffix = "", ""
            replacements = [("void _fmCnkSetToothObject(MASK_WORK* fm, NJS_CNK_OBJECT* tooth)",
                "static int source__fmCnkSetToothObject(RecvxMaskPartContext* fm, uint32_t tooth)"),
                ("tooth != NULL", "tooth != UINT32_MAX")]
        else:
            start = original_part.index("    " + ("njMemCopy(&fm->eye[id]" if slot == 2 else "    njMemCopy(&fm->tangobj"))
            end_token = "    fm->eyesrc[id] = eye;" if slot == 2 else "        fm->tangorg = tang;"
            fragment = original_part[start:original_part.index(end_token, start)+len(end_token)]
            prefix = "static int source_"+symbol+"Insert(RecvxMaskPartContext* fm, uint32_t "+part+(", unsigned id" if slot == 2 else "")+")\n{\n    int i;\n"
            suffix = "\n    return RECVX_ROOM_OK;\n}"
            replacements = []
        clone = ["fm->tooth", "fm->tangobj", "fm->eye[id]"][slot]
        original_pointer = ["fm->toothsrc", "fm->tangorg", "fm->eyesrc[id]"][slot]
        position = ["fm->toothpos[i]", "fm->tangpos[i]", "fm->eyepos[id][i]"][slot]
        angle = ["fm->toothang[i]", "fm->tangang[i]", "fm->eyeang[id][i]"][slot]
        owner_slot = "id + 2u" if slot == 2 else str(slot)+"u"
        owner_node = ["fm->output->tooth_node", "fm->output->tongue_node", "fm->output->eye_nodes[id]"][slot]
        replacements += [
            ("njMemCopy(&"+clone+", "+part+", sizeof(NJS_CNK_OBJECT));", "if (mask_context_clone_part(fm, "+part+")) return RECVX_ROOM_BAD_MODEL;"),
            (clone+".child = NULL;", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].child = UINT32_MAX;"),
            (clone+".sibling = "+part+"->child;", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].sibling = RECVX_ROOM_FACE_POSE(fm->output)["+part+"].child;"),
            (part+"->child = &"+clone+";", "RECVX_ROOM_FACE_POSE(fm->output)["+part+"].child = fm->added;"),
            (part+"->evalflags", "fm->output->eval_flags["+part+"]"),
            (position, "fm->output->part_positions["+owner_slot+"][i]"),
            (angle, "fm->output->part_angles["+owner_slot+"][i]"),
            (clone+".pos[i]", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].position[i]"),
            (part+"->pos[i]", "RECVX_ROOM_FACE_POSE(fm->output)["+part+"].position[i]"),
            (part+"->ang[i]", "RECVX_ROOM_FACE_POSE(fm->output)["+part+"].angles[i]"),
            (part+"->scl[i]", "fm->output->scales["+part+"][i]"),
            (original_pointer+" = "+part+";", owner_node+" = "+part+";"),
            ("0xA0000008", "0xA0000008u"), ("~0x10", "~0x10u"), ("~0x2", "~0x2u")]
        adapted = fragment
        for before, after in replacements:
            if before not in adapted: raise ValueError("MASK part source drift: "+before)
            adapted = adapted.replace(before, after)
        if slot == 0:
            # Checked host return is the only added suffix to the complete body.
            adapted = adapted.rsplit("}", 1)[0]+"    return RECVX_ROOM_OK;\n}"
        body = prefix+adapted+suffix
        row = {"function":symbol, "source_file":"face_bh.c", "complete":slot == 0,
            "source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),
            "replacements":replacements, "wrapper_prefix":prefix,"wrapper_suffix":suffix,
            "scope":"complete tooth control body" if slot == 0 else "original insertion slice; tongue buffers/eye matrix excluded",
            "owner":"actual exp1 pose/scales/source/eval flags and saved part transforms; no staged insertion tree"}
        if slot: row["source_fragments"] = [fragment]
        else: row["checked_return_suffix"] = "    return RECVX_ROOM_OK;\n}"
        part_rows.append(row);part_bodies.append(body)
        part_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
            fromfile="face_bh.c:"+symbol,tofile="room_mask_parts.inc:"+symbol,n=100000))
    # One complete original body owns insertion and matrix publication in source order.
    eye_original=extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkSetEyeballObject")
    replacements=[
        ("void _fmCnkSetEyeballObject(MASK_WORK* fm, unsigned int id, NJS_CNK_OBJECT* eye, NJS_CNK_OBJECT* root)",
         "static int source__fmCnkSetEyeballObject(RecvxMaskPartContext* fm, unsigned int id, uint32_t eye, uint32_t root)"),
        ("NJS_CNK_OBJECT* obj;", "uint32_t obj;"),
        ("NJS_CNK_OBJECT* stack[256];", "uint32_t stack[256];\n    RecvxMaskEyeMatrixContext matrix = {0};\n    RecvxMaskEyeMatrixContext *work = &matrix;"),
        ("eye == NULL", "eye == UINT32_MAX"),
        ("return;", "return RECVX_ROOM_OK;"),
        ("njMemCopy(&fm->eye[id], eye, sizeof(NJS_CNK_OBJECT));", "if (mask_context_clone_part(fm, eye)) return RECVX_ROOM_BAD_MODEL;"),
        ("fm->eye[id].child = NULL;", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].child = UINT32_MAX;"),
        ("fm->eye[id].sibling = eye->child;", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].sibling = RECVX_ROOM_FACE_POSE(fm->output)[eye].child;"),
        ("eye->child = &fm->eye[id];", "RECVX_ROOM_FACE_POSE(fm->output)[eye].child = fm->added;"),
        ("eye->evalflags", "fm->output->eval_flags[eye]"),
        ("fm->eyepos[id][i]", "fm->output->part_positions[id + 2u][i]"),
        ("fm->eyeang[id][i]", "fm->output->part_angles[id + 2u][i]"),
        ("fm->eye[id].pos[i]", "RECVX_ROOM_FACE_POSE(fm->output)[fm->added].position[i]"),
        ("eye->pos[i]", "RECVX_ROOM_FACE_POSE(fm->output)[eye].position[i]"),
        ("eye->ang[i]", "RECVX_ROOM_FACE_POSE(fm->output)[eye].angles[i]"),
        ("eye->scl[i]", "fm->output->scales[eye][i]"),
        ("fm->eyesrc[id] = eye;", "fm->output->eye_nodes[id] = eye;"),
        ("0xA0000008", "0xA0000008u"), ("~0x10", "~0x10u"), ("~0x2", "~0x2u"),
        ("njPushMatrix(NULL);", "if (mask_eye_push(work)) return RECVX_ROOM_BAD_MODEL;"),
        ("    if (mask_eye_push(work)) return RECVX_ROOM_BAD_MODEL;\n    njUnitMatrix(NULL);",
         "    work->nodes = RECVX_ROOM_FACE_POSE(fm->output); work->scales = fm->output->scales;\n    work->count = fm->output->count; work->output = fm->output->eye_matrices[id];\n    if (mask_eye_push(work)) return RECVX_ROOM_BAD_MODEL;\n    mask_jaw_unit(work->current);"),
        ("obj->sibling != NULL", "work->nodes[obj].sibling != UINT32_MAX"),
        ("stack[sp++] = obj->sibling;", "if (sp >= 256) return RECVX_ROOM_BAD_MODEL;\n            stack[sp++] = work->nodes[obj].sibling;"),
        ("njTranslate(NULL, obj->pos[0], obj->pos[1], obj->pos[2]);", "if (mask_eye_translate(work, obj)) return RECVX_ROOM_BAD_MODEL;"),
        ("njRotateXYZ(NULL, obj->ang[0], obj->ang[1], obj->ang[2]);", "mask_eye_rotate(work, obj);"),
        ("njScale(NULL, obj->scl[0], obj->scl[1], obj->scl[2]);", "if (mask_eye_scale(work, obj)) return RECVX_ROOM_BAD_MODEL;"),
        ("obj == fm->eyesrc[id]", "obj == fm->output->eye_nodes[id]"),
        ("njGetMatrix(&fm->eyemat[id]);", "memcpy(work->output, work->current, sizeof(work->current));\n            work->found = 1;"),
        ("obj->child != NULL", "work->nodes[obj].child != UINT32_MAX"),
        ("obj = obj->child;", "obj = work->nodes[obj].child;"),
        ("njPopMatrix(1);", "if (mask_eye_pop(work)) return RECVX_ROOM_BAD_MODEL;"),
        ("while (TRUE)", "while (1)"),
        ("    {\n        if (work->nodes[obj].sibling", "    {\n        if (obj >= work->count || work->visits++ >= work->count) return RECVX_ROOM_BAD_MODEL;\n        if (work->nodes[obj].sibling"),
        ("\n}", "\n    return work->found ? RECVX_ROOM_OK : RECVX_ROOM_BAD_MODEL;\n}")]
    adapted=eye_original
    for a,b in replacements:
        if a not in adapted:raise ValueError("MASK complete eye source drift: "+a)
        adapted=adapted.replace(a,b)
    restored=adapted
    for a,b in reversed(replacements):
        if b not in restored:raise ValueError("MASK complete eye inverse drift: "+b)
        restored=restored.replace(b,a)
    if restored != eye_original:raise ValueError("MASK complete eye inverse differs from pinned body")
    body=adapted
    part_bodies.append(body)
    part_rows.append({"function":"_fmCnkSetEyeballObject","source_file":"face_bh.c","complete":True,
        "source_sha256":hashlib.sha256(eye_original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "generated_symbol":"source__fmCnkSetEyeballObject", "inverse_matches_source":True,
        "scope":"complete original insertion/transform/traversal/publication control; checked native indices and explicit local matrix stack",
        "owner":"sole actual exp1 pose/scales/flags/eye_nodes/eye_matrices; refusal retains insertion prefix; scratch discarded"})
    part_patches.extend(difflib.unified_diff((eye_original+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:_fmCnkSetEyeballObject",tofile="room_mask_parts.inc:_fmCnkSetEyeballObject",n=100000))
    # Original context part orchestration on the current exp1 owner.
    original=extract(source("src/ps2/veronica/prog/face_bh.c"), "fmCnkInitContext")
    fragment=original[original.index("    _fmCnkSetFaceObject("):original.index("    fm->vlist =")].rstrip()
    replacements=[
        ("_fmCnkSetFaceObject(fm, _fmCnkSearchObject(fm, root, fm->head->faceId));", "result = mask_context_find(work, work->face->mask.face_id, 0u, &obj);\n    if (result) return result;\n    result = mask_context_prepare_face(work, obj);\n    if (result) return result;"),
        ("obj = _fmCnkSearchObject(fm, root, fm->head->toothId);", "result = mask_context_find(work, work->face->mask.tooth_id, 1u, &obj);\n    if (result) return result;"),
        ("obj = _fmCnkSearchObject(fm, root, fm->head->tangId);", "result = mask_context_find(work, work->face->mask.tongue_id, 2u, &obj);\n    if (result) return result;"),
        ("obj = _fmCnkSearchObject(fm, root, fm->head->eyeId[i]);", "result = mask_context_find(work, work->face->mask.eye_ids[i], (unsigned)i + 3u, &obj);\n        if (result) return result;"),
        ("obj != NULL", "obj != UINT32_MAX"),
        ("_fmCnkSetToothObject(fm, obj);", "result = mask_context_insert(work, obj, 1u);\n        if (result) return result;"),
        ("_fmCnkSetTangObject(fm, obj);", "result = mask_context_insert(work, obj, 2u);\n        if (result) return result;"),
        ("_fmCnkSetEyeballObject(fm, i, obj, root);", "result = mask_context_insert(work, obj, (unsigned)i + 3u);\n            if (result) return result;"),
        ("mlwP->obj_num++;", "++work->face->inserted_count;")]
    adapted=fragment
    for a,b in replacements:
        if a not in adapted:raise ValueError("MASK context caller source drift: "+a)
        adapted=adapted.replace(a,b)
    prefix="static int source_fmCnkInitContextParts(RecvxMaskInitPartsContext *work)\n{\n    uint32_t obj;\n    int i, result;\n"
    suffix="\n    return RECVX_ROOM_OK;\n}"
    body=prefix+adapted+suffix
    part_bodies.append(body)
    part_rows.append({"function":"fmCnkInitContext","source_file":"face_bh.c","complete":False,
        "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"generated_symbol":"source_fmCnkInitContextParts",
        "scope":"original face/tooth/tongue/9-eye caller control and count ordering; existing partial context extended",
        "owner":"actual exp1; checked resources/current-tree search; no separate persistent orchestration"})
    part_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:fmCnkInitContext",tofile="room_mask_parts.inc:fmCnkInitContext",n=100000))
    (out/"room_mask_parts.inc").write_text(notice+"\n\n".join(part_bodies)+"\n",encoding="utf-8")
    (out/"room_mask_parts.json").write_text(json.dumps({"upstream":PIN,"functions":part_rows},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_parts.patch").write_text("".join(part_patches),encoding="utf-8")

    resource_bodies, resource_rows, resource_patches = [], [], []
    for name, replacements, complete in [
        ("_fmGetVChunkType", [
            ("void _fmGetVChunkType(MASK_WORK* fm)", "static void source__fmGetVChunkType(RecvxRoomFaceHierarchy* fm, uint16_t type)"),
            ("*(unsigned short*)*(unsigned int*)fm->src", "(uint32_t)type"),
            ("fm->mode", "fm->buffers->mode"), ("0x1;", "0x1u;")], True),
        ("_fmCnkSetFaceObject", [
            ("void _fmCnkSetFaceObject(MASK_WORK* fm, NJS_CNK_OBJECT* face)",
             "static int source__fmCnkSetFaceObject(RecvxMaskFaceResourceContext* work, uint32_t face)"),
            ("face != NULL", "face != UINT32_MAX"),
            ("fm->obj = face;", "work->face->face_node = face;"),
            ("fm->src = face->model;", "work->face->face_source = work->source;\n        work->face->face_model_source = work->source_record;"),
            ("fm->dst = (NJS_CNK_MODEL*)bhGetFreeMemory(sizeof(NJS_CNK_MODEL), 64);",
             "work->face->face_model = (RecvxRoomFaceModel*)work->allocate((int)sizeof(RecvxRoomFaceModel), 64);\n        if (!work->face->face_model) return fail(error, error_size, \"MASK face descriptor allocation; prefix retained\", RECVX_ROOM_REQUIRED);"),
            ("njMemCopy(fm->dst, fm->src, sizeof(NJS_CNK_MODEL));",
             "mask_face_model_copy(work);"),
            ("face->model = fm->dst;", "work->face->node_models[face] = work->face->face_model;"),
            ("_fmGetVChunkType(fm);", "source__fmGetVChunkType(work->face, work->type);"),
            ("fm->dst->vlist = (int*)bhGetFreeMemory((((fm->src->vlist[1] >> 16) * fm->vofs) + 128) * 4, 64);",
             "if (work->face->vtype != 0x33u || work->face->vofs != 8u || work->face->vtop != 16u || work->face->ntop != 20u) return RECVX_ROOM_REQUIRED;\n        *work->destination = (RecvxRoomSkinVertex*)work->allocate(work->bytes, 64);\n        if (!*work->destination) return fail(error, error_size, \"MASK face vertices allocation; prefix retained\", RECVX_ROOM_REQUIRED);\n        work->face->buffers->destination = *work->destination + work->first_vertex;"),
            ("njMemCopy(fm->dst->vlist, fm->src->vlist, (((fm->src->vlist[1] >> 16) * fm->vofs) + 128) * 4);",
             "const int result = mask_face_resource_validate(work, error, error_size);\n        if (result) return result;\n        memcpy(*work->destination, work->all_source, (size_t)work->bytes);")], False)]:
        old = extract(source("src/ps2/veronica/prog/face_bh.c"), name)
        new = old
        if not complete:
            replacements[0] = (replacements[0][0], replacements[0][1][:-1] + ", char *error, size_t error_size)")
        for before, after in replacements:
            if before not in new: raise ValueError("MASK resource source drift: " + before)
            new = new.replace(before, after)
        suffix = ""
        if not complete:
            suffix = "    return RECVX_ROOM_OK;\n}"
            new = new.rsplit("}", 1)[0] + suffix
        resource_bodies.append(new)
        resource_rows.append({"function":name,"source_file":"face_bh.c","complete":complete,
            "source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
            "replacements":replacements,"checked_return_suffix":suffix,
            "scope":"complete source format classifier" if complete else "partial native model metadata clone/live node binding and allocation control; raw vlist bytes/sizing excluded",
            "owner":"actual exp1 face source/format/buffer descriptor and active model destination; accepted prefixes retained"})
        resource_patches.extend(difflib.unified_diff((old+"\n").splitlines(True),(new+"\n").splitlines(True),
            fromfile="face_bh.c:"+name,tofile="room_mask_face_resource.inc:source_"+name,n=100000))
    # TangObject resource prefix ends before the unresolved raw128-bit loop.
    tongue_original = extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkSetTangObject")
    tongue_source = tongue_original[tongue_original.index("        fm->tangsrc ="):tongue_original.index("        src_128 =")].rstrip()
    tongue_replacements = [
        ("fm->tangsrc = tang->model;", "work->face->tongue_model_source = work->source_record;"),
        ("fm->tangdst = (NJS_CNK_MODEL*)bhGetFreeMemory(sizeof(NJS_CNK_MODEL), 64);",
         "work->face->tongue_model = (RecvxRoomFaceModel*)work->allocate((int)sizeof(RecvxRoomFaceModel), 64);\n        if (!work->face->tongue_model) return fail(error, error_size, \"MASK tongue model allocation; prefix retained\", RECVX_ROOM_REQUIRED);"),
        ("njMemCopy(fm->tangdst, fm->tangsrc, sizeof(NJS_CNK_MODEL));", "mask_tongue_model_copy(work);"),
        ("tang->model = fm->tangdst;", "work->face->node_models[tang] = work->face->tongue_model;"),
        ("fm->tangdst->vlist = (int*)bhGetFreeMemory((((fm->tangsrc->vlist[1] >> 16) * fm->vofs) + 128) * 4, 64);",
         "if (mask_tongue_vertices_allocate(work)) return fail(error, error_size, \"MASK tongue vertices allocation; prefix retained\", RECVX_ROOM_REQUIRED);")]
    adapted = tongue_source
    for before, after in tongue_replacements:
        if adapted.count(before)!=1:raise ValueError("MASK tongue resource prefix drift")
        adapted=adapted.replace(before,after,1)
    prefix="static int source__fmCnkSetTangObjectResource(RecvxMaskTongueResourceContext *work, uint32_t tang, char *error, size_t error_size)\n{\n"
    suffix="\n    return RECVX_ROOM_OK;\n}"
    tongue_body=prefix+adapted+suffix
    resource_bodies.append(tongue_body)
    resource_rows.append({"function":"_fmCnkSetTangObject","source_file":"face_bh.c","complete":False,
        "source_fragments":[tongue_source],"source_sha256":hashlib.sha256(tongue_source.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(tongue_body.encode()).hexdigest(),"replacements":tongue_replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source__fmCnkSetTangObjectResource",
        "scope":"original model/source/allocation publication prefix; raw128-bit copy excluded, native typed source bridge explicit; existing partial symbol extended",
        "owner":"actual exp1 tongue model/source/node binding and embedded vertices; insertion publishes tangorg later"})
    resource_patches.extend(difflib.unified_diff((tongue_source+"\n").splitlines(True),(tongue_body+"\n").splitlines(True),
        fromfile="face_bh.c:_fmCnkSetTangObject",tofile="room_mask_face_resource.inc:source__fmCnkSetTangObjectResource",n=100000))
    # Checked immutable native table views; raw32 reference-address loop excluded.
    context_original = extract(source("src/ps2/veronica/prog/face_bh.c"), "fmCnkInitContext")
    fragments = [context_original[context_original.index("    fm->vlist ="):context_original.index("    nlist =")].rstrip(),
        context_original[context_original.index("    fm->list ="):context_original.index("    _fmCnkSetJaw(")].rstrip()]
    table_replacements = [
        ("fm->vlist = (VLIST_WORK*)&fm->head[1];", "fm->mask_vlist = fm->mask.data + 64u;"),
        ("fm->nvpt = (NJS_POINT3*)&fm->vlist[fm->head->nList];", "fm->mask_nvpt = fm->mask_vlist + (size_t)fm->mask.list_count * 4u;"),
        ("fm->list = (LIST_WORK*)nlist;", "fm->mask_list = fm->mask_nvpt + (size_t)fm->mask.references_count * 4u;"),
        ("fm->jaw = (TANG_WORK*)&fm->list[fm->head->nConnect];", "fm->mask_jaw = fm->mask_list + (size_t)fm->mask.connection_count * 20u;"),
        ("fm->tang = &fm->jaw[fm->head->nJaw];", "fm->mask_tang = fm->mask_jaw + (size_t)fm->mask.jaw_count * 8u;"),
        ("fm->face = (PARAM_WORK*)&fm->tang[fm->head->nTang];", "fm->mask_face = fm->mask_tang + (size_t)fm->mask.tongue_count * 8u;"),
        ("fm->lnum = fm->head->nList;", "/* lnum: authoritative fm->mask.list_count, checked before binding. */"),
        ("fm->jnum = fm->head->nJaw;", "/* jnum: authoritative fm->mask.jaw_count. */"),
        ("fm->tnum = fm->head->nTang;", "/* tnum: authoritative fm->mask.tongue_count. */"),
        ("fm->fnum = fm->head->nFace;", "/* fnum: authoritative fm->mask.face_count; active MSP count is independent. */")]
    original = "\n\n".join(fragments)
    adapted = original
    for before, after in table_replacements:
        if adapted.count(before)!=1:raise ValueError("MASK context table source drift")
        adapted=adapted.replace(before,after,1)
    prefix="static void source_fmCnkInitContextTables(RecvxRoomFaceHierarchy *fm)\n{\n"
    suffix="\n    fm->tables_bound = 1;\n}"
    body=prefix+adapted+suffix
    resource_bodies.append(body)
    resource_rows.append({"function":"fmCnkInitContext","source_file":"face_bh.c","complete":False,
        "source_fragments":fragments,"source_sha256":hashlib.sha256(original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":table_replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source_fmCnkInitContextTables",
        "scope":"source table-binding fragments only; raw32 in-place reference relocation excluded; checked immutable byte views",
        "owner":"actual exp1 checked MASK table borrows/counts; continuous muscles/jaw/tongue and initial expression consume views"})
    resource_patches.extend(difflib.unified_diff((original+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:fmCnkInitContext",tofile="room_mask_face_resource.inc:source_fmCnkInitContextTables",n=100000))
    # Full jaw body; typed source bridge and explicit matrices avoid raw ABI/global stack.
    jaw_original = extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkSetJaw")
    jaw_replacements = [
        ("void _fmCnkSetJaw(MASK_WORK* fm, unsigned int v0, unsigned int v1)",
         "static int source__fmCnkSetJaw(RecvxRoomFaceHierarchy* fm, const RecvxRoomSkinVertex *vertices, unsigned int v0, unsigned int v1, char *error, size_t error_size)"),
        ("float* svp;", "const RecvxRoomSkinVertex* svp;"),
        ("unsigned int vofs;", "/* raw source stride is replaced by checked typed vertex indexing. */"),
        ("vofs = fm->vofs;", "/* fm->vofs remains the source format; never stride native structs with it. */"),
        ("svp = (float*)&fm->src->vlist[fm->vtop];", "svp = vertices;"),
        ("*(u_long128*)svp0 = *(u_long128*)&svp[v0 * vofs];", "memcpy(svp0, svp[v0].position, sizeof(svp0));"),
        ("svp[(v1 * vofs) + 0]", "svp[v1].position[0]"),
        ("svp[(v1 * vofs) + 1]", "svp[v1].position[1]"),
        ("svp[(v1 * vofs) + 2]", "svp[v1].position[2]"),
        ("ry = (65536.0f / PI_2) * atanf(y / x);", "ry = (int)((65536.0f / (3.141592f * 2.0f)) * atanf(y / x));"),
        ("rz = (65536.0f / PI_2) * atanf(z * njInvertSqrt((x * x) + (y * y)));",
         "rz = (int)((65536.0f / (3.141592f * 2.0f)) * atanf(z * (1.0f / sqrtf((x * x) + (y * y)))));"),
        ("njPushMatrixEx();", "/* All calls below have explicit matrices; no current-matrix access. */"),
        ("njPopMatrixEx();", "/* Balanced source push/pop elided; caller current-matrix state untouched. */"),
        ("njUnitMatrix(&fm->jmat1);", "mask_jaw_unit(fm->jaw_to_local);"),
        ("njRotateY(&fm->jmat1, -rz);", "camera_rotate(fm->jaw_to_local, 2, 0, -rz);"),
        ("njRotateZ(&fm->jmat1, -ry);", "camera_rotate(fm->jaw_to_local, 0, 1, -ry);"),
        ("njTranslate(&fm->jmat1, -svp0[0], -svp0[1], -svp0[2]);",
         "if (mask_jaw_translate(fm->jaw_to_local, -svp0[0], -svp0[1], -svp0[2])) return fail(error, error_size, \"MASK jaw local overflow; source prefix retained\", RECVX_ROOM_BAD_MODEL);"),
        ("njUnitMatrix(&fm->jmat2);", "mask_jaw_unit(fm->jaw_from_local);"),
        ("njTranslate(&fm->jmat2, svp0[0], svp0[1], svp0[2]);",
         "if (mask_jaw_translate(fm->jaw_from_local, svp0[0], svp0[1], svp0[2])) return fail(error, error_size, \"MASK jaw inverse overflow; source prefix retained\", RECVX_ROOM_BAD_MODEL);"),
        ("njRotateZ(&fm->jmat2, ry);", "camera_rotate(fm->jaw_from_local, 0, 1, ry);"),
        ("njRotateY(&fm->jmat2, rz);", "camera_rotate(fm->jaw_from_local, 2, 0, rz);\n    fm->jaw_rotation_y = rz; fm->jaw_rotation_z = ry;"),
        ("fm->toothsrc != NULL", "fm->tooth_node != UINT32_MAX"),
        ("fm->tangorg != NULL", "fm->tongue_node != UINT32_MAX"),
        ("fm->toothsrc->ang", "RECVX_ROOM_FACE_POSE(fm)[fm->tooth_node].angles"),
        ("fm->tangorg->ang", "RECVX_ROOM_FACE_POSE(fm)[fm->tongue_node].angles")]
    jaw_body=jaw_original
    for before,after in jaw_replacements:
        if before not in jaw_body:raise ValueError("MASK jaw source drift: "+before)
        jaw_body=jaw_body.replace(before,after)
    suffix="    fm->jaw_initialized = 1;\n    return RECVX_ROOM_OK;\n}"
    jaw_body=jaw_body.rsplit("}",1)[0]+suffix
    resource_bodies.append(jaw_body)
    resource_rows.append({"function":"_fmCnkSetJaw","source_file":"face_bh.c","complete":True,
        "source_sha256":hashlib.sha256(jaw_original.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(jaw_body.encode()).hexdigest(),"replacements":jaw_replacements,
        "checked_return_suffix":suffix,
        "scope":"complete original jaw control with checked typed vertex/matrix/libm adapters; VU bit parity and raw vertex mapping excluded",
        "owner":"actual exp1 matrices/tooth-tongue angles; accepted matrix prefixes retained; explicit-matrix balanced stack pair elided"})
    resource_patches.extend(difflib.unified_diff((jaw_original+"\n").splitlines(True),(jaw_body+"\n").splitlines(True),
        fromfile="face_bh.c:_fmCnkSetJaw",tofile="room_mask_face_resource.inc:source__fmCnkSetJaw",n=100000))
    # Exact npSkinConvSub position arithmetic shared by conversion and MASK admission.
    skin_original=extract(source("src/ps2/veronica/prog/njplus.c"), "npSkinConvSub")
    fragment=skin_original[skin_original.index("                    x = p0->x"):skin_original.index("                }",skin_original.index("                    x = p0->x"))].rstrip()
    replacements=[("p0->x","position[0]"),("p0->y","position[1]"),("p0->z","position[2]"),
        ("np.op[mno].x","owner[0]"),("np.op[mno].y","owner[1]"),("np.op[mno].z","owner[2]"),
        ("pd.x","bone[0]"),("pd.y","bone[1]"),("pd.z","bone[2]")]
    adapted=fragment
    for a,b in replacements:
        if a not in adapted:raise ValueError("SKIN bind source drift")
        adapted=adapted.replace(a,b)
    prefix="static void source_npSkinConvSubPosition(float position[4], const float owner[3], const float bone[3])\n{\n    float x, y, z;\n"
    suffix="\n}"
    body=prefix+adapted+suffix
    resource_bodies.append(body)
    resource_rows.append({"function":"npSkinConvSub","source_file":"njplus.c","complete":False,
        "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source_npSkinConvSubPosition",
        "scope":"position conversion arithmetic only; checked traversal/weight and native immutable bridge remain explicit",
        "owner":"unique checked SKIN converted source; MASK validates same CNK/group/weights/position identity before clone"})
    resource_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="njplus.c:npSkinConvSub",tofile="room_mask_face_resource.inc:source_npSkinConvSubPosition",n=100000))
    # Source C muscle collection/control; assembly arithmetic remains a narrow adapter.
    original=extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkCalcMuscle")
    fragment=original[original.index("    dvp ="):].rsplit("}",1)[0].rstrip()
    prologue=fragment[fragment.index("    dvp ="):fragment.index("    con = fm->list;")].rstrip()
    _rasm=fragment.index("        asm volatile")
    reverse_assembly=fragment[_rasm:fragment.index("        );",_rasm)+len("        );")]
    replacements=[
        (prologue, "    jaw = jaw_table;\n    for (n = (int)jaw_count; n > 0; --n) {\n        const uint32_t id = u32(jaw);\n        if (id >= buffers->count) return fail(error, error_size, \"face jaw reset vertex invalid\", RECVX_ROOM_BAD_OFFSET);\n        memcpy(buffers->destination[id].position, buffers->source[id].position, sizeof(buffers->destination[id].position));\n        jaw += 8u;\n    }"),
        (reverse_assembly, "        mask_muscle_accumulate(dvp, mvec, mrate, m, rsum);"),
        ("con = fm->list;", "con = connections;"), ("list = fm->vlist;", "list = vlist;"),
        ("param = (float*)&fm->param;", "param = parameters->values;"),
        ("n = fm->lnum", "n = (int)list_count"), ("list++, n--", "list += 4u, n--"),
        ("        PREFETCH(fm->dst->vlist[(list->id * 8) + 16]);\n        PREFETCH(p0);", "        /* Host typed buffers need no PS2 cache hint. */"),
        ("list->mnum", "(int)list[2]"), ("param[con->id]", "param[u32(con)]"),
        ("*mvp++ = &con->vec;", "if (m >= 32) return fail(error, error_size, \"face active muscle capacity exceeded\", RECVX_ROOM_BAD_MODEL);\n                *mvp++ = con + 4u;"),
        ("con->scal", "f32(con + 16u)"), ("con++;", "con += 20u;"),
        ("            PREFETCH(p1);", "            /* No host prefetch side effect. */"),
        ("rsum = 1.0f / sum;", "if (m && (!isfinite(sum) || sum == 0)) return fail(error, error_size, \"face muscle weight sum invalid\", RECVX_ROOM_BAD_MODEL);\n        rsum = m ? 1.0f / sum : 0.0f;"),
        ("dvp = (float*)&fm->dst->vlist[(list->id * 8) + 16];", "dvp = buffers->destination[u16(list)].position;"),
        ("*(u_long128*)dvp = *(u_long128*)&svp[list->id * 8];", "memcpy(dvp, buffers->source[u16(list)].position, sizeof(buffers->source[0].position));"),
        ("        p0 = mvp;\n        p1 = mrp;", "        /* Reverse arithmetic consumes the collected arrays below. */")]
    adapted=fragment
    for a,b in replacements:
        if a not in adapted:raise ValueError("MASK muscle source drift: "+a[:80])
        adapted=adapted.replace(a,b)
    prefix="static int source__fmCnkCalcMuscleCollect(uint32_t list_count, uint32_t jaw_count, const unsigned char *vlist, const unsigned char *connections, const unsigned char *jaw_table, const RecvxRoomFaceParameters *parameters, RecvxRoomFaceBuffers *buffers, char *error, size_t error_size)\n{\n    int m, n, i;\n    float *dvp;\n    const unsigned char *con, *list, *jaw, *mvec[32], **mvp;\n    const float *param;\n    float mrate[32], *mrp, sum, rate, para, rsum;\n"
    suffix="\n    return RECVX_ROOM_OK;\n}"
    body=prefix+adapted+suffix
    resource_bodies.append(body)
    resource_rows.append({"function":"_fmCnkCalcMuscle","source_file":"face_bh.c","complete":False,
        "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source__fmCnkCalcMuscleCollect",
        "scope":"original C jaw reset plus list/connection/parameter/weight collection and reverse arithmetic seam; typed VU reset bridge remains explicit",
        "owner":"actual exp1 bound immutable table views; existing destination staging and checked arithmetic seam unchanged"})
    resource_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:_fmCnkCalcMuscle",tofile="room_mask_face_resource.inc:source__fmCnkCalcMuscleCollect",n=100000))
    # Original deformation caller; missing normal service remains explicit.
    original=extract(source("src/ps2/veronica/prog/face_bh.c"), "fmCnkCalcFace")
    fragment=original[original.index("    if (fm->dst != NULL)"):].rsplit("}",1)[0].rstrip()
    replacements=[("fm->dst != NULL", "work->buffers->destination != NULL"),
        ("fm->mode", "work->buffers->mode")]
    for source_name,host_name in [("Muscle","muscle"),("Jaw","jaw"),("Tang","tongue"),("Eye","eye"),("Normal","normal")]:
        replacements.append(("_fmCnkCalc"+source_name+"(fm);", "result = mask_deform_"+host_name+"(work);\n        if (result) return result;"))
    adapted=fragment
    for a,b in replacements:
        if a not in adapted:raise ValueError("MASK deform caller source drift: "+a)
        adapted=adapted.replace(a,b)
    prefix="static int source_fmCnkCalcFace(RecvxMaskDeformContext *work)\n{\n    int result;\n"
    suffix="\n    return RECVX_ROOM_OK;\n}"
    body=prefix+adapted+suffix
    resource_bodies.append(body)
    resource_rows.append({"function":"fmCnkCalcFace","source_file":"face_bh.c","complete":False,
        "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source_fmCnkCalcFace",
        "scope":"original dst gate and muscle/jaw/tongue/eye/conditional-normal caller; partial registration because normal service required and lower arithmetic/publication remain native",
        "owner":"actual exp1/bound tables and existing isolated destination/pose staging; no second scheduler"})
    resource_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:fmCnkCalcFace",tofile="room_mask_face_resource.inc:source_fmCnkCalcFace",n=100000))
    # Original tongue deformation loop; explicit typed matrix/VU seam.
    original=extract(source("src/ps2/veronica/prog/face_bh.c"), "_fmCnkCalcTang")
    fragment=original[original.index("    i = fm->tnum;"):].rsplit("}",1)[0].rstrip()
    first=fragment[fragment.index("            asm volatile"):fragment.index("            njRotateX")].rstrip()
    a=fragment.index("            asm volatile",fragment.index("            njRotateX"))
    second=fragment[a:fragment.index("            tang++;",a)].rstrip()
    replacements=[(first,"            mask_jaw_unit(mat);"),
        (second,"            mask_tongue_transform(mat, tangz, svp[calc_ofs].position, dvp[calc_ofs].position);"),
        ("i = fm->tnum;", "i = (int)work->mask->tongue_count;"),
        ("mat = (NJS_MATRIX*)mt1;", "mat = matrix;"),
        ("svp = (float*)&fm->tangsrc->vlist[fm->vtop];", "svp = work->face->tongue_buffers->source;"),
        ("dvp = (float*)&fm->tangdst->vlist[fm->vtop];", "dvp = work->tongue;"),
        ("fm->param.tangx", "work->parameters->values[37]"),
        ("fm->param.tangy", "work->parameters->values[38]"),
        ("fm->param.tangz", "work->parameters->values[39]"),
        ("vofs = fm->vofs;", "/* Typed records replace raw PS2 float stride. */"),
        ("tang = fm->tang;", "tang = work->face->mask_tang;"),
        ("njRotateX(mat, (int)(182.04445f * (tangx * tang->rate)) & 0xFFFF);", "if (!face_angle(tangx * f32(tang + 4u), &angle)) return RECVX_ROOM_BAD_MODEL;\n            camera_rotate(mat, 1, 2, angle);"),
        ("njRotateY(mat, (int)(182.04445f * (tangy * tang->rate)) & 0xFFFF);", "if (!face_angle(tangy * f32(tang + 4u), &angle)) return RECVX_ROOM_BAD_MODEL;\n            camera_rotate(mat, 2, 0, angle);"),
        ("calc_ofs = tang->id * vofs;", "calc_ofs = u32(tang);\n            if (calc_ofs >= work->face->tongue_buffers->count) return RECVX_ROOM_BAD_MODEL;"),
        ("tang++;", "tang += 8u;")]
    adapted=fragment
    for a,b in replacements:
        if a not in adapted:raise ValueError("MASK tongue source drift: "+a[:80])
        adapted=adapted.replace(a,b)
    prefix="static int source__fmCnkCalcTang(RecvxMaskDeformContext *work)\n{\n    int i, angle;\n    float matrix[16], *mat;\n    const RecvxRoomSkinVertex *svp;\n    RecvxRoomSkinVertex *dvp;\n    const unsigned char *tang;\n    float tangx, tangy, tangz;\n    uint32_t calc_ofs;\n"
    suffix="\n    return RECVX_ROOM_OK;\n}"
    body=prefix+adapted+suffix
    resource_bodies.append(body)
    resource_rows.append({"function":"_fmCnkCalcTang","source_file":"face_bh.c","complete":False,
        "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements,
        "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
        "generated_symbol":"source__fmCnkCalcTang",
        "scope":"original count/parameter/list/matrix/rotate/vertex-write/increment control; assembly typed adapters and raw stride remain explicit partial boundaries",
        "owner":"actual exp1 tongue source/destination, immutable bound table, local matrix only; direct prefix writes"})
    resource_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
        fromfile="face_bh.c:_fmCnkCalcTang",tofile="room_mask_face_resource.inc:source__fmCnkCalcTang",n=100000))
    # Original jaw/eye C control; raw VU records use explicit typed seams.
    for name,start,prefix,replacements,scope in mask_deformation_controls():
        original=extract(source("src/ps2/veronica/prog/face_bh.c"),name)
        fragment=original[original.index(start):].rsplit("}",1)[0].rstrip()
        adapted=fragment
        for before,after in replacements(original):
            if before not in adapted:raise ValueError("MASK deformation source drift: "+before[:80])
            adapted=adapted.replace(before,after)
        suffix="\n    return RECVX_ROOM_OK;\n}"
        body=prefix+adapted+suffix
        resource_bodies.append(body)
        resource_rows.append({"function":name,"source_file":"face_bh.c","complete":False,
            "source_fragments":[fragment],"source_sha256":hashlib.sha256(fragment.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(body.encode()).hexdigest(),"replacements":replacements(original),
            "wrapper_prefix":prefix,"wrapper_suffix":suffix,"checked_return_suffix":"",
            "generated_symbol":"source_"+name,"scope":scope,
            "owner":"actual exp1 destination/pose and immutable tables; local matrices only; source-ordered prefix writes"})
        resource_patches.extend(difflib.unified_diff((fragment+"\n").splitlines(True),(body+"\n").splitlines(True),
            fromfile="face_bh.c:"+name,tofile="room_mask_face_resource.inc:source_"+name,n=100000))
    (out/"room_mask_face_resource.inc").write_text(notice+"\n\n".join(resource_bodies)+"\n",encoding="utf-8")
    (out/"room_mask_face_resource.json").write_text(json.dumps({"upstream":PIN,"functions":resource_rows},indent=2)+"\n",encoding="utf-8")
    (out/"room_mask_face_resource.patch").write_text("".join(resource_patches),encoding="utf-8")


if __name__ == "__main__":
    main()
