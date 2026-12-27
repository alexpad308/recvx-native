"""Generate pinned bhCalcHair over the existing single hair motion owner."""
from project_paths import WORKSPACE
import difflib
import hashlib
import json
import re
from source_inputs import source_bytes, source_pin
from make_pad_source import ROOT, UP
from make_title_state import extract



def write_chain(out, notice, pin):
    raw = source_bytes("src/ps2/veronica/prog/objitm.c")
    body = extract(raw.replace(b"\r\n", b"\n").decode(), "bhObjClpn")
    a = body.index("            p3p = (NJS_POINT3*)op->exp0 + op->ct0;")
    z = body.index("            break;", a)
    original = body[a:z]
    adapted = original
    replacements = [
        ("(NJS_POINT3*)op->exp0 + op->ct0", "scratch->history + *source_cursor"),
        ("(NJS_POINT3*)op->exp0 + ((op->ct0 - (3 * i)) & 0x7F)",
         "scratch->history + ((*source_cursor - (3 * i)) & 0x7F)"),
        ("(NJS_POINT3*)&op->exp0[4096]", "scratch->targets"),
        ("(NJS_POINT3*)&op->exp0[8192]", "scratch->segments"),
        ("op->mlwP->owP->mtx[12]", 'root[12]'),
        ("op->mlwP->owP->mtx[13]", "root[13]"),
        ("op->mlwP->owP->mtx[14]", "root[14]"),
        ("op->xn", "chain->filtered[0]"), ("op->yn", "chain->filtered[1]"),
        ("op->zn", "chain->filtered[2]"), ("op->spd", "chain->speed"),
        ("hair->spx", "motion->velocity[0]"), ("hair->spy", "motion->velocity[1]"),
        ("hair->spz", "motion->velocity[2]"), ("hair->ay", "motion->angles[1]"),
        ("pp->flg2", "flags2"),
        ("njUnitMatrix(NULL);", "memset(matrix, 0, sizeof(matrix));\n                matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1;"),
        ("njRotateY(NULL, hair->ay);", "hair_rotate(matrix, 2, 0, motion->angles[1]);"),
        ("njRotateY(NULL, motion->angles[1]);", "hair_rotate(matrix, 2, 0, motion->angles[1]);"),
        ("njRotateX(NULL, rx);", "hair_rotate(matrix, 1, 2, rx);"),
        ("njRotateY(NULL, ry);", "hair_rotate(matrix, 2, 0, ry);"),
        ("njCalcPoint(NULL, p3p, &ps1);", "hair_point(matrix, *p3p, ps1);"),
        ("njCalcPoint(NULL, &ps1, &ps3);", "hair_point(matrix, ps1, ps3);"),
        ("njCalcPoint(&pp->mlwP->owP[5].mtx, &ps2, &ps3);",
         'if (hair_chain_parent_point(parent_work, parent_count, object, ps2, ps3)) return fail(error, error_size, "hair chain source parent joint required", RECVX_ROOM_REQUIRED);'),
        ("njCalcPoint(&pp->mlwP->owP[5].mtx, &ps4, &ps5);",
         'if (hair_chain_parent_point(parent_work, parent_count, object, ps4, ps5)) return fail(error, error_size, "hair chain source parent joint required", RECVX_ROOM_REQUIRED);'),
        ("njSqrt(", "sqrtf("),
        ("njUnitVector(&ps2);", "if (hair_chain_unit(ps2)) return fail(error, error_size, \"hair chain unit vector required\", RECVX_ROOM_REQUIRED);"),
        ("njScalor(&ps1)", "hair_chain_length(ps1)"),
        ("njUnitVector(&ps1);", "if (hair_chain_unit(ps1)) return fail(error, error_size, \"hair chain length vector required\", RECVX_ROOM_REQUIRED);"),
        ("ay = 10430.381f * atan2f(ps3.x, 0.1f + ps3.z);",
         'const float source_ay = 10430.381f * atan2f(ps3.x, 0.1f + ps3.z);\n'
         '                if (!isfinite(source_ay) || source_ay < -2147483648.0f || source_ay >= 2147483648.0f)\n'
         '                    return fail(error, error_size, "hair chain yaw invalid", RECVX_ROOM_BAD_ARGUMENT);\n'
         '                ay = (int16_t)hair_angle((int32_t)source_ay);'),
        ("ry -= ay;", "ry = (int16_t)hair_angle((int32_t)ry - ay);"),
        ("ax = 182.04445f * (150.0f * -ps3.y);",
         'const float source_ax = 182.04445f * (150.0f * -ps3.y);\n'
         '                if (!isfinite(source_ax) || source_ax < -2147483648.0f || source_ax >= 2147483648.0f)\n'
         '                    return fail(error, error_size, "hair chain pitch invalid", RECVX_ROOM_BAD_ARGUMENT);\n'
         '                ax = (int16_t)hair_angle((int32_t)source_ax);'),
        ("rx -= ax;", "rx = (int16_t)hair_angle((int32_t)rx - ax);"),
        ("op->mlwP->objP[i].ang[1] = ay;",
         'if ((!pose && pose_count) || (pose && (unsigned)i >= pose_count)) return RECVX_ROOM_REQUIRED;\n'
         '                if (pose) pose[i].angles[1] = ay;\n'
         '                chain->angles[i][1] = ay;'),
        ("op->mlwP->objP[i].ang[0] = ax;",
         "if (pose) pose[i].angles[0] = ax;\n                chain->angles[i][0] = ax;"),
        ("op->pv[i].x", "chain->control_position[i][0]"),
        ("op->pv[i].y", "chain->control_position[i][1]"),
        ("op->pv[i].z", "chain->control_position[i][2]"),
        ("op->ct0 = (op->ct0 + 1) & 0x7F;", "*source_cursor = (*source_cursor + 1) & 0x7F;"),
    ]
    replacements.append(("            px = root[12];",
                         '            if (!root) return fail(error, error_size, "hair chain previous root required", RECVX_ROOM_REQUIRED);\n'
                         '            px = root[12];'))
    # The first rotate spelling is replaced before the field adaptation above.
    replacements = [row for row in replacements if row[0] != "njRotateY(NULL, hair->ay);"]
    for before, after in replacements:
        if before not in adapted:
            raise ValueError("Hair chain operand drift: " + before)
        adapted = adapted.replace(before, after)
    for pointer in ("p3p", "g3p", "psp"):
        for axis, field in enumerate(("x", "y", "z")):
            adapted = adapted.replace(pointer + "->" + field, f"(*{pointer})[{axis}]")
    for point in ("ps1", "ps2", "ps3", "ps4", "ps5"):
        for axis, field in enumerate(("x", "y", "z")):
            adapted = adapted.replace(point + "." + field, f"{point}[{axis}]")
    if re.search(r"\b(?:op|pp|hair)->|nj[A-Z]|NJS_POINT3", adapted):
        raise ValueError("Unmapped chain owner/service")
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal":
            spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                              source=original[a:b], adapted=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]:
            raise ValueError("Hair chain inverse seam drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != original:
        raise ValueError("Hair chain inverse mismatch")
    prefix = ("static int source_bhObjClpn_chain(const RecvxRoomObjectWork *parent_work, uint32_t parent_count,\n"
              "    const RecvxPlayerHairObject *object, const RecvxPlayerHairWork *motion, const float root[16], uint32_t flags2,\n"
              "    RecvxPlayerHairChainControl *chain, RecvxPlayerHairScratch *scratch, int32_t *source_cursor, RecvxRoomObjectPose *pose, uint32_t pose_count,\n"
              "    char *error, size_t error_size)\n{\n"
              "    int i;\n    short ax, ay, rx, ry;\n"
              "    float (*p3p)[3], (*g3p)[3], (*psp)[3];\n"
              "    float ps1[3], ps2[3], ps3[3], ps4[3], ps5[3];\n"
              "    float px, py, pz, ln, tmp, matrix[16];\n"
              "    if (!motion || !chain || !scratch || !source_cursor || *source_cursor < 0 || *source_cursor > 127) return RECVX_ROOM_REQUIRED;\n")
    generated = prefix + adapted + "    return RECVX_ROOM_OK;\n}\n"
    sha = lambda value: hashlib.sha256(value).hexdigest()
    (out / "player_hair_chain.inc").write_text(notice + generated, encoding="utf-8", newline="\n")
    (out / "player_hair_chain.patch").write_text("".join(difflib.unified_diff(original.splitlines(True), generated.splitlines(True), fromfile="objitm.c:bhObjClpn/case1-chain", tofile="player_hair_chain.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_chain.json").write_text(json.dumps(dict(
        upstream=pin, source="src/ps2/veronica/prog/objitm.c", source_raw_sha256=sha(raw),
        source_body_sha256=sha(body.encode()), source_range_sha256=sha(original.encode()),
        adapted_range_sha256=sha(adapted.encode()), generated_sha256=sha(generated.encode()),
        complete_body=False, inverse_spans=spans, inverse_matches_source=True,
        caller="entered mode1 after source_bhCalcHair; standalone wrapper isolates state",
        owner="sole reached EXP0 scratch; O_WRK chain fields/pv and actual model4 pose",
        remaining="full caller/list, runtime/matrix rounding"), indent=2) + "\n", encoding="utf-8", newline="\n")


def write_install(out, notice, pin):
    raw = source_bytes("src/ps2/veronica/prog/player.c")
    text = raw.replace(b"\r\n", b"\n").decode()
    table = text[text.index("ETTY_WORK lkmtab[2]"):text.index("CPCL PlyCapColTab")]
    rows = re.findall(r"\{ ([^{}]+), \{ 0, 0, 0, 0 \} \}", table)
    if len(rows) != 2:
        raise ValueError("hair lkmtab row drift")
    values = [v.strip() for v in rows[0].split(",")]
    if values != ["129", "1211", "0", "0", "4", "0", "0", "0.0f", "0.0f", "0.0f", "0", "0", "0", "0"]:
        raise ValueError("hair lkmtab fields drift")
    body = extract(text, "bhSetPlayer")
    a = body.index("        bhSetObject(lkmtab, 2, (unsigned char*)plp);")
    z = body.index("        break;", a)
    original = body[a:z]
    reset = extract(text, "bhResetPlayer")
    x = reset.index("        bhSetObject(lkmtab, 2, (unsigned char*)plp);")
    y = reset.index("        break;", x)
    if reset[x:y] != original:
        raise ValueError("hair set/reset authored branch diverged")
    adapted = original
    before = "        bhSetObject(lkmtab, 2, (unsigned char*)plp);"
    # Project the pinned initializer onto existing session fields. Unsupported
    # fields have no owner here and remain explicit exclusions in the receipt.
    init_raw = source_bytes("src/ps2/veronica/prog/objitm.c")
    init = extract(init_raw.replace(b"\r\n", b"\n").decode(), "bhSetObject")
    if hashlib.sha256(init.encode()).hexdigest() != "1177226508a4b2b9763f2f0e50fa0f7a9fd242180163c838dec55d628916b13d":
        raise ValueError("hair original initializer drift")
    projected = init[init.index("    npSetMemory"):init.index("    return opp;")]
    exclusions = {
        "    opp->param = otp->type >> 8;": "    /* param=0: no session field/consumer adopted. */",
        "    opp->aspd = otp->aspd;": "    /* aspd=0: no session field/consumer adopted. */",
        "    opp->lkwkp = lkp;": "    /* NULL enemy_room selects the actual installed player parent. */",
        "    opp->mtx = (void*)opp->mtxbuf;": "    /* Inline object->matrix is the sole root; no escaping self pointer. */",
    }
    for old, new in exclusions.items():
        if projected.count(old) != 1: raise ValueError("hair initializer exclusion drift")
        projected = projected.replace(old, new, 1)
    projected = projected.replace("npSetMemory((unsigned char*)opp, sizeof(O_WRK), 0);", "memset(object, 0, sizeof(*object));", 1)
    fields_map = {"flg":"flags", "mdflg":"model_flags", "id":"id", "type":"type",
        "flr_no":"floor", "mdlver":"model_index", "draw_tp":"draw_type",
        "px":"position[0]", "py":"position[1]", "pz":"position[2]",
        "ax":"angles[0]", "ay":"angles[1]", "az":"angles[2]",
        "sx":"animation.scale[0]", "sy":"animation.scale[1]", "sz":"animation.scale[2]",
        "sxb":"animation.previous_scale[0]", "syb":"animation.previous_scale[1]", "szb":"animation.previous_scale[2]",
        "hide":"hide", "clp_jno":"animation.clip_nodes", "idx_ct":"animation.pool_slot"}
    projected = re.sub(r"opp->([A-Za-z_][A-Za-z_0-9]*)", lambda m: "object->" + fields_map[m[1]], projected)
    operands = dict(zip(["flg","id","type","flr_no","mdlver","wrk_no","prm1","px","py","pz","ax","ay","az","aspd"], values))
    projected = re.sub(r"otp->hide\[([0-3])\]", "0", projected)
    projected = re.sub(r"otp->([A-Za-z_][A-Za-z_0-9]*)", lambda m: operands[m[1]], projected)
    projected = projected.replace(" = no;", " = 2;")
    if re.search(r"\b(?:opp|otp)->|npSetMemory|O_WRK", projected):
        raise ValueError("unmapped hair initializer operand")
    init_spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, init, projected, autojunk=False).get_opcodes():
        if tag != "equal":
            init_spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                                   source=init[a:b], adapted=projected[c:d]))
    init_inverse = projected
    for span in reversed(init_spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if init_inverse[c:d] != span["adapted"]: raise ValueError("hair initializer inverse seam drift")
        init_inverse = init_inverse[:c] + span["source"] + init_inverse[d:]
    if init_inverse != init: raise ValueError("hair initializer inverse mismatch")
    initializer = "static void source_hair_placement_init_fields(RecvxPlayerHairObject *object)\n{\n" + projected + "}\n\n"
    fields = "        source_hair_placement_init_fields(object);"
    adapted = adapted.replace(before, fields, 1)
    for source, target in [("lkono", "link_node"), ("lox", "link_offset[0]"),
                           ("loy", "link_offset[1]"), ("loz", "link_offset[2]")]:
        adapted = adapted.replace("sys->obwp[2]." + source, "object->" + target)
    model_lines = ("        sys->obwp[2].skp[0] = plp->skp[sys->obwp[2].mdlver];\n"
                   "        sys->obwp[2].mdl[0] = plp->mdl[sys->obwp[2].mdlver];\n"
                   "        \n        sys->obwp[2].mlwP = &sys->obwp[2].mdl[0];")
    if model_lines not in adapted:
        raise ValueError("hair model4 installation seam drift")
    adapted = adapted.replace(model_lines,
        "        /* Actual model4 pose/work/skin are owned by this same resource. */\n"
        "        if (object->model_index >= resource->model_count ||\n"
        "            !resource->models[object->model_index].skin) return RECVX_ROOM_REQUIRED;", 1)
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal":
            spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                              source=original[a:b], adapted=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]:
            raise ValueError("hair install inverse seam drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != original:
        raise ValueError("hair install inverse mismatch")
    generated = ("static int source_hair_install(const RecvxPlayerResource *resource, RecvxPlayerHairObject *object)\n{\n" +
                 adapted + "    return RECVX_ROOM_OK;\n}\n")
    sha = lambda value: hashlib.sha256(value).hexdigest()
    glasses_begin = "        bhSetObject(&lkmtab[1], 2, (unsigned char*)plp);"
    a = body.index(glasses_begin)
    glasses = body[a:body.index("        break;", a)]
    x = reset.index(glasses_begin)
    if [line.strip() for line in reset[x:reset.index("        break;", x)].splitlines()] != [line.strip() for line in glasses.splitlines()] or rows[1].replace("1212", "1211") != rows[0]:
        raise ValueError("glasses layout or set/reset branch drift")
    glasses_adapted = glasses.replace(glasses_begin, fields + "\n        object->id = 1212;", 1)
    for source, target in [("lkono", "link_node"), ("lox", "link_offset[0]"),
                           ("loy", "link_offset[1]"), ("loz", "link_offset[2]")]:
        glasses_adapted = glasses_adapted.replace("sys->obwp[2]." + source, "object->" + target)
    glasses_model = ("        sys->obwp[2].mdl[0] = plp->mdl[sys->obwp[2].mdlver];\n"
                     "        \n        sys->obwp[2].mlwP = &sys->obwp[2].mdl[0];")
    if glasses_adapted.count(glasses_model) != 1:
        raise ValueError("glasses model4 installation seam drift")
    glasses_adapted = glasses_adapted.replace(glasses_model,
        "        if (object->model_index >= resource->model_count ||\n"
        "            resource->models[object->model_index].model.object_count != 1u ||\n"
        "            resource->models[object->model_index].skin) return RECVX_ROOM_REQUIRED;", 1)
    glasses_diff = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                         source=glasses[a:b], adapted=glasses_adapted[c:d])
                    for tag, a, b, c, d in difflib.SequenceMatcher(
                        None, glasses, glasses_adapted, autojunk=False).get_opcodes()
                    if tag != "equal"]
    inverse = glasses_adapted
    for span in reversed(glasses_diff):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]:
            raise ValueError("glasses install inverse seam drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != glasses:
        raise ValueError("glasses install inverse mismatch")
    generated_glasses = (
        "static int source_glasses_install(const RecvxPlayerResource *resource, RecvxPlayerHairObject *object)\n{\n" +
        glasses_adapted + "    return RECVX_ROOM_OK;\n}\n")
    (out / "player_hair_install.inc").write_text(notice + initializer + generated + "\n" + generated_glasses, encoding="utf-8", newline="\n")
    (out / "player_hair_install.patch").write_text("".join(difflib.unified_diff(original.splitlines(True), generated.splitlines(True), fromfile="player.c:bhSetPlayer/case0-hair", tofile="player_hair_install.inc")) + "\n" + "".join(difflib.unified_diff(init.splitlines(True), initializer.splitlines(True), fromfile="objitm.c:bhSetObject", tofile="player_hair_install.inc:init-fields")) + "\n" + "".join(difflib.unified_diff(glasses.splitlines(True), generated_glasses.splitlines(True), fromfile="player.c:bhSetPlayer/case3-glasses", tofile="player_hair_install.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_install.json").write_text(json.dumps(dict(
        upstream=pin, source="src/ps2/veronica/prog/player.c", source_raw_sha256=sha(raw),
        source_body_sha256=sha(body.encode()), source_range_sha256=sha(original.encode()),
        table_sha256=sha(table.encode()), set_reset_range_equal=True,
        adapted_range_sha256=sha(adapted.encode()), generated_sha256=sha(generated.encode()),
        complete_body=False, inverse_spans=spans, inverse_matches_source=True,
        owner="session hair scalar/link and actual resource model4; character0 only",
        initializer_source_raw_sha256=sha(init_raw), initializer_source_sha256=sha(init.encode()),
        initializer_projected_sha256=sha(projected.encode()), initializer_generated_sha256=sha(initializer.encode()),
        initializer_complete=False, initializer_exclusions=exclusions,
        initializer_inverse_spans=init_spans, initializer_inverse_matches_source=True,
        initializer_projection="existing single session scalar/root/hide and animation scale/clip/slot fields; row0 only",
        glasses=dict(source_range_sha256=sha(glasses.encode()), adapted_range_sha256=sha(glasses_adapted.encode()),
                     generated_sha256=sha(generated_glasses.encode()), inverse_spans=glasses_diff,
                     inverse_matches_source=True, set_reset_range_equal=True),
        remaining="param/aspd representation, full initializer and runtime"), indent=2) + "\n", encoding="utf-8", newline="\n")


def write_reset(out, notice, pin):
    raw = source_bytes("src/ps2/veronica/prog/objitm.c")
    body = extract(raw.replace(b"\r\n", b"\n").decode(), "bhObjClpn")
    start = body.index("            op->ct0 = 0;")
    end = body.index("            break;", start)
    init = body[start:end]
    start = body.index("                npSetMemoryL((unsigned int*)op->exp0, 0x1000, 0);")
    end = body.index("            }", start)
    # The first closing brace belongs to the history loop, not the reset gate.
    end = body.index("            }", end + 1)
    reset = body[start:end]
    parts, records = [], []
    for name, original in (("init", init), ("reset", reset)):
        adapted = original
        replacements = [
            ("npSetMemoryL((unsigned int*)op->exp0, 0x1000, 0);",
             "if (hair_exp_require(object, room, 0, error, error_size)) return RECVX_ROOM_REQUIRED;\n"
             "                memset(object->exp0, 0, 0x4000u);"),
            ("npSetMemory(op->exp3, sizeof(HAIR_WORK), 0);",
             "if (hair_exp_require(object, room, 1, error, error_size)) return RECVX_ROOM_REQUIRED;\n"
             "                memset(object->exp3, 0, sizeof(*object->exp3));"),
            ("p3p = (NJS_POINT3*)op->exp0;",
             "if (hair_exp_require(object, room, 0, error, error_size)) return RECVX_ROOM_REQUIRED;\n"
             "                p3p = object->exp0->history;"),
            ("op->xn", "object->chain.filtered[0]"),
            ("op->yn", "object->chain.filtered[1]"),
            ("op->zn", "object->chain.filtered[2]"),
            ("op->gpx", "object->global_position[0]"),
            ("op->gpy", "object->global_position[1]"),
            ("op->gpz", "object->global_position[2]"),
            ("op->spd", "object->chain.speed"),
            ("op->mode0", "object->mode"),
        ]
        replacements += [(f"op->ct{i}", f"object->animation.counters[{i}]") for i in range(4)]
        replacements += [(f"p3p->{axis}", f"(*p3p)[{i}]") for i, axis in enumerate("xyz")]
        for before, after in replacements:
            if before in adapted:
                adapted = adapted.replace(before, after)
        if re.search(r"\bop->|NJS_POINT3|npSetMemory", adapted):
            raise ValueError("hair reset operand drift")
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
            if tag != "equal":
                spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                                  source=original[a:b], adapted=adapted[c:d]))
        inverse = adapted
        for span in reversed(spans):
            c, d = span["adapted_start"], span["adapted_end"]
            if inverse[c:d] != span["adapted"]:
                raise ValueError("hair reset inverse seam drift")
            inverse = inverse[:c] + span["source"] + inverse[d:]
        if inverse != original:
            raise ValueError("hair reset inverse mismatch")
        parts.append("static int source_hair_" + name + "_fields(RecvxPlayerHairObject *object,\n"
                     "    const RecvxRoomRuntimeView *room, char *error, size_t error_size)\n{\n"
                     "    int i;\n    float (*p3p)[3];\n" + adapted + "    return RECVX_ROOM_OK;\n}\n")
        sha = lambda value: hashlib.sha256(value).hexdigest()
        records.append(dict(name=name, source_range_sha256=sha(original.encode()),
                            adapted_range_sha256=sha(adapted.encode()), inverse_spans=spans,
                            inverse_matches_source=True))
    generated = "\n".join(parts)
    sha = lambda value: hashlib.sha256(value).hexdigest()
    (out / "player_hair_reset.inc").write_text(notice + generated, encoding="utf-8", newline="\n")
    (out / "player_hair_reset.patch").write_text("".join(difflib.unified_diff(
        (init + reset).splitlines(True), generated.splitlines(True),
        fromfile="objitm.c:bhObjClpn/init-reset-fields", tofile="player_hair_reset.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_reset.json").write_text(json.dumps(dict(
        upstream=pin, source="src/ps2/veronica/prog/objitm.c", source_raw_sha256=sha(raw),
        source_body_sha256=sha(body.encode()), generated_sha256=sha(generated.encode()),
        complete_body=False, ranges=records,
        caller="entered hair mode0 after flags; mode1 after parent flg2 reset-bit clear",
        owner="same animation counters/O_WRK fields, actual EXP0/EXP3; pose and pv retained",
        remaining="full initializer/caller/list and runtime"), indent=2) + "\n", encoding="utf-8", newline="\n")



def write_exp_bind(out, notice, pin):
    raw = source_bytes("src/ps2/veronica/prog/objitm.c")
    body = extract(raw.replace(b"\r\n", b"\n").decode(), "bhObjClpn")
    a = body.index("            op->flg |= 0x1000;")
    z = body.index("            op->ct0 = 0;", a)
    original = body[a:z]
    if hashlib.sha256(original.encode()).hexdigest() != '67d72287ed722b48df6ea29ce761c2afc9abadb7c28a07a2aed8cd39bb1b72ef':
        raise ValueError("hair EXP source binding range drift")
    adapted = """            object->flags |= 0x1000u;
            if (!(object->flags & 0x100000u)) {
                object->flags |= 0x100000u;
                if (!object->enemy_room) {
                    if (!player_etc || player_etc_size < 32768u || ((uintptr_t)player_etc & 31u))
                        return fail(error, error_size, "hair SYS.pletcp owner required", RECVX_ROOM_REQUIRED);
                    object->exp0 = (RecvxPlayerHairScratch *)(void *)(player_etc + 4096u);
                    object->exp3 = (RecvxPlayerHairWork *)(void *)player_etc;
                    object->exp_room_generation = 0;
                } else {
                    if (!allocate || !room || object->enemy_room != room || !room->actor_graph_generation)
                        return fail(error, error_size, "hair room EXP allocator required", RECVX_ROOM_REQUIRED);
                    object->exp_room_generation = room->actor_graph_generation;
                    object->exp0 = (RecvxPlayerHairScratch *)(void *)allocate(0x4000, 32);
                    object->exp3 = (RecvxPlayerHairWork *)(void *)allocate(0x1000, 32);
                }
            }
"""
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal":
            spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                              source=original[a:b], adapted=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]: raise ValueError("hair EXP inverse drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != original: raise ValueError("hair EXP inverse mismatch")
    generated = ("static int source_hair_exp_bind(RecvxPlayerHairObject *object,\n"
        "    const RecvxRoomRuntimeView *room, unsigned char *player_etc, size_t player_etc_size,\n"
        "    unsigned char *(*allocate)(int, int), char *error, size_t error_size)\n{\n" +
        adapted + "    return RECVX_ROOM_OK;\n}\n")
    sha = lambda value: hashlib.sha256(value).hexdigest()
    (out / "player_hair_exp.inc").write_text(notice + generated, encoding="utf-8", newline="\n")
    (out / "player_hair_exp.patch").write_text("".join(difflib.unified_diff(
        original.splitlines(True), generated.splitlines(True),
        fromfile="objitm.c:bhObjClpn/case0-exp", tofile="player_hair_exp.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_exp.json").write_text(json.dumps(dict(
        upstream=pin, source="src/ps2/veronica/prog/objitm.c", source_raw_sha256=sha(raw),
        source_body_sha256=sha(body.encode()), source_range_sha256=sha(original.encode()),
        adapted_range_sha256=sha(adapted.encode()), generated_sha256=sha(generated.encode()),
        complete_body=False, inverse_spans=spans, inverse_matches_source=True,
        owner="actual SYS.pletcp or original room allocator EXP0/EXP3; reached flags/allocation prefix",
        caller="production hair mode0 before source_hair_init_fields",
        remaining="complete initializer/caller/list and runtime"), indent=2) + "\n", encoding="utf-8", newline="\n")


def write_controller(out, notice, pin):
    raw = source_bytes("src/ps2/veronica/prog/objitm.c")
    original = extract(raw.replace(b"\r\n", b"\n").decode(), "bhObjClpn")
    begin = original.index("    if (((op->flg & 0x80))")
    adapted = original[begin:]
    a = adapted.index("            op->flg |= 0x1000;")
    z = adapted.index("            break;", a)
    case0 = """            const int bind_result = source_hair_exp_bind(object, room, player_etc,
                player_etc_size, allocate, error, error_size);
            if (bind_result) return bind_result;
            if (source_hair_init_fields(object, room, error, error_size)) return RECVX_ROOM_REQUIRED;
"""
    adapted = adapted[:a] + case0 + adapted[z:]
    a = adapted.index("            pp = (BH_PWORK*)op->lkwkp;")
    z = adapted.index("            break;", a)
    case1 = """            uint32_t flags2 = 0;
            if (object->enemy_room && (object->enemy_room->actor_graph_owner || object->enemy_identity_valid)) {
                const int result = recvx_room_actor_graph_hair_parent_flags2(object->enemy_room,
                    object->enemy_identity, &flags2, error, error_size);
                if (result) return result;
            } else {
                /* Independent callers supply their authoritative parent scalar. */
                flags2 = *parent_flags2;
                *parent_flags2 &= ~2u;
            }
            if (flags2 & 2u) {
                flags2 &= ~2u;
                if (source_hair_reset_fields(object, room, error, error_size)) return RECVX_ROOM_REQUIRED;
            }
            /* Source reset/flags precede bhCalcHair; later chain rejection
             * retains those writes and the reached motion prefix. */
            if (hair_exp_require(object, room, 1, error, error_size)) return RECVX_ROOM_REQUIRED;
            int result = source_bhCalcHair(parent->pose, parent->count, player_angles, previous_root,
                object, object->exp3, error, error_size);
            if (result) return result;
            RecvxPlayerModel const *hair = &resource->models[4];
            if (hair_exp_require(object, room, 0, error, error_size)) return RECVX_ROOM_REQUIRED;
            result = source_bhObjClpn_chain(parent->work, parent->count, object, object->exp3,
                previous_root, flags2, &object->chain, object->exp0, &object->animation.counters[0], hair->pose,
                hair->pose ? hair->model.object_count : 4u, error, error_size);
            if (result) return result;
"""
    adapted = adapted[:a] + case1 + adapted[z:]
    adapted = adapted.replace("op->flg", "object->flags").replace("op->mode0", "object->mode")
    # Case scopes preserve C declarations while retaining the source switch.
    adapted = adapted.replace("case 0:", "case 0: {").replace("case 1:", "case 1: {")
    adapted = adapted.replace("            break;", "            break;\n        }")
    signature = ("static int source_bhObjClpn(RecvxPlayerResource *resource, const RecvxRoomRuntimeView *room,\n"
        "    const RecvxPlayerHairParent *parent, const int32_t *player_angles, const float *previous_root,\n"
        "    uint32_t *parent_flags2, RecvxPlayerHairObject *object, unsigned char *player_etc,\n"
        "    size_t player_etc_size, unsigned char *(*allocate)(int, int), char *error, size_t error_size)\n{\n")
    adapted = signature + adapted[:-1] + "    return RECVX_ROOM_OK;\n}"
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal": spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                                             source=original[a:b], adapted=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]: raise ValueError("hair controller inverse drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != original: raise ValueError("hair controller inverse mismatch")
    sha = lambda value: hashlib.sha256(value).hexdigest()
    (out / "player_hair_controller.inc").write_text(notice + adapted + "\n", encoding="utf-8", newline="\n")
    (out / "player_hair_controller.patch").write_text("".join(difflib.unified_diff(original.splitlines(True),
        adapted.splitlines(True), fromfile="objitm.c:bhObjClpn", tofile="player_hair_controller.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_controller.json").write_text(json.dumps(dict(
        upstream=pin, source="src/ps2/veronica/prog/objitm.c", source_raw_sha256=sha(raw),
        source_body_sha256=sha(original.encode()), adapted_sha256=sha(adapted.encode()),
        inverse_spans=spans, inverse_matches_source=True, complete_body=False,
        coverage="source outer gate/switch plus previously adopted exp/init/reset/motion/chain ranges",
        helper_ranges=["player_hair_exp.json", "player_hair_reset.json", "player_hair_motion.json", "player_hair_chain.json"],
        caller="actual Game hair tick after backup/link/ActionWeapon and before alpha/model",
        owner="actual EXP0/EXP3, session O_WRK fields, source parent flags2 and actual model4 pose",
        registration="existing adopted ranges composed; no new body or historical reconciliation",
        remaining="full ObjItm caller/list, initializer, wall, enemy EXP reinstallation and runtime"), indent=2) + "\n", encoding="utf-8", newline="\n")

def main():
    pin = source_pin()
    raw = source_bytes("src/ps2/veronica/prog/player.c")
    original = extract(raw.replace(b"\r\n", b"\n").decode(), "bhCalcHair")
    adapted = original
    replacements = [
        ("void bhCalcHair(O_WRK* op, BH_PWORK* pp)",
         "static int source_bhCalcHair(const RecvxRoomObjectPose *pose, uint32_t count,\n"
         "    const int32_t parent_angles[3], const float anchor[16],\n"
         "    const RecvxPlayerHairObject *object, RecvxPlayerHairWork *hair, char *error, size_t error_size)"),
        ("    HAIR_WORK* hair; ", "    float matrix[16];\n    int32_t root_angle, node_angle;"),
        ("    NJS_POINT3 ps;", "    float ps[3];"),
        ("    hair = (HAIR_WORK*)op->exp3;", "    /* The caller lends the sole session hair motion owner. */"),
        ("    ax = pp->ax + pp->mlwP->objP[0].ang[0];",
         '    if (hair_motion_angle(pose,count,parent_angles,object,UINT32_MAX,0u,&root_angle) ||\n'
         '        hair_motion_angle(pose,count,parent_angles,object,0u,0u,&node_angle))\n'
         '        return fail(error,error_size,"hair source parent angle required",RECVX_ROOM_REQUIRED);\n'
         '    ax = (int16_t)hair_angle((int64_t)root_angle + node_angle);'),
        ("    ay = pp->ay + pp->mlwP->objP[0].ang[1];",
         '    if (hair_motion_angle(pose,count,parent_angles,object,UINT32_MAX,1u,&root_angle) ||\n'
         '        hair_motion_angle(pose,count,parent_angles,object,0u,1u,&node_angle))\n'
         '        return fail(error,error_size,"hair source parent angle required",RECVX_ROOM_REQUIRED);\n'
         '    ay = (int16_t)hair_angle((int64_t)root_angle + node_angle);'),
        ("    az = pp->az + pp->mlwP->objP[0].ang[2];",
         '    if (hair_motion_angle(pose,count,parent_angles,object,UINT32_MAX,2u,&root_angle) ||\n'
         '        hair_motion_angle(pose,count,parent_angles,object,0u,2u,&node_angle))\n'
         '        return fail(error,error_size,"hair source parent angle required",RECVX_ROOM_REQUIRED);\n'
         '    az = (int16_t)hair_angle((int64_t)root_angle + node_angle);'),
    ]
    for node in range(1, 6):
        for axis, angle in enumerate(("ax", "ay", "az")):
            replacements.append((f"    {angle} += pp->mlwP->objP[{node}].ang[{axis}];",
                                 f'    if (hair_motion_angle(pose,count,parent_angles,object,{node}u,{axis}u,&node_angle))\n'
                                 '        return fail(error,error_size,"hair source parent angle required",RECVX_ROOM_REQUIRED);\n'
                                 f'    {angle} = (int16_t)hair_angle((int64_t){angle} + node_angle);'))
    replacements += [
        ("    hair->ox = op->mlwP->owP->mtx[12];",
         '    if (!anchor) return fail(error, error_size, "hair motion root missing", RECVX_ROOM_REQUIRED);\n'
         '    hair->ox = anchor[12];'),
        ("op->mlwP->owP->mtx[13]", "anchor[13]"),
        ("op->mlwP->owP->mtx[14]", "anchor[14]"),
        ("    njUnitMatrix(NULL);", "    memset(matrix, 0, sizeof(matrix));\n    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1;"),
        ("    njRotateY(NULL, -ay);", "    hair_rotate(matrix, 2, 0, -(int)ay);"),
        ("    njRotateX(NULL, -ax);", "    hair_rotate(matrix, 1, 2, -(int)ax);"),
        ("    njRotateZ(NULL, -az);", "    hair_rotate(matrix, 0, 1, -(int)az);"),
        ("    njCalcPoint(NULL, &ps, (NJS_POINT3*)&hair->spx);",
         "    for (unsigned axis = 0; axis < 3u; ++axis)\n"
         "        hair->velocity[axis] = ps[0] * matrix[axis] + ps[1] * matrix[4u + axis] + ps[2] * matrix[8u + axis];"),
    ]
    # Long names first prevents short-name prefix collisions. Each source read
    # and write remains in place; every short assignment explicitly wraps.
    for prefix, field in [("axb", "previous_angles[0]"), ("ayb", "previous_angles[1]"),
                          ("azb", "previous_angles[2]"), ("ax", "angles[0]"),
                          ("ay", "angles[1]"), ("az", "angles[2]"),
                          ("oxb", "previous_position[0]"), ("oyb", "previous_position[1]"),
                          ("ozb", "previous_position[2]"), ("ox", "position[0]"),
                          ("oy", "position[1]"), ("oz", "position[2]"),
                          ("spx", "velocity[0]"), ("spy", "velocity[1]"), ("spz", "velocity[2]")]:
        replacements.append(("hair->" + prefix, "hair->" + field))
    replacements += [("ps.x", "ps[0]"), ("ps.y", "ps[1]"), ("ps.z", "ps[2]")]
    for before, after in replacements:
        if before not in adapted:
            raise ValueError("Hair motion operand drift: " + before)
        adapted = adapted.replace(before, after)
    # Reject a nonfinite reached velocity before source clamps can hide it.
    mark = "    if (hair->velocity[0] > 1.0f)"
    guard = ('    for (unsigned axis = 0; axis < 3u; ++axis)\n'
             '        if (!isfinite(hair->velocity[axis]))\n'
             '            return fail(error, error_size, "hair motion overflow", RECVX_ROOM_BAD_ARGUMENT);\n\n')
    adapted = adapted.replace(mark, guard + mark, 1)
    adapted = adapted[:-1] + "    return RECVX_ROOM_OK;\n}"
    if re.search(r"\b(?:op|pp)->|HAIR_WORK|NJS_POINT3|nj(?:Unit|Rotate|Calc)", adapted):
        raise ValueError("Unmapped hair motion owner/service")
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, original, adapted, autojunk=False).get_opcodes():
        if tag != "equal":
            spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                              source=original[a:b], adapted=adapted[c:d]))
    inverse = adapted
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]:
            raise ValueError("Hair motion inverse seam drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != original:
        raise ValueError("Hair motion inverse mismatch")
    sha = lambda value: hashlib.sha256(value).hexdigest()
    notice = "/* Pinned recvx-decomp " + pin + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "*/\n"
    write_chain(WORKSPACE / "source/build/generated", notice, pin)
    write_install(WORKSPACE / "source/build/generated", notice, pin)
    write_reset(WORKSPACE / "source/build/generated", notice, pin)
    write_exp_bind(WORKSPACE / "source/build/generated", notice, pin)
    write_controller(WORKSPACE / "source/build/generated", notice, pin)
    out = WORKSPACE / "source/build/generated"
    (out / "player_hair_motion.inc").write_text(notice + adapted + "\n", encoding="utf-8", newline="\n")
    (out / "player_hair_motion.patch").write_text("".join(difflib.unified_diff(original.splitlines(True), adapted.splitlines(True), fromfile="player.c:bhCalcHair", tofile="player_hair_motion.inc")), encoding="utf-8", newline="\n")
    (out / "player_hair_motion.json").write_text(json.dumps(dict(
        id="FRAME-EQUIPMENT-HAIR-MOTION-01", upstream=pin, source="src/ps2/veronica/prog/player.c",
        source_raw_sha256=sha(raw), source_sha256=sha(original.encode()), adapted_sha256=sha(adapted.encode()),
        complete_body=True, inverse_spans=spans, inverse_matches_source=True,
        caller="existing hair object tick -> source_bhCalcHair -> existing chain",
        owner="sole reached EXP3 HAIR_WORK; standalone facade retains isolated publication",
        registration="historical hair adoption reconciliation required; no cumulative B/P adjustment",
        remaining="full bhObjClpn/EXP/model4, source previous-root timing, original matrix/VU rounding and runtime"), indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
