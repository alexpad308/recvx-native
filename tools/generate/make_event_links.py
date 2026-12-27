"""Run pinned event scalar setters over the existing room entity owners."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract


def hand_motion_sources(common, player=False):
    functions, records, patches = [], [], []
    for selector in ((24, 34) if player else (24, 34, 25, 35)):
        start = re.search(r"^        case " + str(selector) + r":\n", common, re.M).start()
        # Find the next top-level case rather than nested control/rate cases.
        end = re.search(r"^        case \d+:", common[start + 20:], re.M)
        old = common[start:start + 20 + end.start()]
        body = old[old.index("            unsigned int v0;"):old.index("            switch(v0)")]
        # Installed hands are ID1210. Player ID1 must instead stop at each
        # authored child access, preserving parent writes and cursor prefix.
        if selector in (25, 35):
            # Keep the authored rate/cursor prefix before control1 reaches
            # its unavailable SYS.emtp[work->id] bank read.
            body = body[:body.index("                case 1:", body.index("            switch (*bhScePtr)"))]
        adapted = body
        if selector in (25, 35):
            adapted += ("                case 1: return UINT32_MAX - 1u; /* Reached enemy bank read. */\n"
                        "            }\n")
        needle = "if (bhCetask->work->id == 0x1)"
        removed = []
        while needle in adapted:
            a = adapted.index(needle)
            begin = adapted.index("{", a)
            depth, end_block = 1, begin + 1
            while depth:
                if adapted[end_block] == "{": depth += 1
                elif adapted[end_block] == "}": depth -= 1
                end_block += 1
            removed.append(adapted[a:end_block])
            replacement = "if (motion->id == 1u) return UINT32_MAX - 2u;" if player else ""
            adapted = adapted[:a] + replacement + adapted[end_block:]
        adapted = adapted.replace("            bhCetask->work->mnwP = sys->rmthp;\n", "")
        if selector in (25, 35):
            adapted = adapted.replace("bhCetask->work->mnwP = (MN_WORK*)sys->plmthp;",
                                      "motion->motion_bank = player_bank;")
        adapted = adapted.replace("*(unsigned char *)&bhCetask->work->mtn_no = t1;",
            "motion->motion_number = (motion->motion_number & ~0xffu) | (uint8_t)t1;")
        fields = {"mtn_add":"motion_add", "mtn_md":"motion_mode", "mtn_no":"motion_number",
            "hokan_rate":"interpolation_rate", "hokan_count":"interpolation_count",
            "frm_no":"frame", "frm_mode":"frame_mode", "ct0":"counters[0]",
            "ct1":"counters[1]", "ct2":"counters[2]", "mode1":"mode[1]",
            "mode2":"mode[2]", "mode3":"mode[3]"}
        adapted = adapted.replace("bhCetask->work->mode0", "(*mode0)")
        for source_field, field in fields.items():
            adapted = adapted.replace("bhCetask->work->" + source_field, "motion->" + field)
        adapted = adapted.replace("*(unsigned short *)bhScePtr << 0x10",
            "event_hand_frame_bits(bhScePtr)")
        adapted = adapted.replace("bhScePtr", "(*cursor)").replace("false", "0").replace("true", "1")
        adapted = adapted.replace("motion->mode[1] = t1;", "motion->mode[1] = (uint8_t)t1;")
        for counter in (0, 1, 2):
            adapted = adapted.replace("motion->counters[" + str(counter) + "] = t1;",
                "motion->counters[" + str(counter) + "] = (int32_t)t1;")
        # The borrowing caller admits controls0..3. An explicit impossible-path
        # rejection keeps MSVC definite-assignment analysis honest.
        tail = adapted.rfind("            }")
        adapted = adapted[:tail] + "                default: return UINT32_MAX;\n" + adapted[tail:]
        if any(token in adapted for token in ("bhCetask", "sys->", "BH_PWORK", "unsigned short *")):
            raise ValueError("Unmapped hand motion owner")
        generated = ("static inline unsigned source_" + ("PlayerCommon" if player else "HandCommon") + str(selector) +
            "(const unsigned char **cursor, RecvxRoomActorState *motion, uint8_t *mode0" +
            (", const RecvxRoomMotionBank *player_bank" if selector in (25, 35) else "") + ")\n{\n" +
            adapted + "    return v0;\n}\n")
        generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(a=body, b=generated, autojunk=False).get_opcodes():
            if tag != "equal":
                spans.append({"source_start":a,"source_end":b,"adapted_start":c,"adapted_end":d,
                    "source":body[a:b],"adapted":generated[c:d]})
        inverse = generated
        for span in reversed(spans):
            c, d = span["adapted_start"], span["adapted_end"]
            if inverse[c:d] != span["adapted"]: raise ValueError("Hand motion inverse drift")
            inverse = inverse[:c] + span["source"] + inverse[d:]
        if inverse != body: raise ValueError("Hand motion source prefix mismatch")
        functions.append(generated)
        records.append({"function":"Common_controll/case"+str(selector),"complete":False,
            "player_reached_id1":player,
            "source_case_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "source_range_sha256":hashlib.sha256(body.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(generated.encode()).hexdigest(),
            "inverse_matches_source_range":True,"adaptation_spans":spans,
            "id1_branches_required" if player else "excluded_id1_branches":removed,"caller":("Event player Common24/34 control0; ID1 child required at authored access" if player else "Event installed hands0/1 or hair2, control0; control1 rate prefix then required" if selector in (25, 35) else "Event installed hands0/1 ID1210, controls0..3"),
            "owner":("current player motion; unavailable ID1 EXP1 child never skipped" if player else "same session hand motion; mode0 borrows actual ActionWeapon field"),
            "boundary":("case0 stores actual player bank; case1 rejects at enemy bank read after rate/cursor prefix" if selector in (25, 35) else "caller publishes room bank first and performs selected services afterwards")})
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),
            fromfile="event.c:Common"+str(selector)+".scalar-prefix",tofile="event_common_type.h:HandCommon"+str(selector)))
    helper = """static inline int32_t event_hand_frame_bits(const unsigned char *p)
{
    const uint32_t bits = ((uint32_t)p[0] | (uint32_t)p[1] << 8) << 16;
    int32_t frame;
    memcpy(&frame, &bits, sizeof(frame));
    return frame;
}
"""
    return ("" if player else helper) + "\n".join(functions), records, "".join(patches)


def equipment_angle_reader(common):
    start = common.index("        case 49:")
    end = common.index("        case 25:", start)
    original = common[start:end]
    body = original[original.index("            bhScePtr++;"):original.rindex("        }")]
    adapted = body.replace("bhScePtr", "(*cursor)")
    adapted = adapted.replace("bhCetask->ian", "points").replace("bhCetask->model_cno", "node")
    for i, axis in enumerate(("ax", "ay", "az")):
        before = "*(short *)&bhCetask->work->" + axis
        if before not in adapted:
            raise ValueError("Common49 root read drift")
        adapted = adapted.replace(before, "event_common_angle_low(root[" + str(i) + "])")
        adapted = adapted.replace("*(short *)&objP->ang[" + str(i) + "]",
                                  "event_common_angle_low(angles[" + str(i) + "])")
    adapted = adapted.replace("                NJS_CNK_OBJECT* objP;", "                const int32_t *angles = NULL;")
    before = "                objP = bhCetask->work->mdl->objP;\n                objP += node;"
    if before not in adapted:
        raise ValueError("Common49 selected model seam drift")
    adapted = adapted.replace(before,
        "                const int result = select(context, node, &angles);\n"
        "                if (result) return result;\n"
        "                if (!angles) return -2;", 1)
    if any(token in adapted for token in ("bhCetask", "objP", "NJS_CNK_OBJECT")):
        raise ValueError("Common49 unmapped source operand")
    generated = ("static inline int source_EquipmentCommon49(const unsigned char **cursor,\n"
        "    const int32_t root[3], unsigned node, float points[4][3],\n"
        "    int (*select)(void *, unsigned, const int32_t **), void *context)\n{\n"
        "    int v0, v1;\n" + adapted + "    return 0;\n}\n")
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
        if tag != "equal":
            spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                              source=body[a:b], adapted=generated[c:d]))
    inverse = generated
    for span in reversed(spans):
        c, d = span["adapted_start"], span["adapted_end"]
        if inverse[c:d] != span["adapted"]:
            raise ValueError("Common49 inverse seam drift")
        inverse = inverse[:c] + span["source"] + inverse[d:]
    if inverse != body:
        raise ValueError("Common49 inverse mismatch")
    low = ("static inline int16_t event_common_angle_low(int32_t angle)\n{\n"
           "    uint16_t bits = (uint16_t)(uint32_t)angle;\n    int16_t value;\n"
           "    memcpy(&value, &bits, sizeof(value));\n    return value;\n}\n")
    record = dict(function="Common_controll/case49", complete=False,
                  source_case_sha256=hashlib.sha256(original.encode()).hexdigest(),
                  source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),
                  generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
                  inverse_spans=spans, inverse_matches_source_range=True,
                  owner="task angle_points; real session root then selected mdl pose, source low signed half")
    patch = "".join(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
                    fromfile="event.c:Common49", tofile="event_common_type.h:EquipmentCommon49"))
    return low + generated, record, patch


def equipment_interpolation(common):
    functions, records, patches = [], [], []
    for selector in (28, 29, 30, 31, 32, 33, 43, 44, 45):
        start = re.search(r"^        case " + str(selector) + r":\n", common, re.M).start()
        match = re.search(r"^        case \d+:", common[start + 20:], re.M)
        original = common[start:start + 20 + match.start()]
        a = original.index("            float ")
        z = original.rindex("        }")
        body = original[a:z]
        adapted = body.replace("bhScePtr", "(*cursor)")
        adapted = adapted.replace("bhCetask->ips", "positions").replace("bhCetask->ian", "angles")
        adapted = adapted.replace("bhCetask->cnt3", "total").replace("bhCetask->cnt2", "count")
        adapted = adapted.replace("1.0f / total * count", "1.0f / (float)total * (float)count")
        adapted = adapted.replace("bhCetask->model_cno", "node")
        adapted = re.sub(r"njOverhauserSpline\((\w+\[0\]),ans,0,", r"recvx_room_overhauser_spline(\1,ans,", adapted)
        adapted = re.sub(r"njLinear\((\w+\[\w+\]),ans,0,", r"event_equipment_linear(\1,ans,", adapted)
        adapted = adapted.replace("NJS_CNK_OBJECT* objP;", "RecvxRoomObjectPose* objP;")
        before = "                objP = bhCetask->work->mdl->objP;\n                objP += node;"
        if before not in adapted:
            raise ValueError("equipment interpolation selected-node drift")
        adapted = adapted.replace(before,
            "                result = select(context, node, &objP);\n"
            "                if (result) return result;")
        for axis, field in enumerate(("px", "py", "pz", "ax", "ay", "az")):
            pattern = r"bhCetask->work->" + field + r" = ([^;]+);"
            adapted = re.sub(pattern, lambda m: "result = store(context, " + str(axis % 3) + "u, " +
                str(int(axis >= 3)) + "u, " + m[1] + ");\n" +
                "                    if (result) return result;", adapted)
        adapted = adapted.replace("objP->pos", "objP->position").replace("objP->ang", "objP->angles")
        # Conversion validation stays at each reached store, preserving earlier axes.
        lines = []
        for line in adapted.splitlines(True):
            if re.search(r"objP->(?:position|angles)\[", line):
                value = line.split(" = ", 1)[1].split(";", 1)[0]
                indent = re.match(r" *", line)[0]
                angle = "objP->angles" in line
                lines.append(indent + "if (!isfinite(" + value + ")" +
                    (" || (double)(" + value + ") < -2147483648.0 || (double)(" + value + ") >= 2147483648.0" if angle else "") +
                    ") return -1;\n")
                if angle:
                    line = line.replace(" = " + value + ";", " = (int32_t)(" + value + ");")
            lines.append(line)
        adapted = "".join(lines)
        adapted = re.sub(r"(?m)^( +)result = store([^\n]+)\n +if \(result\) return result;", r"\1result = store\2\n\1if (result) return result;", adapted)
        if any(token in adapted for token in ("bhCetask", "NJS_CNK_OBJECT", "njLinear", "njOverhauser")):
            raise ValueError("equipment interpolation unmapped source")
        generated = ("static inline int source_EquipmentCommon" + str(selector) + "(const unsigned char **cursor,\n"
            "    const float positions[4][3], const float angles[4][3], int count, int total, unsigned node,\n"
            "    int (*store)(void *, unsigned, unsigned, float),\n"
            "    int (*select)(void *, unsigned, RecvxRoomObjectPose **), void *context)\n{\n"
            "    int result;\n    (void)positions; (void)angles;\n" + adapted + "    return 0;\n}\n")
        generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
            if tag != "equal":
                spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                                  source=body[a:b], adapted=generated[c:d]))
        inverse = generated
        for span in reversed(spans):
            c, d = span["adapted_start"], span["adapted_end"]
            if inverse[c:d] != span["adapted"]:
                raise ValueError("equipment interpolation inverse drift")
            inverse = inverse[:c] + span["source"] + inverse[d:]
        if inverse != body:
            raise ValueError("equipment interpolation inverse mismatch")
        functions.append(generated)
        records.append(dict(function="Common_controll/case" + str(selector), complete=False,
            source_case_sha256=hashlib.sha256(original.encode()).hexdigest(),
            source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
            inverse_spans=spans, inverse_matches_source_range=True))
        patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
            fromfile="event.c:Common" + str(selector), tofile="event_common_type.h:EquipmentCommon" + str(selector)))
    linear = ("static inline void event_equipment_linear(const float *points, float answer[3], float frame)\n{\n"
              "    for (unsigned axis = 0; axis < 3u; ++axis)\n"
              "        answer[axis] = points[axis] + (points[3u + axis] - points[axis]) * frame;\n}\n")
    return linear + "\n".join(functions), records, "".join(patches)


def equipment_node_writers(common):
    functions, records, patches = [], [], []
    for selector in (19, 22):
        start = re.search(r"^        case " + str(selector) + r":\n", common, re.M).start()
        match = re.search(r"^        case \d+:", common[start + 20:], re.M)
        original = common[start:start + 20 + match.start()]
        body = original[original.index("            NJS_CNK_OBJECT*"):original.rindex("        }")]
        adapted = re.sub(r"            NJS_CNK_OBJECT\* objP; *\n", "", body)
        adapted = adapted.replace("            objP = bhCetask->work->mdl->objP;\n            objP += bhCetask->model_cno;", "            /* Actual selected mdl pose is borrowed by the caller here. */")
        adapted = adapted.replace("bhCetask->", "task->").replace("bhScePtr", "(*cursor)")
        adapted = adapted.replace("objP->pos", "pose->position").replace("objP->ang", "pose->angles")
        adapted = adapted.replace("*(unsigned short *)(*cursor)", "(float)event_equipment_read16(*cursor)")
        if selector == 19:
            adapted = re.sub(r"pose->angles\[(\d)\] ([+-])= (task->add[a-z]+);",
                lambda m: "event_equipment_angle_delta(&pose->angles[" + m[1] + "], " + m[3] + ", " + str(int(m[2] == '-')) + "u);", adapted)
            lines = []
            for line in adapted.splitlines(True):
                m = re.search(r"(pose->position\[\d\]) ([+-])= (task->add[a-z]+);", line)
                if m:
                    indent = re.match(r" *", line)[0]
                    lines.append(indent + "if (!isfinite(" + m[1] + " " + m[2] + " " + m[3] + ")) return -1;\n")
                lines.append(line)
            adapted = "".join(lines)
        if any(token in adapted for token in ("bhCetask", "bhScePtr", "objP", "NJS_CNK_OBJECT")):
            raise ValueError("equipment node writer source seam drift")
        generated = ("static inline int source_EquipmentCommon" + str(selector) + "(const unsigned char **cursor,\n"
            "    const RecvxEventTask *task, RecvxRoomObjectPose *pose)\n{\n" + adapted + "    return 0;\n}\n")
        generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
            if tag != "equal":spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=body[a:b], adapted=generated[c:d]))
        inverse = generated
        for span in reversed(spans):
            c,d=span['adapted_start'],span['adapted_end']
            if inverse[c:d] != span['adapted']:raise ValueError('node writer inverse drift')
            inverse=inverse[:c]+span['source']+inverse[d:]
        if inverse != body:raise ValueError('node writer inverse mismatch')
        functions.append(generated)
        records.append(dict(function='Common_controll/case'+str(selector), complete=False,
            source_case_sha256=hashlib.sha256(original.encode()).hexdigest(),source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),inverse_spans=spans,inverse_matches_source_range=True))
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Common'+str(selector),tofile='event_common_type.h:EquipmentCommon'+str(selector)))
    wrap = ("static inline unsigned event_equipment_read16(const unsigned char *p)\n{\n"
        "    return (unsigned)p[0] | (unsigned)p[1] << 8;\n}\n"
        "static inline void event_equipment_angle_delta(int32_t *angle, int32_t delta, unsigned subtract)\n{\n"
        "    uint32_t bits = (uint32_t)*angle;\n    bits = subtract ? bits - (uint32_t)delta : bits + (uint32_t)delta;\n"
        "    memcpy(angle, &bits, sizeof(bits));\n}\n")
    return wrap + "\n".join(functions), records, "".join(patches)


def enemy_node_writers(common):
    functions, records, patches = [], [], []
    for selector in (8, 9, 17, 18, 36):
        start = re.search(r"^        case " + str(selector) + r":\n", common, re.M).start()
        match = re.search(r"^        case \d+:", common[start + 20:], re.M)
        original = common[start:start + 20 + match.start()]
        if selector == 36:
            body = original[original.index("            bhCetask"):original.index("        break;")]
        else:
            body = original[original.index("            int v1;" if selector == 9 else "            NJS_CNK_OBJECT*"):original.rindex("        }")]
        adapted = re.sub(r"            NJS_CNK_OBJECT\* objP; *\n", "", body)
        adapted = adapted.replace("            objP = bhCetask->work->mdl->objP;\n            objP += bhCetask->model_cno;", "")
        adapted = adapted.replace("bhCetask->work->mlwP->objP->pos", "position")
        adapted = adapted.replace("objP->pos", "position").replace("objP->ang", "angles")
        adapted = adapted.replace("bhCetask->", "task->").replace("bhScePtr", "(*cursor)")
        adapted = adapted.replace("*(unsigned short *)(*cursor)", "event_equipment_read16(*cursor)")
        adapted = re.sub(r"(angles\[\d\] = )v1 \* 182.04445f;", r"\1(int)(v1 * 182.04445f);", adapted)
        if selector == 18:
            adapted = re.sub(r"angles\[(\d)\] ([+-])= (task->add[a-z]+);",
                lambda m: "event_equipment_angle_delta(&angles[" + m[1] + "], " + m[3] + ", " + str(int(m[2] == '-')) + "u);", adapted)
        if any(token in adapted for token in ("bhCetask", "bhScePtr", "objP", "NJS_CNK_OBJECT")):
            raise ValueError("enemy node writer source seam drift")
        generated = ("static inline void source_EnemyNodeCommon" + str(selector) + "(const unsigned char **cursor,\n" +
            ("    const RecvxEventTask *task, " if selector != 36 else "    ") +
            ("int angles[3]" if selector in (9, 18) else "float position[3]") + ")\n{\n" + adapted + "}\n")
        generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
            if tag != "equal":spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=body[a:b], adapted=generated[c:d]))
        inverse = generated
        for span in reversed(spans):
            c, d = span['adapted_start'], span['adapted_end']
            if inverse[c:d] != span['adapted']:raise ValueError('enemy node writer inverse drift')
            inverse = inverse[:c] + span['source'] + inverse[d:]
        if inverse != body:raise ValueError('enemy node writer inverse mismatch')
        functions.append(generated)
        records.append(dict(function='Common_controll/case'+str(selector), complete=False,
            source_case_sha256=hashlib.sha256(original.encode()).hexdigest(), source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(generated.encode()).hexdigest(), inverse_spans=spans, inverse_matches_source_range=True,
            owner='actual mdl[0] node for 8/9/17/18; actual mlwP root for 36; no O_WORK/model evaluation'))
        patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True), fromfile='event.c:Common'+str(selector), tofile='event_common_type.h:EnemyNodeCommon'+str(selector)))
    return "\n".join(functions), records, "".join(patches)


def equipment_frame_path(common):
    functions, records, patches = [], [], []
    for selector in (40, 52):
        start = re.search(r"^        case " + str(selector) + r":\n", common, re.M).start()
        match = re.search(r"^        case \d+:", common[start + 20:], re.M)
        original = common[start:start + 20 + match.start()]
        body = original[original.index("            int v0;"):original.rindex("        }")]
        adapted = body.replace("bhScePtr", "(*cursor)")
        if selector == 40:
            a=adapted.index('            if (bhCetask->work->id == 0x1)');z=adapted.index('            (*cursor) += 2;',a)
            adapted=adapted[:a]+adapted[z:]
            adapted=adapted.replace('*(unsigned short *)(*cursor)', 'event_equipment_read16(*cursor)')
            adapted=adapted.replace('bhCetask->work->frm_no = v0 << 0x10;', 'motion->frame = event_hand_frame_bits(*cursor);')
            # Original local v0 remains a real LE16 read; avoid unused-variable warning.
            adapted=adapted.replace('motion->frame = event_hand_frame_bits(*cursor);', 'const uint32_t bits = (uint32_t)v0 << 16;\n            memcpy(&motion->frame, &bits, sizeof(bits));')
            signature='RecvxRoomActorState *motion'
        else:
            adapted=adapted.replace('            POS* e_posp;', '            const RecvxRoomPositionView *e_posp;\n            const float *root;')
            adapted=adapted.replace('e_posp = rom->posp;\n            e_posp += sys->evt_posno[v0];', 'const int result = select(context, (unsigned)v0, &e_posp, &root);\n            if (result) return result;')
            adapted=adapted.replace('bhCetask->ips','points')
            for i,field in enumerate(('px','py','pz')):adapted=adapted.replace('bhCetask->work->'+field,'root['+str(i)+']')
            for a,c in [('px','x'),('py','y'),('pz','z')]:adapted=adapted.replace('e_posp->'+a,'e_posp->'+c)
            signature='float points[4][3],\n    int (*select)(void *, unsigned, const RecvxRoomPositionView **, const float **), void *context'
        if any(t in adapted for t in ('bhCetask','rom->','sys->','POS*')):raise ValueError('frame/path seam drift')
        generated=('static inline int source_EquipmentCommon'+str(selector)+'(const unsigned char **cursor,\n    '+signature+')\n{\n'+adapted+'    return 0;\n}\n')
        generated='\n'.join(line.rstrip() for line in generated.splitlines())+'\n'
        spans = []
        for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
            if tag != "equal":spans.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=body[a:b], adapted=generated[c:d]))
        inverse = generated
        for span in reversed(spans):
            c,d=span['adapted_start'],span['adapted_end']
            if inverse[c:d] != span['adapted']:raise ValueError('node writer inverse drift')
            inverse=inverse[:c]+span['source']+inverse[d:]
        if inverse != body:raise ValueError('node writer inverse mismatch')
        functions.append(generated)
        records.append(dict(function='Common_controll/case'+str(selector), complete=False,
            source_case_sha256=hashlib.sha256(original.encode()).hexdigest(),source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),inverse_spans=spans,inverse_matches_source_range=True))
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Common'+str(selector),tofile='event_common_type.h:EquipmentCommon'+str(selector)))
    return "\n".join(functions), records, "".join(patches)


def equipment_link_fields(original):
    player = extract(original, "bhObjLinkSetPly")
    start = player.index("    sys->obwp[v0].lkono = v1;")
    end = player.index("    return 1;", start)
    body = player[start:end]
    adapted = body.replace("sys->obwp[v0].lkono = v1;", "*link_node = node;")
    adapted = adapted.replace("sys->obwp[v0].flg", "(*flags)")
    adapted = adapted.replace("if (v1 == 0)", "if (detach == 0)")
    import re
    adapted = re.sub(r"    bhScePtr(?:\+\+| \+= 2);[^\n]*\n", "", adapted)
    adapted = adapted.replace("    v1 = *bhScePtr;", "")
    for axis, field, bit in ((0, "lox", 1), (1, "loy", 2), (2, "loz", 4)):
        pattern = (r"    if \(\(v1 & 0x" + str(bit) + r"\)\)\s*\{.*?sys->obwp\[v0\]\." + field +
                   r" = .*?;\s*\}\s*else\s*\{.*?sys->obwp\[v0\]\." + field + r" = .*?;\s*\}")
        adapted, count = re.subn(pattern, "    offset[" + str(axis) + "] = values[" + str(axis) + "];", adapted, flags=re.S)
        if count != 1: raise ValueError("Equipment link offset source seam drift")
    if any(t in adapted for t in ("bhScePtr", "sys->", "v1", "unsigned short")):
        raise ValueError("Equipment link field source seam drift")
    generated = ("static inline void source_EquipmentLinkFields(uint32_t *flags, uint32_t *link_node,\n"
                 "    float offset[3], unsigned node, unsigned detach, const float values[3])\n{\n" + adapted + "}\n")
    generated = "\n".join(line.rstrip() for line in generated.splitlines() if line.strip()) + "\n"
    spans = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes():
        if tag != "equal": spans.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=body[a:b],adapted=generated[c:d]))
    inverse=generated
    for span in reversed(spans):
        c,d=span['adapted_start'],span['adapted_end']
        if inverse[c:d] != span['adapted']:raise ValueError('Equipment link inverse seam drift')
        inverse=inverse[:c]+span['source']+inverse[d:]
    if inverse != body:raise ValueError('Equipment link inverse mismatch')
    # Enemy setter has exactly the same scalar suffix after its parent write.
    enemy=extract(original,'bhObjLinkSet')
    enemy_tail=enemy[enemy.index('    sys->obwp[v1].lkono = v2;'):enemy.index('    return 1;')]
    normalized=enemy_tail.replace('sys->obwp[v1]','sys->obwp[v0]').replace('v2','v1')
    if normalized.split() != body.split():raise ValueError('Equipment player/enemy scalar tails diverged')
    record=dict(function='bhObjLinkSetPly/bhObjLinkSet scalar suffix',complete=False,
        source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        inverse_matches_source_range=True,inverse_spans=spans,enemy_suffix_matches_player=True,
        caller='four installed hands/hair setters after real parent identity admission',
        owner='borrow actual session flags/node/offset; parent binding precedes scalar suffix',
        boundary='input cursor and signed LE16 offset decoder remain in Event; no parent joint/model read')
    patch=''.join(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:bhObjLinkSetPly.scalar-suffix',tofile='equipment_link_fields.h:source_EquipmentLinkFields'))
    return generated,record,patch


def equipment_task_operands(common):
    functions, records, patches = [], [], []
    labels = {5:'0x5',6:'0x6',12:'0xC',13:'0xD',26:'26',27:'27'}
    for selector,label in labels.items():
        start=re.search(r'^        case '+label+':',common,re.M).start()
        match=re.search(r'^        case ',common[start+20:],re.M)
        if not match:raise ValueError('Equipment task next case absent')
        original=common[start:start+20+match.start()]
        if selector in (5,12,13):
            body=original[original.index('            bhScePtr++;'):original.index('        break;')]
            declarations=''
        else:
            start_body=original.index('bhScePtr++;')
            line=original.rfind('\n',0,start_body)+1
            body=original[line:original.rindex('        }')]
            declarations='    unsigned int v0;\n' if selector==6 else ('    int v0, v1;\n' if selector==26 else '    int v0, v1, v2;\n')
        adapted=body.replace('bhScePtr','(*cursor)').replace('bhCetask->','task->')
        adapted=adapted.replace('task->ips','task->position_points').replace('task->ian','task->angle_points')
        adapted=adapted.replace('*(unsigned short *)(*cursor)','event_equipment_read16(*cursor)')
        # The source signed byte-degree values are exact in float. Make the
        # existing int-to-float projection explicit for MSVC /W4 /WX.
        if selector==6:
            adapted=adapted.replace('v0 * (65536.0f / 360.0f)','(float)v0 * (65536.0f / 360.0f)')
        if selector==27:
            adapted=re.sub(r'(task->angle_points\[v0\]\[0x[012]\] = )v2;',r'\1(float)v2;',adapted)
        if any(t in adapted for t in ('bhCetask','bhScePtr','unsigned short *','->work')):raise ValueError('Equipment task unmapped field')
        generated='static inline void source_EquipmentTaskCommon'+str(selector)+'(const unsigned char **cursor, RecvxEventTask *task)\n{\n'+declarations+adapted+'}\n'
        generated='\n'.join(line.rstrip() for line in generated.splitlines())+'\n'
        spans=[]
        for tag,a,b,c,d in difflib.SequenceMatcher(None,body,generated,autojunk=False).get_opcodes():
            if tag!='equal':spans.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=body[a:b],adapted=generated[c:d]))
        inverse=generated
        for span in reversed(spans):
            c,d=span['adapted_start'],span['adapted_end']
            if inverse[c:d]!=span['adapted']:raise ValueError('Equipment task inverse seam drift')
            inverse=inverse[:c]+span['source']+inverse[d:]
        if inverse!=body:raise ValueError('Equipment task inverse mismatch')
        functions.append(generated)
        records.append(dict(function='Common_controll/case'+str(selector),complete=False,source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),inverse_spans=spans,inverse_matches_source_range=True,owner='existing selected task operand fields; no room/model/transform borrow'))
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Common'+str(selector),tofile='event_common_type.h:EquipmentTaskCommon'+str(selector)))
    return '\n'.join(functions),records,''.join(patches)


def equipment_control_fields(common):
    functions, records, patches = [], [], []
    for selector in (14,21,132,140,141):
        start=re.search(r'^        case '+str(selector)+':',common,re.M).start()
        end=re.search(r'^        case ',common[start+20:],re.M)
        original=common[start:start+20+end.start()]
        if selector in (14,21,140):
            first=original.index('            unsigned int v0;')
            body=original[first:original.rindex('        }')]
        else:
            body=original[original.index('            bhCetask->work->mode0'):original.index('        break;')]
        adapted=body.replace('bhScePtr','(*cursor)')
        for index in range(4):
            adapted=adapted.replace('bhCetask->work->mode'+str(index),'(*mode0)' if not index else 'motion->mode['+str(index)+']')
            adapted=adapted.replace('bhCetask->work->ct'+str(index),'motion->counters['+str(index)+']')
        adapted=adapted.replace('bhCetask->bpx','task->bpx').replace('bhCetask->bpz','task->bpz')
        adapted=adapted.replace('*(unsigned short *)(*cursor)','event_equipment_read16(*cursor)')
        if selector==140:
            adapted=adapted.replace('*(unsigned char *)&motion->counters[2] = 0x1;', 'event_equipment_counter_low(&motion->counters[2], 0x1u);')
            adapted=adapted.replace('*(unsigned char *)&motion->counters[2] = 0x3;', 'event_equipment_counter_low(&motion->counters[2], 0x3u);')
            adapted=adapted.replace('unsigned int v0;', 'uint32_t v0, bits;')
            adapted=adapted.replace('motion->counters[0] = v0 << 0x10;', 'bits = v0 << 0x10;\n                memcpy(&motion->counters[0], &bits, sizeof(bits));')
            adapted=adapted.replace('motion->counters[0] = (v0 * -1) << 0x10;', 'bits = (0u - v0) << 0x10;\n                memcpy(&motion->counters[0], &bits, sizeof(bits));')
            adapted=adapted.replace('motion->counters[0] |= v0;', 'bits = (uint32_t)motion->counters[0] | v0;\n                memcpy(&motion->counters[0], &bits, sizeof(bits));')
            adapted=adapted.replace('motion->counters[0] |= v0 * -1;', 'bits = (uint32_t)motion->counters[0] | (0u - v0);\n                memcpy(&motion->counters[0], &bits, sizeof(bits));')
        else:
            adapted=adapted.replace('= v0;', '= (int32_t)v0;')
        if any(t in adapted for t in ('bhCetask','bhScePtr','unsigned short *','unsigned char *')):raise ValueError('Equipment control unmapped field')
        arguments='const unsigned char **cursor, RecvxRoomActorState *motion'
        if selector not in (14,21):arguments+=', uint8_t *mode0'
        if selector==140:arguments+=', const RecvxEventTask *task'
        generated='static inline void source_EquipmentControlCommon'+str(selector)+'('+arguments+')\n{\n'+adapted+'}\n'
        generated='\n'.join(line.rstrip() for line in generated.splitlines())+'\n'
        spans=[]
        for tag,a,b,c,d in difflib.SequenceMatcher(None,body,generated,autojunk=False).get_opcodes():
            if tag!='equal':spans.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=body[a:b],adapted=generated[c:d]))
        inverse=generated
        for span in reversed(spans):
            c,d=span['adapted_start'],span['adapted_end']
            if inverse[c:d]!=span['adapted']:raise ValueError('Equipment control inverse drift')
            inverse=inverse[:c]+span['source']+inverse[d:]
        if inverse!=body:raise ValueError('Equipment control inverse mismatch')
        functions.append(generated)
        records.append(dict(function='Common_controll/case'+str(selector),complete=False,source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),inverse_spans=spans,inverse_matches_source_range=True,owner='same session motion counters/modes and ActionWeapon/hair mode0; no shadow room work'))
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Common'+str(selector),tofile='event_common_type.h:EquipmentControlCommon'+str(selector)))
    byte_helper="static inline void event_equipment_counter_low(int32_t *counter, uint32_t low)\n{\n    uint32_t bits = ((uint32_t)*counter & 0xffffff00u) | low;\n    memcpy(counter, &bits, sizeof(bits));\n}\n"
    return byte_helper+'\n'+'\n'.join(functions),records,''.join(patches)


def equipment_path51(common):
    start=re.search(r'^        case 51:',common,re.M).start()
    end=re.search(r'^        case ',common[start+20:],re.M)
    original=common[start:start+20+end.start()]
    body=original[original.index('            bhScePtr++;'):original.rindex('        }')]
    adapted=body.replace('bhScePtr','(*cursor)').replace('bhCetask->ips','points')
    begin=adapted.index('            temp = &rom->enep[v0];')
    finish=adapted.index('            points[0x0][0x0]',begin)
    adapted=adapted[:begin]+('            const int result = select(context, (unsigned)v0, (unsigned)v1, (unsigned)v2, &e_posp, matrix);\n'
        '            if (result) return result;\n')+adapted[finish:]
    for field,axis in (('px','x'),('py','y'),('pz','z')):
        adapted=adapted.replace('e_posp->'+field,'e_posp->'+axis)
    for offset in ('c','d','e'):
        adapted=adapted.replace('epw->mlwP->owP[v1].mtx[0x'+offset+']','matrix[0x'+offset+']')
    if any(t in adapted for t in ('bhCetask','bhScePtr','epw','rom->','sys->','temp')):raise ValueError('Equipment path51 unmapped field')
    generated=('static inline int source_EquipmentCommon51(const unsigned char **cursor, float points[4][3],\n'
        '    int (*select)(void *, unsigned, unsigned, unsigned, const RecvxRoomPositionView **, float *), void *context)\n{\n'
        '    int v0, v1, v2;\n    const RecvxRoomPositionView *e_posp = NULL;\n    float matrix[16];\n'+adapted+'    return 0;\n}\n')
    generated='\n'.join(line.rstrip() for line in generated.splitlines())+'\n'
    spans=[]
    for tag,a,b,c,d in difflib.SequenceMatcher(None,body,generated,autojunk=False).get_opcodes():
        if tag!='equal':spans.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=body[a:b],adapted=generated[c:d]))
    inverse=generated
    for span in reversed(spans):
        c,d=span['adapted_start'],span['adapted_end']
        if inverse[c:d]!=span['adapted']:raise ValueError('Equipment path51 inverse drift')
        inverse=inverse[:c]+span['source']+inverse[d:]
    if inverse!=body:raise ValueError('Equipment path51 inverse mismatch')
    record=dict(function='Common_controll/case51',complete=False,source_case_sha256=hashlib.sha256(original.encode()).hexdigest(),source_range_sha256=hashlib.sha256(body.encode()).hexdigest(),generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),inverse_spans=spans,inverse_matches_source_range=True,owner='selected task four control points; live record-to-pool source joint and SYS saved room position')
    patch=''.join(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Common51',tofile='event_common_type.h:EquipmentCommon51'))
    return generated,record,patch


def collision_writer_sources(original):
    """Complete six writers; borrow the one mutable record at its reached read."""
    bodies, records, patches = [], [], []
    for name, group, field, setter in (
            ("bhWalAtariSet", 0, "e_walp", False),
            ("bhEtcAtariSet", 1, "e_etcp", False),
            ("bhFlrAtariSet", 2, "e_flrp", False),
            ("bhWalAtariSet2", 0, "e_walp", True),
            ("bhEtcAtariSet2", 1, "e_etcp", True),
            ("bhFlrAtariSet2", 2, "e_flrp", True)):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        declaration = "ATR_WORK* " + field + ";"
        if new.count(declaration) != 1: raise ValueError("Collision declaration drift: " + name)
        new = new.replace(declaration, "RecvxRoomCollisionRecord* " + field + ";\n    int result;" +
            ("\n    unsigned record_index;" if setter else ""))
        pointer = "    " + field + " = rom->" + ("walp", "etcp", "flrp")[group] + ";"
        if new.count(pointer) != 1: raise ValueError("Collision root seam drift: " + name)
        if setter:
            # rom is read at +1; the first target dereference follows read16 at +2.
            new = new.replace(pointer, "    if (!runtime->room) return -2;")
            index = "    " + field + " += *bhScePtr;"
            if new.count(index) != 1: raise ValueError("Collision index seam drift: " + name)
            new = new.replace(index, "    record_index = *bhScePtr;")
            if name == "bhEtcAtariSet2":
                if new.count("unsigned int v1;") != 1: raise ValueError("Etc setter declaration drift")
                new = new.replace("unsigned int v1;", "/* Source v1 is unused; keep the actual v0 reads below. */")
            value = "v0" if name == "bhEtcAtariSet2" else "v1"
            write = "    " + field + "->attr = " + value + ";"
            if new.count(write) != 1: raise ValueError("Collision attr seam drift: " + name)
            new = new.replace(write,
                "    result = event_collision_record(runtime, " + str(group) + "u, record_index, &" + field + ");\n"
                "    if (result) return result;\n" + write)
            new = new.replace("*(unsigned short*)bhScePtr", "read16(bhScePtr)")
            new = new.replace(field + "->attr", field + "->attributes")
            for number in range(4):
                new = new.replace(field + "->prm" + str(number) + " = " + value + ";",
                    field + "->parameters[" + str(number) + "] = (uint8_t)" + value + ";")
            new = new.replace(field + "->type = " + value + ";", field + "->type = (uint8_t)" + value + ";")
        else:
            # These source bodies have already consumed all four bytes here.
            new = new.replace(pointer, "")
            index = "    " + field + " += v0;"
            if new.count(index) != 1: raise ValueError("Collision toggle index drift: " + name)
            new = new.replace(index,
                "    result = event_collision_record(runtime, " + str(group) + "u, v0, &" + field + ");\n"
                "    if (result) return result;")
            new = new.replace(field + "->flg &= ~0x1;", field + "->flags &= (uint8_t)0xfeu;")
            new = new.replace(field + "->flg |= 0x1;", field + "->flags |= 1u;")
        new = new.replace("bhScePtr", "(*cursor)")
        if any(token in new for token in ("rom->", "bhScePtr", "ATR_WORK", "unsigned short*", "->prm", "->flg")):
            raise ValueError("Unmapped collision source seam: " + name)
        new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b = span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError("Collision inverse span drift: " + name)
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError("Collision full-body inverse mismatch: " + name)
        bodies.append(new)
        records.append(dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
            caller="Event0a/0b/0c and25/7b/7c; RM2050 scd0 misc7/8/9 wall24 floor2 and misc2 message8/7 branches",
            owner="existing room collision record via exact call-scoped resolver; preserve real RDX aliases and required/malformed mapping",
            state=("+1 room root/index; +2 LEu16/attr32; +4..7 sequential prm bytes; +8 type byte then +10" if setter else
                "unsigned slot/mode, consume4 before record; flg byte only, nonzero off/zero on; other bits retained"),
            failure="unconditional caller cursor publication; shared two-wrapper lock at toggle4 or Set2 1/2/10; accepted writes and postgraph failure retained, preconsumption rejects unlocked",
            remaining="MSVC/runtime/native installation/current save/natural initial-return/Load/freeze/save/audiovisual and historical count dedup unverified"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="event_links.inc:"+name)))
    return bodies, records, patches


def player_item_check_source(original):
    """Complete inventory predicate, borrowing owners at their reached access."""
    name = "bhPlItemCheck"
    old = extract(original, name)
    new = old.replace("unsigned int bhPlItemCheck()",
        "static int source_bhPlItemCheck(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    loop = "    for (cnt = (sys->ply_id * 16) + 1; cnt < ((sys->ply_id * 16) + 12); cnt++)"
    if new.count(loop) != 1: raise ValueError("Player inventory full loop seam drift")
    new = new.replace(loop, "    for (cnt = 1u; cnt < 12u; cnt++)")
    new = new.replace("sys->itm[cnt]", "runtime->player_items[cnt]")
    match = "        if (v0 == (unsigned char)(runtime->player_items[cnt] >> 16))"
    if new.count(match) != 1: raise ValueError("Player inventory item predicate drift")
    new = new.replace(match,
        "        if (v0 == 31u && !(runtime->player_items[cnt] & 0x0800ffffu)) continue;\n" + match)
    loop = "    for (cnt = 1u; cnt < 12u; cnt++)"
    if new.count(loop) != 1: raise ValueError("Player inventory source loop drift")
    new = new.replace(loop, "    if (!runtime->player_items) return -2;\n\n" + loop)
    write = "                sys->rm_flg |= 0x10000;"
    if new.count(write) != 1: raise ValueError("Player inventory room flag seam drift")
    new = new.replace(write,
        "                if (!runtime->flags[4].words || !runtime->flags[4].count) return -2;\n"
        "                runtime->flags[4].words[0] |= 0x10000u;")
    new = new.replace("bhScePtr", "(*cursor)")
    if "sys->" in new or "bhScePtr" in new: raise ValueError("Unmapped player inventory source")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Player inventory inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Player inventory complete body inverse mismatch")
    row = dict(function=name, complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event11; RM2050 scd0EVT11e/scd1EVT4ca 1147 in ev186clear If branches",
        owner="same SYS active profile inventory pointer preoffset to ply_id*16; flags4 same SYS room_flags only borrowed at reached special write",
        state="consume2 then scan slots1..11 first unsigned byte-of-upper16 match; skip empty finite ribbons for item31 only; matching72 with fullupper16!=72 ORroomflag10000; false0 preserved",
        failure="unconditional cursor publication; existing two-wrapper terminal lock at exactPC+2 including lategraph failure; preconsumption admission unlocked",
        remaining="MSVC/native installation/current save/natural castle/initial return Load freeze save/audiovisual and historical catalog dedup open; no real While11 caller evidenced")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:"+name,tofile="event_links.inc:"+name))
    return new, row, patch


def item_set_source(original):
    """Complete initialization sibling; consume before reached owner accesses."""
    old = extract(original, "bhItmSetCk")
    new = old
    replacements = [
        ("unsigned int bhItmSetCk()", "static int source_bhItmSetCk(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("	unsigned int v2, v3, v4, v5;", "	unsigned int v2, v3, v4, v5;\n    int result;"),
        ("    ATR_WORK* e_etcp;\n", ""),
        ("int* v0;", "uint32_t* v0;"),
        ("O_WRK* op;", "RecvxRoomEntityState* op;"),
        ("*(unsigned short*)bhScePtr", "read16(bhScePtr)"),
        ("    v0 = (int*)&sys->it_flg;", "    result = event_item_set_flag_word(runtime, (v3 & 0x1FFu) >> 5, &v0);\n    if (result) return result;"),
        ("    if (!(((v0[(v3 & 0x1FF) >> 5] << (v3 & 0x1F)) < 0) ^ 1))",
         "    if (((*v0) & (0x80000000u >> (v3 & 0x1Fu))) != 0u)"),
        ("        e_etcp = rom->etcp;\n\n\t\te_etcp += v4;\n        \n        if (v5 == 0) \n        {\n            e_etcp->flg &= ~0x1;",
         "        if (v5 == 0) \n        {\n            /* PS2 0x159ec4 / RM3140 mode!=0 does not dereference ATR. */\n"
         "            result = event_item_set_collision_flag(runtime, v4, 0);\n"
         "            if (result) return result;"),
        ("        op = &sys->itwp[v2];", "        result = event_item_work(runtime, v2, &op);\n        if (result) return result;"),
        ("op->stflg |= 0x1000000;", "op->status_flags |= 0x01000000u;"),
        ("        e_etcp = rom->etcp;\n\n\t\te_etcp += v4;\n        \n        e_etcp->flg |= 0x1;",
         "        result = event_item_set_collision_flag(runtime, v4, 1);\n        if (result) return result;"),
        ("bhScePtr", "(*cursor)"),
    ]
    for before, after in replacements:
        expected = 9 if before == "bhScePtr" else 1
        if new.count(before) != expected:
            raise ValueError("Item-set source seam drift: " + repr(before))
        new = new.replace(before, after)
    if any(token in new for token in ("sys->", "rom->", "bhScePtr", "ATR_WORK", "O_WRK", "unsigned short*")):
        raise ValueError("Unmapped item-set owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Item-set inverse seam drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Item-set complete-body inverse drift")
    row = dict(function="bhItmSetCk", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x23; RM2050 scd0 EVT70 23000f000a00 and EVT76 230210000600; same initialization callers including RM3140",
        owner="same SYS it flags, mutable room ATR resolver and explicit item_state index; existing ordered item/draw/save consumers",
        state="consume1+1+2+1+1 before flags; u16/9bit/MSB-first unsigned; collected mode0 ATRbyte clear then explicit item stflg; nonzero skips ATR; uncollected ATRbyte only",
        compatibility="preserve native room admission and missing flags -2 / short count -1; exact collision aliases and evidenced RM7030 EVC0 byte writes; mode!=0 avoids unused out-of-range typed pointer arithmetic",
        failure="accepted ATR/item prefix and source cursor retained; shared item-trigger result locks consumed and postgraph failures in both wrapper exits",
        remaining="MSVC/runtime/current save/native install/natural initial-return/Load/freeze/save/audiovisual and historical count dedup unverified")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhItmSetCk",tofile="event_links.inc:bhItmSetCk"))
    return new, row, patch


def item_trigger_source(original):
    """Complete source body; borrow owners only at their authored accesses."""
    old = extract(original, "bhItmCk")
    new = old.replace("unsigned int bhItmCk()",
        "static int source_bhItmCk(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    replacements = [
        ("    int* v0;", "    uint32_t* v0;\n    uint32_t *callback;\n    int result;"),
        ("ATR_WORK* e_etcp;", "RecvxRoomCollisionRecord* e_etcp;"),
        ("O_WRK* op;", "RecvxRoomEntityState* op;"),
        ("*(unsigned short*)bhScePtr", "read16(bhScePtr)"),
        ("(void)&sys->cb_flg;", "(void)&runtime->flags[10]; /* Source takes address without reading owner. */"),
        ("sys->etc_idx", "runtime->etc_index"),
        ("    if ((sys->cb_flg & 0x800))",
         "    result = event_item_flag_word(runtime, 10u, 0u, &callback);\n"
         "    if (result) return result;\n    if (((*callback) & 0x800u))"),
        ("v0 = (int*)&sys->it_flg;", "v0 = runtime->flags[7].words;"),
        ("        if (((v0[(v2 & 0x3FF) >> 5] << (v2 & 0x1F)) < 0) ^ 1)",
         "        result = event_item_flag_word(runtime, 7u, (v2 & 0x3FFu) >> 5, &v0);\n"
         "        if (result) return result;\n"
         "        if (((*v0) & (0x80000000u >> (v2 & 0x1Fu))) == 0u)"),
        ("            e_etcp = rom->etcp;\n            \n            e_etcp += v4;",
         "            result = event_collision_record(runtime, 1u, v4, &e_etcp);\n"
         "            if (result) return result;"),
        ("e_etcp->flg &= ~0x1;", "e_etcp->flags &= (uint8_t)0xfeu;"),
        ("            op = &sys->itwp[e_etcp->prm0];",
         "            result = event_item_work(runtime, e_etcp->parameters[0], &op);\n"
         "            if (result) return result;"),
        ("op->stflg", "op->status_flags"),
        ("            v0 = runtime->flags[7].words;\n          \n            v0 += (v2 & 0x3E0) >> 5;",
         "            result = event_item_flag_word(runtime, 7u, (v2 & 0x3E0u) >> 5, &v0);\n"
         "            if (result) return result;"),
        ("            v0 = (int*)&sys->ic_flg;\n            \n            v0 += (v2 & 0x1E0) >> 5;",
         "            result = event_item_flag_word(runtime, 9u, (v2 & 0x1E0u) >> 5, &v0);\n"
         "            if (result) return result;"),
        ("            v0 = (int*)&sys->ic_flg;\n            \n            v0 += (v2 & 0x3E0) >> 5;",
         "            result = event_item_flag_word(runtime, 9u, (v2 & 0x3E0u) >> 5, &v0);\n"
         "            if (result) return result;"),
        ("0x80000000 >> v1", "0x80000000u >> v1"),
        ("sys->cb_flg &= ~0x800;", "(*callback) &= ~0x800u;"),
        ("bhScePtr", "(*cursor)"),
    ]
    for a, b in replacements:
        if a not in new: raise ValueError("Item-trigger source seam drift: " + repr(a))
        new = new.replace(a, b)
    if any(t in new for t in ("sys->", "rom->", "bhScePtr", "O_WRK", "ATR_WORK", "unsigned short*", "v0 +=")):
        raise ValueError("Unmapped item-trigger owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Item-trigger inverse seam drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Item-trigger full-body inverse drift")
    row = dict(function="bhItmCk", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x0e; RM6060 scd1 EVT530 0e0014010d00; shared existing pickup callers including RM3110",
        owner="same SYS it/ic/cb bindings, mutable room ATR and item_state; branch-specific checked accesses",
        state="full6byte cursor before etc compare; u16 operand, MSB-first unsigned test, it/offer10bit vs commit ic9bit; mode!=0 still consumes ATR.prm0/item",
        failure="accepted ATR/item/flag prefix retained; native wrapper publishes source cursor and reuses interpreter rejection lock, including post-publication refusal",
        remaining="MSVC/runtime/natural pickup/return/Load/freeze/save unverified; full O_WRK unification and historical count dedup not claimed")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhItmCk",tofile="event_links.inc:bhItmCk"))
    return new, row, patch


def def_model_source(original):
    """Complete DefModelSet; borrow actual flags after the six-byte prefix."""
    old = extract(original, "bhDefModelSet")
    new = old
    replacements = [
        ("unsigned int bhDefModelSet()", "static int source_bhDefModelSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("    BH_PWORK* epw;\n    ETTY_WORK* e_enep; // not from DWARF", "    uint32_t *evalflags;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("        epw = plp;", "        result = event_def_model_field(runtime, *cursor, 0u, (unsigned)v1, v2, &evalflags);\n        if (result) return result;"),
        ("        e_enep = &rom->enep[v1];\n        epw = &ene[e_enep->wrk_no];", "        result = event_def_model_field(runtime, *cursor, 1u, (unsigned)v1, v2, &evalflags);\n        if (result) return result;"),
        ("        epw = (BH_PWORK*)&sys->obwp[v1];", "        result = event_def_model_field(runtime, *cursor, 2u, (unsigned)v1, v2, &evalflags);\n        if (result) return result;"),
        ("        break; \n    }", "        break; \n    default: return -1; /* Source unknown-kind uninitialized pointer is undefined. */\n    }"),
        ("epw->mlwP->objP[v2].evalflags", "(*evalflags)"),
        ("|= 0x8;", "|= 8u;"),
        ("&= ~0x8;", "&= ~8u;"),
        ("    return 1;", "    result = event_def_model_publish(runtime, (unsigned)v0, (unsigned)v1, v2, evalflags);\n    if (result) return result;\n    return 1;"),
    ]
    for before, after in replacements:
        expected = 9 if before == "bhScePtr" else 2 if before == "epw->mlwP->objP[v2].evalflags" else 1
        if new.count(before) != expected:
            raise ValueError("DefModelSet source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "epw", "e_enep", "sys->", "rom->", "plp")):
        raise ValueError("DefModelSet unmapped owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("DefModelSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("DefModelSet full-body inverse mismatch")
    row = dict(function="bhDefModelSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x3b; RM1090 scd0/table0 EVT304 object6 and EVT30a object7",
        owner="same player/session/ordinary node_flags; enemy actual source mlwP.objP evalflags then existing donor/ordinal MASK or node view",
        state="consume6 before owner/node; zero sets bit8, any nonzero clears; no active/model-work gate",
        failure="missing owner required, bad kind/index/node malformed where bounded; unknown-kind source UB deterministically rejects after consume6; late source/projection/graph refusal retains prefix and terminal lock",
        remaining="MSVC/runtime/natural route/return/Load/freeze/save unverified; complete body pending historical dedup, totals frozen")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhDefModelSet", tofile="event_links.inc:bhDefModelSet"))
    return new, row, patch


def init_camera_source(original):
    """Complete InitCamSet; checked borrows and reached continuations only."""
    old = extract(original, "bhInitCamSet")
    new = old
    replacements = [
        ("unsigned int bhInitCamSet()", "static int source_bhInitCamSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("{", "{\n    const float *position[3];\n    float *ground[3];\n    uint32_t *state;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("    plp->gpx = plp->px;", "    result = event_initcam_player(runtime, *cursor, position, ground);\n    if (result) return result;\n    *ground[0] = *position[0];"),
        ("    plp->gpy = plp->py;", "    *ground[1] = *position[1];"),
        ("    plp->gpz = plp->pz;", "    *ground[2] = *position[2];"),
        ("    sys->st_flg &= ~0x1;", "    result = event_initcam_state(runtime, &state);\n    if (result) return result;\n    *state &= ~1u;"),
        ("    bhCheckCut(1);\n\n    bhControlCamera();\n    bhControlLight();", "    result = event_initcam_continue(runtime);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        if new.count(before) != 1:
            raise ValueError("InitCamSet source seam drift: " + before)
        new = new.replace(before, after, 1)
    if any(token in new for token in ("bhScePtr", "plp->", "sys->", "bhCheckCut(", "bhControlCamera(", "bhControlLight(")):
        raise ValueError("InitCamSet unmapped owner/continuation")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("InitCamSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("InitCamSet full-body inverse mismatch")
    row = dict(function="bhInitCamSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x5b; RM1090 event13/table15 EVT d40 and event5/table7 EVT a94",
        owner="same attached source.player ground/current fields, then borrowed SYS state; no model/active gate",
        continuation="checked CheckCut(1) -> complete camera projection -> shared light control immediately; normal Game pass remains distinct",
        failure="consume2 before player/state/services; retained ground/state/camera/light/RNG prefix; both wrapper late refusals use existing terminal lock")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhInitCamSet", tofile="event_links.inc:bhInitCamSet"))
    return new, row, patch


def effect_mode_source(original):
    """Complete byte setter; borrow existing mode1 at its original access."""
    old = extract(original, "bhEffModeSet")
    new = old
    replacements = [
        ("unsigned int bhEffModeSet()", "static int source_bhEffModeSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("O_WRK* op;", "uint8_t *mode, *view;\n    int admission;"),
        ("bhScePtr", "(*cursor)"),
        ("op = &eff[sys->efid[v0]];", "admission = event_effect_mode_work(runtime, *cursor, (unsigned)v0, &mode, &view);\n    if (admission) return admission;"),
        ("op->mode1 = v1;", "*mode = (uint8_t)v1;"),
        ("    return 1;", "    *view = *mode; /* Derived view of the same accepted byte. */\n    return 1;"),
    ]
    for before, after in replacements:
        if new.count(before) != 1 and before != "bhScePtr":
            raise ValueError("EffModeSet source operand drift: " + before)
        if not new.count(before): raise ValueError("EffModeSet missing operand: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "sys->", "O_WRK", "op->")):
        raise ValueError("EffModeSet unmapped owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("EffModeSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("EffModeSet full-body inverse mismatch")
    row = dict(function="bhEffModeSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x91; RM1090 event20/table22 eight record4..7 id122/type4 callers; event21..23 record0 adjacent",
        owner="same checked room record/shared512 mode1 byte; ACTOR/SOURCE_FIRE borrow original O_WRK, native lanes retain existing import",
        state="consume4 bytes before SYS.efid access; record and mode unsignedbyte, padding ignored; only mode1, legal inactive, no mode0 reset",
        failure="publish consumedPC at reached lookup; preserve accepted byte and both wrapper late failures under existing room lock until normal bind")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhEffModeSet", tofile="event_links.inc:bhEffModeSet"))
    return new, row, patch

def heffect_source(original):
    """Complete direct-pool producer decoder; no persistent SYS.ef request."""
    old = extract(original, "bhHEffectSet")
    new = old.replace("unsigned int bhHEffectSet()",
        "static int source_bhHEffectSet(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    replacements = [
        ("POINT pnt;", "float point[6];\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "read16(*cursor)"),
        ("read16(*cursor) / 100.0f", "(float)read16(*cursor) / 100.0f"),
        ("ax = v3 * (65536.0f / 360.0f);", "ax = (int)(v3 * (65536.0f / 360.0f));"),
        ("ay = v4 * (65536.0f / 360.0f);", "ay = (int)(v4 * (65536.0f / 360.0f));"),
        ("v6 = read16(*cursor);", "v6 = (int)read16(*cursor);"),
        ("bhSetEffectEvt(v6, &pnt, v1, ax, ay);",
         "result = event_heffect_allocate(runtime, *cursor, (unsigned)v6, v1, point, ax, ay);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        if not new.count(before): raise ValueError("HEffectSet source operand drift: " + before)
        new = new.replace(before, after)
    for field, axis in (("px", 0), ("py", 1), ("pz", 2), ("ox", 3), ("oy", 4), ("oz", 5)):
        if new.count("pnt." + field) != 2: raise ValueError("HEffectSet point operand drift")
        new = new.replace("pnt." + field, "point[" + str(axis) + "]")
    if any(token in new for token in ("bhScePtr", "bhSetEffectEvt", "pnt", "POINT", "unsigned short*")):
        raise ValueError("HEffectSet unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("HEffectSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("HEffectSet full-body inverse mismatch")
    row = dict(function="bhHEffectSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x6e; RM1090 event12/table14 EVTc9c/cb2, id113/type1; same existing113/123/398 service",
        owner="direct shared512 source effect work; no SYS.ef request and no second controller",
        state="complete22byte decoder before reached allocation; unsignedLE16 magnitudes/sign bits, signedbyte angles and float-to-int truncation; exhausted pool ignored, return1",
        failure="publish consumedPC at original allocation call, retain service/allocation prefix and lock late refusal including actor publication until normal room/session bind")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhHEffectSet", tofile="event_links.inc:bhHEffectSet"))
    return new, row, patch


def cam_info_source(original):
    """Complete CUT flag setter over the existing room byte override owner."""
    old = extract(original, "bhCamInfoSet")
    new = old
    replacements = [
        ("unsigned int bhCamInfoSet()", "static int source_bhCamInfoSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("CUT_WORK* cp;", "uint8_t *override;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("cp = &rom->cutp[v1];", "result = event_cam_info_field(runtime, *cursor, v1, &override);\n    if (result) return result;"),
        ("cp->flg |= 0x1;", "*override = 2u; /* Set only source CUT flag bit0. */"),
        ("cp->flg &= ~0x1;", "*override = 1u; /* Clear only source CUT flag bit0. */"),
    ]
    for before, after in replacements:
        if not new.count(before) or (before != "bhScePtr" and new.count(before) != 1):
            raise ValueError("CamInfoSet source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "CUT_WORK", "cp->", "rom->")):
        raise ValueError("CamInfoSet unmapped source owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("CamInfoSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("CamInfoSet full-body inverse mismatch")
    row = dict(function="bhCamInfoSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x39; RM1090 scd0/table0 EVT164/222 and scd1/table1 EVT612, CUT1",
        owner="same room cut_enabled_override byte; 2 sets source mask1, 1 clears; existing CUT selectors/decode retain other raw flag bits",
        state="unsigned mode/index bytes; consume4 before CUT access; mode0 sets bit0, every nonzero clears; no camera pose or selection change",
        failure="missing room resource required, malformed CUT range rejected after source cursor; both wrapper late failures retain accepted override and terminal room lock")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhCamInfoSet", tofile="event_links.inc:bhCamInfoSet"))
    return new, row, patch


def light_source(original):
    """Complete light flag setter over the existing room uint32 owner."""
    old = extract(original, "bhLightSet")
    new = old
    replacements = [
        ("unsigned int bhLightSet()", "static int source_bhLightSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("LGT_WORK* lp;", "uint32_t *flags;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("lp = &rom->lgtp[v1];", "result = event_light_field(runtime, *cursor, 0u, (unsigned)v1, &flags);\n        if (result) return result;"),
        ("lp = &rom->evlp[v1];", "result = event_light_field(runtime, *cursor, (unsigned)v0, (unsigned)v1, &flags);\n        if (result) return result;"),
        ("lp->flg |= 0x1;", "*flags |= 0x1u;"),
        ("lp->flg &= ~0x1;", "*flags &= ~0x1u;"),
    ]
    for before, after in replacements:
        if not new.count(before) or (before != "bhScePtr" and new.count(before) != 1):
            raise ValueError("LightSet source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "LGT_WORK", "lp->", "rom->")):
        raise ValueError("LightSet unmapped source owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("LightSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("LightSet full-body inverse mismatch")
    row = dict(function="bhLightSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x35; RM2010/2011 scd0 lamp16 and RM2020 scd0/event1 event-lamp1; adjacent RM1090 four room-light callers",
        owner="same room lights/event_lights uint32 flags; existing Light controller, projection and retirement",
        state="unsigned mode/index/table bytes; consume4 before light access; table0 room/every nonzero event; mode0 sets bit0/every nonzero clears",
        failure="missing room/event table required; malformed range after source cursor; both wrapper late refusals retain flags and terminal room lock")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhLightSet", tofile="event_links.inc:bhLightSet"))
    return new, row, patch


def inventory_block_source(original):
    """Complete inventory-capacity predicate, including unsigned subtraction."""
    old = extract(original, "bhPlItemBlockCk")
    new = old.replace("unsigned int bhPlItemBlockCk()",
        "static int source_bhPlItemBlockCk(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "int v0, v1;"
    if new.count(declaration) != 1: raise ValueError("PlItemBlockCk declaration drift")
    new = new.replace(declaration, declaration + "\n    const uint32_t *game_flags, *items;\n    unsigned base;\n    int result;")
    if new.count("bhScePtr") != 5: raise ValueError("PlItemBlockCk cursor drift")
    new = new.replace("bhScePtr", "(*cursor)")
    anchor = "    if ((sys->gm_flg & 0x8000000))"
    if new.count(anchor) != 1: raise ValueError("PlItemBlockCk game flags drift")
    new = new.replace(anchor, "    result = event_inventory_block_flags(runtime, *cursor, &game_flags);\n    if (result) return result;\n" + anchor, 1)
    anchor = "        for (wicnt = 0, icnt = 0, cnt = (sys->ply_id * 16) + 2;"
    if new.count(anchor) != 2: raise ValueError("PlItemBlockCk inventory access drift")
    new = new.replace(anchor, "        result = event_inventory_block_bank(runtime, *cursor, &items, &base);\n        if (result) return result;\n" + anchor)
    replacements = [("sys->gm_flg", "(*game_flags)", 1),
        ("sys->itm[cnt]", "items[cnt - base]", 4),
        ("(sys->ply_id * 16)", "base", 4)]
    for before, after, count in replacements:
        if new.count(before) != count: raise ValueError("PlItemBlockCk source seam drift: " + before)
        new = new.replace(before, after)
    # PS2/MSVC unsigned int is32. Explicit usual conversion avoids C4018 while
    # retaining byte v1 and the original unsigned icnt -= wicnt wraparound.
    for comparison in ("==", "> ", ">=", "< ", "<=", "!="):
        token = "icnt " + comparison + " v1"
        if new.count(token) != 1: raise ValueError("PlItemBlockCk comparison drift: " + token)
        new = new.replace(token, "icnt " + comparison + " (unsigned int)v1", 1)
    if "sys->" in new or "bhScePtr" in new: raise ValueError("PlItemBlockCk unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("PlItemBlockCk inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("PlItemBlockCk full-body inverse mismatch")
    row = dict(function="bhPlItemBlockCk", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6090 AFS122 event32/33 EVT7bc/866 bytes4d000000; adjacent RM6080 EVT221a/22ce/236e",
        owner="same SYS gm_flg and active16word inventory bank borrowed at original branch access; no copied capacity or actor work",
        state="consume4; gm mask08000000 selects slots2..11 or2..9; count empty words and IDs1/2/3/33/34/142; unsigned32 empty-minus-weapons then six original comparisons or default1",
        portability="explicit unsigned RHS is the original usual arithmetic conversion, byte0..255 preserved; no clamp/saturation or normalization of unsigned subtraction",
        failure="truncated instruction unconsumed malformed; missing reached gm/bank required afterconsume4 with first-error lock; direct owner execution without actor snapshot/publication")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="event.c:bhPlItemBlockCk",tofile="event_links.inc:bhPlItemBlockCk"))
    return new,row,patch


def inventory_loss_source(original):
    """Complete original removal, including absolute selected-index equality."""
    old = extract(original, "bhPlItemLost")
    new = old.replace("unsigned int bhPlItemLost()",
        "static int source_bhPlItemLost(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "int v0;"
    if new.count(declaration) != 1: raise ValueError("PlItemLost declaration drift")
    new = new.replace(declaration, declaration + "\n    uint32_t *items;\n    unsigned base;\n    int result;")
    if new.count("bhScePtr") != 3: raise ValueError("PlItemLost cursor drift")
    new = new.replace("bhScePtr", "(*cursor)")
    anchor = "    for (cnt = (sys->ply_id * 16) + 2;"
    if new.count(anchor) != 1: raise ValueError("PlItemLost first owner drift")
    new = new.replace(anchor, "    result = event_inventory_loss_bank(runtime, *cursor, &items, &base);\n    if (result) return result;\n" + anchor, 1)
    replacements = [
        ("sys->itm[sys->ply_id * 16]", "items[0]", 5),
        ("sys->itm[cnt + 1]", "items[cnt - base + 1u]", 1),
        ("sys->itm[cnt]", "items[cnt - base]", 3),
        ("(sys->ply_id * 16)", "base", 4),
    ]
    for before, after, expected in replacements:
        if new.count(before) != expected: raise ValueError("PlItemLost source seam drift: " + before)
        new = new.replace(before, after)
    # Keep items[0] == cnt with absolute cnt, as written upstream. Do not
    # silently normalize the nonzero-player behavior to a relative slot.
    if "items[0] == cnt" not in new or "items[0] == cnt - base" in new:
        raise ValueError("PlItemLost absolute selection drift")
    if "sys->" in new or "bhScePtr" in new: raise ValueError("PlItemLost unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("PlItemLost inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("PlItemLost full-body inverse mismatch")
    row = dict(function="bhPlItemLost", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6080 AFS121 event50/table52 EVT1866 bytes3140; adjacent RM6060 scd1 item88/39",
        owner="same active player's 16-word SYS.itm bank, absolute source base retained only for counters/comparison; no copied inventory",
        state="consume2 then first-match slots2..11 clear, selected adjustment with original absolute equality, forward compaction reads slot12, return1",
        failure="truncated instruction unconsumed malformed; missing reached bank required afterconsume2; accepted prefix first-error lock and no unrelated actor snapshot/publication")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True), fromfile="event.c:bhPlItemLost", tofile="event_links.inc:bhPlItemLost"))
    return new, row, patch


def extended_inventory_sources(original):
    bodies, rows, patches = [], [], []
    for name in ("bhPlItemLostEx", "bhItemGetGetEx"):
        source = extract(original, name)
        adapted = source.replace(
            "unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        declarations = {"bhPlItemLostEx": "int v0, v1;", "bhItemGetGetEx": "int v0, v1, v2, v3;"}
        declaration = declarations[name]
        if adapted.count(declaration) != 1:
            raise ValueError(name + " declaration drift")
        adapted = adapted.replace(declaration, declaration + "\n    unsigned base;\n    int result;")
        adapted = adapted.replace("bhScePtr", "(*cursor)")
        if name == "bhPlItemLostEx":
            edits = (
                ("    cnt2 = v1 + (14 * 16);",
                 "    base = (unsigned)runtime->player_id * 16u;\n"
                 "    result = event_inventory_range(runtime, base, 13u);\n"
                 "    if (result) return result;\n"
                 "    cnt2 = (unsigned)v1 + 14u * 16u;"),
                ("            sys->itm[cnt2] = sys->itm[cnt];",
                 "            result = event_inventory_range(runtime, cnt2, 1u);\n"
                 "            if (result) return result;\n"
                 "            sys->itm[cnt2] = sys->itm[cnt];"),
            )
            adapted = adapted.replace("(sys->ply_id * 16)", "base")
            adapted = adapted.replace("sys->ply_id * 16", "base")
        else:
            edits = (
                ("v2 = *(unsigned short*)(*cursor);", "v2 = (int)read16(*cursor);"),
                ("    if ((sys->gm_flg & 0x8000000))",
                 "    if (!runtime->flags[11].words || !runtime->flags[11].count) return -2;\n"
                 "    base = (unsigned)v0 * 16u;\n"
                 "    const unsigned count = (runtime->flags[11].words[0] & 0x08000000u) ? 12u : 10u;\n"
                 "    result = event_inventory_range(runtime, base, count);\n"
                 "    if (result) return result;\n"
                 "    if (count == 12u)"),
                ("sys->itm[cnt] = v1 << 16;", "sys->itm[cnt] = (uint32_t)v1 << 16;"),
                ("sys->itm[cnt] |= v2;", "sys->itm[cnt] |= (uint32_t)v2;"),
            )
            adapted = adapted.replace("(v0 * 16)", "base").replace("v0 * 16", "base")
        for before, after in edits:
            if adapted.count(before) != 1:
                raise ValueError(name + " inventory seam drift: " + before)
            adapted = adapted.replace(before, after)
        adapted = adapted.replace("sys->itm[", "runtime->inventory_items[")
        if "sys->" in adapted or "bhScePtr" in adapted:
            raise ValueError(name + " unmapped inventory owner")
        adapted = "\n".join(line.rstrip() for line in adapted.splitlines()) + "\n"
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                      source=source[a:b], adapted=adapted[c:d])
                 for tag, a, b, c, d in difflib.SequenceMatcher(None, source, adapted, autojunk=False).get_opcodes()
                 if tag != "equal"]
        inverse = adapted
        for span in reversed(spans):
            a, b = span["adapted_start"], span["adapted_end"]
            if inverse[a:b] != span["adapted"]:
                raise ValueError(name + " inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != source:
            raise ValueError(name + " full-body inverse mismatch")
        bodies.append(adapted)
        rows.append(dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(source.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(adapted.encode()).hexdigest(),
            reversible_spans=spans, inverse_matches_source=True,
            caller="RM7240 entry: Chris lighter initialization and transfer; same bank across authored callers",
            owner="live SYS.itm, active player for storage, script-selected bank for grant",
            failure="bounded decode with consumed-cursor lock; destination checked at first matched item"))
        patches.append("".join(difflib.unified_diff(source.splitlines(True), adapted.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name)))
    return bodies, rows, patches


def fixed_camera_source(original):
    """Complete fixed-CUT caller, with its original pre-consume CAM write."""
    old = extract(original, "bhCamSet2")
    new = old.replace("unsigned int bhCamSet2()",
        "static int source_bhCamSet2(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "unsigned int v0, v1;"
    if new.count(declaration) != 1: raise ValueError("CamSet2 declaration drift")
    new = new.replace(declaration, declaration + "\n    uint32_t *flags;\n    uint16_t *fixed;\n    int result;")
    if new.count("bhScePtr") != 6: raise ValueError("CamSet2 cursor drift")
    new = new.replace("bhScePtr", "(*cursor)")
    for field, ordinal, expected in (("cam.flg", 0, 1), ("sys->st_flg", 1, 2), ("sys->gm_flg", 2, 2)):
        if new.count(field) != expected: raise ValueError("CamSet2 field drift: " + field)
        lines = []
        for line in new.splitlines(True):
            if field in line:
                indent = line[:len(line) - len(line.lstrip())]
                lines.append(indent + "result = event_fixed_camera_flags(runtime, *cursor, " + str(ordinal) + "u, &flags);\n" + indent + "if (result) return result;\n")
                line = line.replace(field, "(*flags)")
            lines.append(line)
        new = "".join(lines)
    oldwrite = "sys->fixcno = v1;"
    if new.count(oldwrite) != 1: raise ValueError("CamSet2 fixed number drift")
    new = new.replace(oldwrite, "result = event_fixed_camera_number(runtime, *cursor, &fixed);\n        if (result) return result;\n        *fixed = (uint16_t)v1;")
    oldcall = "bhSetFixedCut(sys->fixcno);"
    if new.count(oldcall) != 1: raise ValueError("CamSet2 service drift")
    new = new.replace(oldcall, "result = event_fixed_camera_apply(runtime, *cursor, *fixed);\n        if (result) return result;")
    if any(t in new for t in ("sys->", "cam.", "bhScePtr", "bhSetFixedCut")): raise ValueError("CamSet2 unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("CamSet2 inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("CamSet2 full-body inverse mismatch")
    row = dict(function="bhCamSet2", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6080 AFS121 event42/50 CUT5/7 and authored mode1 releases; adjacent fixed CUT/examine paths share continuation",
        owner="sole CAM_WORK flags and same SYS state/game/fixcno; host applies existing fixed CUT only, no duplicate prefix state machine",
        state="CAM flags clear46 before consume4; mode0 state1/game1000/fixed byte then fixed-cut service; mode1 flags only; unknown mode onlyCAM clear/consume",
        failure="missing CAM beforeconsume unconsumed, later missing SYS/service/strict CUT refusal consumed and first-error locked; existing uint16 fixed number maps byte exactly")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True), fromfile="event.c:bhCamSet2", tofile="event_links.inc:bhCamSet2"))
    return new, row, patch


def item_use_sources(original):
    """Complete pending-use check and retirement on the existing SYS owner."""
    bodies, rows, patches = [], [], []
    for name in ("bhUseItemCheck", "bhUseItemClear"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        if name == "bhUseItemCheck":
            declaration = "unsigned char v0;"
            if new.count(declaration) != 1: raise ValueError("UseItemCheck declaration drift")
            new = new.replace(declaration, declaration + "\n    uint32_t *callback;\n    uint16_t *item;\n    int result;")
        else:
            if new.count("{") != 1: raise ValueError("UseItemClear body drift")
            new = new.replace("{", "{\n    uint32_t *callback;\n    int result;", 1)
        expected = 3 if name == "bhUseItemCheck" else 1
        if new.count("bhScePtr") != expected: raise ValueError("ItemUse cursor drift: " + name)
        new = new.replace("bhScePtr", "(*cursor)")
        if name == "bhUseItemCheck":
            before = "    if ((sys->cb_flg & 0x400))"
            after = ("    result = event_item_use_callback(runtime, *cursor, &callback);\n"
                "    if (result) return result;\n    if (((*callback) & 0x400))")
            if new.count(before) != 1: raise ValueError("UseItemCheck callback drift")
            new = new.replace(before, after)
            before = "return sys->sb_id == v0;"
            after = ("result = event_item_use_id(runtime, *cursor, &item);\n"
                "        if (result) return result;\n        return *item == v0;")
            if new.count(before) != 1: raise ValueError("UseItemCheck item drift")
            new = new.replace(before, after)
        else:
            before = "sys->cb_flg &= ~0x400;"
            after = ("result = event_item_use_callback(runtime, *cursor, &callback);\n"
                "    if (result) return result;\n    (*callback) &= ~0x400;")
            if new.count(before) != 1: raise ValueError("UseItemClear callback drift")
            new = new.replace(before, after)
        if "sys->" in new or "bhScePtr" in new: raise ValueError("Unmapped ItemUse owner")
        new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a, b = span["adapted_start"], span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError("ItemUse inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError("ItemUse full-body inverse mismatch")
        row = dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
            caller="RM6080 scd1 EVT450/52a item50/64 request tests; Check active, Clear same-owner source sibling",
            owner="same SYS callback flag400 and existing uint16 interaction_item_id projection, original inventory producer and StatusMain retirement",
            state="consume2 before callback; Check reads sb_id only when pending and returns exact bool, Clear clears only400 then returns0/yields",
            failure="missing reached callback/id required afterconsume2, short instruction unconsumed malformed, first-error lock prevents replay; no unrelated actor snapshot")
        bodies.append(new)
        rows.append(row)
        patches.append("".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name)))
    return bodies, rows, patches


def ambient_source(original):
    """Complete ROM ambient writer on the existing mutable room state."""
    old = extract(original, "bhEffAmbSet")
    new = old.replace("unsigned int bhEffAmbSet()",
        "static int source_bhEffAmbSet(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "unsigned int v0, v1, v2, v3;"
    if new.count(declaration) != 1: raise ValueError("EffAmbSet declaration drift")
    new = new.replace(declaration, declaration + "\n    float *value;\n    int result;")
    if new.count("bhScePtr") != 9: raise ValueError("EffAmbSet cursor drift")
    new = new.replace("bhScePtr", "(*cursor)")
    for axis, field, operand in ((0, "amb_r", "v0"), (1, "amb_g", "v1"), (2, "amb_b", "v2")):
        before = "rom->" + field + "[v3] = 0.1f * " + operand + ";"
        after = ("result = event_ambient_field(runtime, *cursor, v3, " + str(axis) + "u, &value);\n"
            "    if (result) return result;\n    *value = 0.1f * (float)" + operand + ";")
        if new.count(before) != 1: raise ValueError("EffAmbSet field drift: " + field)
        new = new.replace(before, after)
    if "rom->" in new or "bhScePtr" in new: raise ValueError("EffAmbSet unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("EffAmbSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("EffAmbSet full-body inverse mismatch")
    row = dict(function="bhEffAmbSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6080 AFS121 event10/table12 EVT111a/1120/1166/116c and adjacent RM6060 scd0 slots0/1",
        owner="same current room state ambient[4][3], decoded from ROM amb_r/g/b; existing room/character/object/item material consumer derives lighting",
        state="unsigned RGB/index bytes; consume6 before first ROM access; R then G then B stores, 0.1f times original byte",
        failure="pre-consumption truncated invalid; reached missing room required, out-of-range slot malformed; consumed prefix first-error lock without unrelated actor publication")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhEffAmbSet", tofile="event_links.inc:bhEffAmbSet"))
    return new, row, patch


def fog_color_source(original):
    """Complete color setter, borrowing each original SYS write separately."""
    old = extract(original, "bhFogColorSet")
    new = old.replace("unsigned int bhFogColorSet()",
        "static int source_bhFogColorSet(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "int v0, v1, v2, v3, v4;"
    if new.count(declaration) != 1: raise ValueError("FogColorSet declaration drift")
    new = new.replace(declaration, declaration + "\n    uint32_t *value;\n    int result;")
    if new.count("bhScePtr") != 11: raise ValueError("FogColorSet cursor drift")
    new = new.replace("bhScePtr", "(*cursor)")
    color = "v3 | ((v2 << 8) | ((v0 << 24) | (v1 << 16)))"
    if new.count(color) != 1: raise ValueError("FogColorSet packed color drift")
    # Original byte values are 0..255. Unsigned shifts preserve the EE32
    # packed bits while removing host signed-left-shift undefined behavior.
    new = new.replace(color, "(uint32_t)v3 | (((uint32_t)v2 << 8) | (((uint32_t)v0 << 24) | ((uint32_t)v1 << 16)))")
    for field, ordinal, expected in (("sys->fog_col", 0, 1), ("sys->st_flg", 1, 2), ("sys->gm_flg", 2, 2)):
        if new.count(field) != expected: raise ValueError("FogColorSet field drift: " + field)
        lines = []
        for line in new.splitlines(True):
            if field in line:
                indent = line[:len(line) - len(line.lstrip())]
                lines.append(indent + "result = event_fog_color_field(runtime, *cursor, " + str(ordinal) + "u, &value);\n" + indent + "if (result) return result;\n")
                line = line.replace(field, "(*value)")
            lines.append(line)
        new = "".join(lines)
    if "sys->" in new or "bhScePtr" in new: raise ValueError("FogColorSet unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("FogColorSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("FogColorSet full-body inverse mismatch")
    row = dict(function="bhFogColorSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6080 AFS121 event10/table12 EVT1114/1160, event0 task8; adjacent RM6060 scd0/scd1 set/clear",
        owner="same SYS fog_color/state_flags/gm_flg borrowed at each reached write; existing camera EOR published_fog consumer",
        state="consume6 before fields; mode0 fog then state then game, every nonzero mode state then game without fog borrow; unsigned32 packing retains EE bits",
        failure="truncation unconsumed malformed; missing reached field required, earlier writes retained; same first-error fog prefix lock and no unrelated actor snapshot")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhFogColorSet", tofile="event_links.inc:bhFogColorSet"))
    return new, row, patch


def object_aspect_speed_source(original):
    old = extract(original, "bhObjAspdSet")
    new = old
    replacements = [
        ("unsigned int bhObjAspdSet()", "static int source_bhObjAspdSet(RecvxRoomRuntimeView *room, const unsigned char **cursor)"),
        ("    O_WRK* op; // not from DWARF", ""),
        ("bhScePtr", "(*cursor)"),
        ("    op = &sys->obwp[v0];", ""),
        ("    op->aspd = v1;", "    const int result = recvx_room_actor_graph_event_object_aspect_speed(room, v0, v1);\n"
            "    if (result) return result;"),
    ]
    for before, after in replacements:
        if new.count(before) != (5 if before == "bhScePtr" else 1):
            raise ValueError("ObjAspdSet source seam drift: " + before)
        new = new.replace(before, after)
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                  source=old[a:b], adapted=new[c:d])
             for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("ObjAspdSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("ObjAspdSet inverse mismatch")
    row = dict(function="bhObjAspdSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans,
        inverse_matches_source=True, caller="Event opcode 9d; RM9130 task 7 EVT+3e0/3ea",
        owner="current room SYS.obwp aspd; publish existing room view and scalar witness",
        failure="consume4 before object access; consumed failure locks replay")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhObjAspdSet", tofile="event_links.inc:bhObjAspdSet"))
    return new, row, patch


def player_hand_change_source(original):
    old = extract(original, "bhPlyHandChange")
    new = old

    def replace(before, after, count=1):
        nonlocal new
        if new.count(before) != count:
            raise ValueError("PlyHandChange source seam drift: " + before)
        new = new.replace(before, after)

    replace("unsigned int bhPlyHandChange()",
        "static int source_bhPlyHandChange(RecvxEventRuntime *r, const unsigned char **cursor)")
    replace("    O_WORK* owk;", "    uint32_t *node0, *node1, *value, *view, *witness;\n    int result;")
    replace("bhScePtr", "(*cursor)", 7)
    for index, node in (("v0", "node0"), ("v1", "node1")):
        replace(f"    sys->obwp[{index}].lkwkp = (unsigned char*)plp;",
            f"    result = event_hand_change_link(r, (unsigned){index}, &{node});\n"
            "    if (result) return result;")
        replace(f"sys->obwp[{index}].lkono", f"*{node}")

    def object_write(match):
        index, member, operation, mask = match.groups()
        field = {"stflg": "STATUS", "flg": "FLAGS", "mdflg": "MODEL_FLAGS"}[member]
        return (f"        result = event_hand_change_object_field(r, (unsigned){index}, "
                f"RECVX_EVENT_OBJECT_{field}, &value, &view, &witness);\n"
                "        if (result) return result;\n"
                f"        *value {operation} {mask}u;\n"
                "        if (view) *view = *value;\n"
                "        if (witness) *witness = *value;")

    new, writes = re.subn(r"^        sys->obwp\[(v[01]|[01])\]\.(stflg|flg|mdflg) ([&|]=) (~?0x[0-9a-f]+);",
                         object_write, new, flags=re.M)
    if writes != 12:
        raise ValueError("PlyHandChange object write count drift")

    replace("        if (plp->wpnr_no == 1)",
        "        if (!r->player_weapon_number) return -2;\n        if (*r->player_weapon_number == 1u)")
    replace("        if (bhEtask[1].wpnr_no == 1)",
        "        if (!r->hand_change_saved_weapon) return -2;\n        if (*r->hand_change_saved_weapon == 1)")
    replace("            bhEtask[1].wpnr_no = 1;",
        "            if (!r->hand_change_saved_weapon) return -2;\n            *r->hand_change_saved_weapon = 1;")
    replace("bhEtask[1].wpnr_no = 0;", "*r->hand_change_saved_weapon = 0;")
    for weapon in (0, 1):
        replace(f"            plp->wpnr_no = {weapon};",
            f"            result = event_hand_change_weapon(r, {weapon}u);\n"
            "            if (result) return result;")
        replace(f"            sys->ply_wno[sys->ply_id] = {weapon};",
            "            if (!r->player_saved_weapon_number) return -2;\n"
            f"            *r->player_saved_weapon_number = {weapon}u;")

    def work_write(match):
        node, operation, mask = match.groups()
        return (f"            result = recvx_room_actor_graph_player_work_flags_field(r->room, "
                f"{node}u, &value, &view);\n"
                "            if (result) return result;\n"
                f"            *value {operation} {mask}u;\n"
                "            if (view) *view = *value;")

    new, writes = re.subn(r"^            owk = plp->mdl->owP;\n"
        r"            owk \+= ([789]);\n            owk->flg ([&|]=) (~?0x2);", work_write, new, flags=re.M)
    if writes != 6 or any(token in new for token in ("bhScePtr", "sys->", "plp->", "bhEtask[", "owk")):
        raise ValueError("PlyHandChange unmapped source owner")

    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                  source=old[a:b], adapted=new[c:d])
             for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
             if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("PlyHandChange inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("PlyHandChange inverse mismatch")
    row = dict(function="bhPlyHandChange", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans,
        inverse_matches_source=True, caller="Event opcode af; RM9140 EVT+284/626, RM9110, RM9260",
        owner="current room object work, session equipment, player weapon and O_WORK, bhEtask[1].wpnr_no BSS",
        failure="ordered owner reads and writes; retain consumed cursor and partial writes")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhPlyHandChange", tofile="event_links.inc:bhPlyHandChange"))
    return new, row, patch


def object_se_source(original):
    """Complete event caller over the existing source object sound manager."""
    old = extract(original, "bhAddObjSe")
    new = old
    replacements = [
        ("unsigned int bhAddObjSe()", "static int source_bhAddObjSe(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("NJS_POINT3 pPos;", "struct { float x, y, z; } pPos;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "(uint16_t)read16(*cursor)"),
        ("RegistObjectSe(v0, &pPos, v3, v1);", "const float position[3] = {pPos.x, pPos.y, pPos.z};\n    result = event_object_se_register(runtime, *cursor, v0, position, v3, v1);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        expected = 18 if before == "bhScePtr" else 7 if before == "*(unsigned short*)(*cursor)" else 1
        if new.count(before) != expected:
            raise ValueError("AddObjSe source seam drift: " + repr(before))
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "NJS_POINT3", "RegistObjectSe", "unsigned short*")):
        raise ValueError("AddObjSe unmapped source owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("AddObjSe inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("AddObjSe full-body inverse mismatch")
    row = dict(function="bhAddObjSe", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="RM6080 AFS121 event9/table11 EVT10ca/10d8; event0 task7 plus authored reinitialization tasks",
        owner="same Monitor register_object_se -> source RegistObjectSe/ObjectReqList/manager; no actor snapshot or second sound request owner",
        state="unsigned byte operands and uint16 coordinates/sound; preserve sign multiplication after division, consume12 before service",
        failure="truncation unconsumed invalid; original service refusal retains consumed cursor/accepted sound prefix and first-error room lock")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhAddObjSe", tofile="event_links.inc:bhAddObjSe"))
    return new, row, patch


def bgse_on2_source(original):
    """Complete deferred initializer; consume four before the existing owner."""
    old = extract(original, "bhBGSeOn2")
    new = old
    replacements = [
        ("unsigned int bhBGSeOn2()", "static int source_bhBGSeOn2(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("unsigned int v0, v1;", "unsigned int v0, v1;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "read16(*cursor)"),
        ("CallBackGroundSe2(v0, v1);", "result = event_bgse_on2_service(runtime, *cursor, v0, v1);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        expected = 5 if before == "bhScePtr" else 1
        if new.count(before) != expected:
            raise ValueError("BGSeOn2 source seam drift: " + repr(before))
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "CallBackGroundSe2", "unsigned short*")):
        raise ValueError("BGSeOn2 unmapped source seam")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("BGSeOn2 inverse seam drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("BGSeOn2 complete-body inverse mismatch")
    row = dict(function="bhBGSeOn2", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x94; RM2050 scd0 EVT94/RDX15ee54 94001f03, If8c/Ck8e ev181-set",
        owner="existing background_se_on2 and its independent background_se_on2_context; CurrentBgSeNo/ReqFadeBgSe deferred owner -> original room-arrival consumer/MIDI",
        state="unsigned slot8/sound16; consume1+1+2=4 before deferred callback; same-number successful no-op and changed request order preserved; no immediate playback",
        failure="preserve missingcallback -2/callback -2 to interpreter -1/othernonzero -2; both wrapper consumed/postgraph lock by exact width1c6/944, preexecute failures unconsumed",
        remaining="MSVC/current save/native installation/natural initial-return/Load/freeze/save/audiovisual and historical count dedup unverified")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhBGSeOn2",tofile="event_links.inc:bhBGSeOn2"))
    return new, row, patch


def bgse_on_source(original):
    """Complete BGSeOn decoder; its consumed cursor precedes the shared service."""
    old = extract(original, "bhBGSeOn")
    new = old
    replacements = [
        ("unsigned int bhBGSeOn()", "static int source_bhBGSeOn(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("unsigned int v0, v1, v2;", "unsigned int v0, v1, v2;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "read16(*cursor)"),
        ("CallBackGroundSeEx(v0, v1, v2 * 10);", "result = event_bgse_on_service(runtime, *cursor, v0, v1, v2 * 10u);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        if not new.count(before) or (before != "bhScePtr" and new.count(before) != 1):
            raise ValueError("BGSeOn source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "CallBackGroundSeEx", "unsigned short*")):
        raise ValueError("BGSeOn unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("BGSeOn inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("BGSeOn full-body inverse mismatch")
    row = dict(function="bhBGSeOn", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x1c; RM2040 event1/table3 EVTbbe, adjacent sealed event0/event9 same six-byte tuple",
        owner="existing background_se_on and game_sound_context; original CallBackGroundSeEx/MIDI owner, no retained borrow",
        state="unsigned slot8/sound16/rate8 times10; consume6 including padding before sound service; no cursor rollback",
        failure="preserve native callback error mapping; both wrapper consumed and postgraph failures retain accepted sound prefix and terminal room lock; truncation/pre-execute failures stay unconsumed")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhBGSeOn", tofile="event_links.inc:bhBGSeOn"))
    return new, row, patch


def easyse_source(original):
    """Complete decoder with original target-PC12 and node/service-PC16 accesses."""
    old = extract(original, "bhEasySESet")
    new = old
    replacements = [
        ("unsigned int bhEasySESet()", "static int source_bhEasySESet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("GAME_WORK gp;", "RecvxEventGameSeRequest gp = {0};"),
        ("BH_PWORK* epw;", "EventEasySeTarget epw = {0};"),
        ("ETTY_WORK* enep; // not from DWARF", "int result;"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "(int32_t)read16(*cursor)"),
        ("epw = plp;", "result = event_easyse_target(runtime, *cursor, 0u, (unsigned)v6, &epw);\n        if (result) return result;"),
        ("enep = &rom->enep[v6];\n        epw = &ene[enep->wrk_no];", "result = event_easyse_target(runtime, *cursor, 1u, (unsigned)v6, &epw);\n        if (result) return result;"),
        ("epw = (BH_PWORK*)&sys->obwp[v6];", "result = event_easyse_target(runtime, *cursor, 2u, (unsigned)v6, &epw);\n        if (result) return result;"),
        ("epw = (BH_PWORK*)&sys->itwp[v6];", "result = event_easyse_target(runtime, *cursor, 3u, (unsigned)v6, &epw);\n        if (result) return result;"),
        ("PlayGameSe4Event(&gp, (NJS_POINT3*)&epw->mlwP->owP[v7].mtx[12], v4, v8);", "result = event_easyse_play(runtime, *cursor, &gp, &epw, (unsigned)v7, v4, v8);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        if not new.count(before) or (before != "bhScePtr" and new.count(before) != 1):
            raise ValueError("EasySESet source seam drift: " + before)
        new = new.replace(before, after)
    for source_field, field in (("Type", "type"), ("SlotNo", "slot"), ("StartVol", "start_volume"),
        ("LastVol", "last_volume"), ("StartPan", "start_pan"), ("LastPan", "last_pan"),
        ("Frame", "frames"), ("SeNo", "sound_number")):
        if not new.count("gp." + source_field): raise ValueError("EasySESet field drift: " + source_field)
        new = new.replace("gp." + source_field, "gp." + field)
    if any(token in new for token in ("bhScePtr", "GAME_WORK", "BH_PWORK", "enep", "PlayGameSe4Event", "unsigned short*")):
        raise ValueError("EasySESet unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("EasySESet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("EasySESet full-body inverse mismatch")
    row = dict(function="bhEasySESet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x86; RM2040 event3/table5 EVTc82 and eight sealed event3/event6 callers, target enemy record1/id96/pool1/node1",
        owner="existing room/player/hand current model O_WORK and play_game_se/game_sound_context; no retained borrow or new sound owner",
        state="unsigned byte reads to signed32 fields, negated volume, pan minus128, unsigned LE16 sound; target identity PC12 then current model/node/service PC16",
        failure="native unknown-kind/truncation precheck unchanged; enemy record/pool PC12; existing hand/adjacent O_WORK and callback error mapping; accepted sound prefixes retained and both wrapper late refusals terminal")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhEasySESet", tofile="event_links.inc:bhEasySESet"))
    return new, row, patch



def native_se_source(original):
    old = extract(original, "bhSeOn")
    new = old.replace("unsigned int bhSeOn()", "static int source_bhSeOn(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    new = new.replace("NJS_POINT3 pPos;", "float pPos[3];\n    int result;")
    new = new.replace("    BH_PWORK* e_ep; \n    ETTY_WORK* enep; // not from DWARF\n", "")
    new = new.replace("bhScePtr", "(*cursor)").replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
    for kind in range(3):
        start = new.index("    case " + str(kind) + ":")
        end = new.index("        break;", start)
        new = new[:start] + ("    case " + str(kind) + ":\n        result = event_native_se_position(runtime, *cursor, " + str(kind) + "u, v2, pPos);\n        if (result) return result;\n") + new[end:]
    new = new.replace("CallNativeEventSe(v0, &pPos, v3, v4);", "result = event_native_se_play(runtime, *cursor, v0, pPos, v3, v4);\n    if (result) return result;")
    if any(x in new for x in ("BH_PWORK", "enep", "bhScePtr", "pPos.x")): raise ValueError("SeOn unmapped")
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=old[a:b],adapted=new[c:d]) for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for x in reversed(spans): inverse = inverse[:x['adapted_start']] + x['source'] + inverse[x['adapted_end']:]
    if inverse != old: raise ValueError("SeOn inverse")
    return new, dict(function="bhSeOn",complete=True,source_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,caller="Event17 RM1002 event7 five callers",owner="live source model O_WORK node0 and existing native event MIDI service"), "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="event.c:bhSeOn",tofile="event_links.inc:bhSeOn"))

def voice_sources(original):
    """Complete VoiceOn/Wait/Off over the same task.mode2 and ADX owner."""
    bodies, records, patches = [], [], []
    for name in ("bhVoiceOn", "bhVoiceWait", "bhVoiceOff"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor, RecvxEventTask *task)")
        if name != "bhVoiceOff":
            new = new.replace("NJS_POINT3 pPos;", "float pPos[3];\n    int result;")
            for declaration in ("    BH_PWORK* e_ep;\n", "    ETTY_WORK* enep; // not from DWARF\n", "    O_WRK* op;       // not from DWARF\n"):
                new = new.replace(declaration, "")
            for kind in range(3):
                start = new.index("    case " + str(kind) + ":")
                end = new.index("        break;", start)
                new = new[:start] + ("    case " + str(kind) + ":\n"
                    "        result = event_voice_position(runtime, *cursor, " + str(kind) + "u, v4, pPos);\n"
                    "        if (result) return result;\n") + new[end:]
            end = new.index("        break;", new.index("    case 2:")) + len("        break;")
            new = new[:end] + "\n    default: return -1; /* Original uninitialized-position path is malformed. */" + new[end:]
            new = new.replace("StopVoice(0);", "result = event_voice_stop(runtime, *cursor, 0u);\n        if (result) return result;")
            call = "PlayVoice(v1, &pPos, v2, v3);" if name == "bhVoiceOn" else "PlayVoiceEx(v1, &pPos, v2, v3, 1);"
            new = new.replace(call, "result = event_voice_play(runtime, *cursor, v0, v4, v1, v2, v3, " + ("0" if name == "bhVoiceOn" else "1") + ", pPos);\n    if (result) return result;")
        else:
            new = new.replace("unsigned int v0;", "unsigned int v0;\n    int result;")
            new = new.replace("StopVoice(v0 * 10);", "result = event_voice_stop(runtime, *cursor, v0 * 10u);\n    if (result) return result;")
        new = new.replace("bhCetask->mode2", "task->mode2")
        new = new.replace("bhScePtr", "(*cursor)").replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
        if any(token in new for token in ("bhCetask", "bhScePtr", "BH_PWORK", "O_WRK", "ETTY_WORK", "pPos.x", "StopVoice(", "PlayVoice(")):
            raise ValueError("Voice unmapped source seam: " + name)
        spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=old[a:b],adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b=span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError("Voice inverse drift")
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse != old: raise ValueError("Voice full-body inverse mismatch")
        bodies.append(new)
        records.append(dict(function=name,complete=True,classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c",source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
            caller="RM2040 event6/task7 eleven VoiceOn; skip event8 VoiceOff; adjacent VoiceWait shares original task.mode2",
            owner="selected original task.mode2 (scd uses current_work_task); reached existing source O_WORK root; one existing ADX backend",
            state="unsigned reads; On/Wait consume8 then conditional clear/StopVoice0, actual model root, mode2=1 then play; Off consume2/clear/stop; Event_init retains mode2",
            failure="source prefixes retained and terminal; unknown kind deterministic malformed after conditional stop, no fabricated position; existing mode0/2 unsupported; observer keeps original opcode PC"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="event.c:"+name,tofile="event_links.inc:"+name)))
    return bodies,records,patches

def footse_source(original):
    """Whole bhFootSeCall over a call-local view of the existing work owner."""
    old = extract(original, "bhFootSeCall")
    replacements = [
        ("unsigned int bhFootSeCall()", "static int source_bhFootSeCall(RecvxEventRuntime *runtime, const unsigned char **cursor)", 1),
        ("int v0, v1, v2, v3, v4, v5, v6;", "int v0, v1, v2, v3, v4, v5;\n    int result;\n    RecvxEventFootWork foot = {0};", 1),
        ("bhScePtr", "(*cursor)", 11),
        ("if (bhCetask->work != NULL)", "result = event_foot_node(runtime, *cursor, (unsigned)v4, (unsigned)v3, (unsigned)v2, &foot);\n    if (result) return result;\n    if (foot.position != NULL)", 1),
        ("flr_no = bhCheckFloorNum(bhCetask->work->mlwP->owP[v4].mtx[13]);", "result = event_foot_floor_number(runtime, foot.position[1], &flr_no);\n        if (result) return result;", 1),
        ("fsnd = bhCheckFloorSound(bhCetask->work, flr_no, bhCetask->work->mlwP->owP[(int)v4].mtx[12], bhCetask->work->mlwP->owP[(int)v4].mtx[14]);", "result = event_foot_floor_sound(runtime, &foot, flr_no, foot.position[0], foot.position[2], &fsnd);\n            if (result) return result;", 1),
        ("fsnd = bhCheckFloorSound(bhCetask->work, flr_no, bhCetask->work->mlwP->owP[v4].mtx[12], bhCetask->work->mlwP->owP[v4].mtx[14]);", "result = event_foot_floor_sound(runtime, &foot, flr_no, foot.position[0], foot.position[2], &fsnd);\n            if (result) return result;", 1),
        ("CallPlayerFootStepSeEx(fsnd, v3, v5, v2, (NJS_POINT3*)&bhCetask->work->mlwP->owP[v4].mtx[12]);", "result = event_foot_play(runtime, &foot, fsnd, v3, v5, v2);\n        if (result) return result;", 1),
    ]
    new = old
    for before, after, count in replacements:
        if new.count(before) != count:
            raise ValueError("FootSeCall source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "bhCetask", "NJS_POINT3", "bhCheckFloor", "CallPlayerFootStepSeEx")):
        raise ValueError("FootSeCall unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("FootSeCall inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("FootSeCall complete inverse mismatch")
    row = dict(function="bhFootSeCall", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x48; RM2040 event5/table7 33 calls, firstEVTdac480000010000; LoadWorkenemy record0; soundactor1/2 type0/1 node0",
        owner="call-local borrowed actual player/enemy/hand/ordinary/item node and status -> existing room/SYS floor consumer -> Monitor complete footstep sound owner; live RequestInfo/session switches/SYS RNG",
        state="unsigned bytes to int; consume6 before work; both original floor branches and enabled=(v0==0) retained; original return1; unused original v6 removed for MSVC",
        failure="missing explicit NULL work identity stays required; existing node/floor/error bounds retained; consumed rejection and post-success graph refusal lock runtime; pre-execution truncation/task/count/allocation do not latch; no sound WAIT after prefix")
    return new,row,"".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhFootSeCall",tofile="event_links.inc:bhFootSeCall"))


def bgmex_source(original):
    """Complete bhBgmOnEx; existing callback is reached after source consume4."""
    old = extract(original, "bhBgmOnEx")
    new = old
    replacements = [
        ("unsigned int bhBgmOnEx()", "static int source_bhBgmOnEx(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("int v0, v1, v2;", "int v0, v1, v2;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("PlayBgmEx(v0, v1, v2);", "result = event_bgmex_play(runtime, *cursor, v0, v1, v2);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        expected = None if before == "bhScePtr" else 1
        if not new.count(before) or (expected is not None and new.count(before) != expected):
            raise ValueError("BgmOnEx source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "PlayBgmEx(")):
        raise ValueError("BgmOnEx unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("BgmOnEx inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("BgmOnEx full-body inverse mismatch")
    row = dict(function="bhBgmOnEx", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0xa6; RM2040 event4/table6 EVTd5c a63e0000 after FrameCheck31/33, before Sleep10",
        owner="existing Monitor game_sound_context -> validated BGM1/2 AFS and ADX PCM owner; no retained event playback owner",
        state="unsigned byte operands to int; original fade times10 and negative volume; consume4 then service; original return1; diagnostics updated only on accepted callback",
        failure="native callback missing/-1 maps required -2, other nonzero maps malformed -1; consumed refusal and post-success generic graph refusal lock same runtime prefix; truncation/count/allocation pre-execution refusal does not latch")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhBgmOnEx",tofile="event_links.inc:bhBgmOnEx"))
    return new,row,patch


def syukan_mode_source(original):
    """Both scenario and event tasks write the same live SYS and CAM_WORK."""
    old = extract(original, "bhSyukanModeSet")
    edits = [
        ("unsigned int bhSyukanModeSet()", "static int source_bhSyukanModeSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("bhScePtr", "(*cursor)"),
        ("sys->gm_flg", "runtime->flags[11].words[0]"),
        ("sys->st_flg", "runtime->flags[5].words[0]"),
        ("cam.pe_ax", "*runtime->source_camera_pe_ax"),
        ("cam.pe_pers", "*runtime->source_camera_pe_pers"),
        ("cam.axp", "*runtime->source_camera_axp"),
        ("cam.ax =", "*runtime->source_camera_ax ="),
        ("~0x1;", "~0x1u;"),
        ("~0x10000C0;", "~0x10000C0u;"),
    ]
    new = old
    for before, after in edits:
        if before not in new:
            raise ValueError("SyukanModeSet source drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(edits):
        inverse = inverse.replace(after, before)
    if inverse != old or any(token in new for token in ("sys->", "cam.", "bhScePtr")):
        raise ValueError("SyukanModeSet mapping drift")
    row = dict(function="bhSyukanModeSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), inverse_matches_source=True,
        replacements=edits, caller="0xce in RM9302 scenario 1 and Battle scripts",
        owner="SYS gm_flg and st_flg via flags[11/5], live CAM_WORK eye and pitch fields")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhSyukanModeSet", tofile="event_links.inc:bhSyukanModeSet"))
    return new, row, patch


def gameover_set_source(original):
    """Bind the script's task mask and four mode bytes to the same live SYS."""
    old = extract(original, "bhGameOverSet")
    new = old
    edits = [
        ("unsigned int bhGameOverSet()", "static int source_bhGameOverSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("bhScePtr += 2;", "(*cursor) += 2;"),
        ("sys->ts_flg &= ~0x4000;", "runtime->flags[12].words[0] &= ~0x4000u;"),
        ("*(int*)&sys->gov_md0 = 0;", "memset(runtime->gameover_modes, 0, 4u);"),
    ]
    for before, after in edits:
        if new.count(before) != 1:
            raise ValueError("GameOverSet source seam drift: " + before)
        new = new.replace(before, after)
    inverse = new
    for before, after in reversed(edits):
        inverse = inverse.replace(after, before)
    if inverse != old or "sys->" in new or "bhScePtr" in new:
        raise ValueError("GameOverSet mapping drift")
    row = dict(function="bhGameOverSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), inverse_matches_source=True,
        caller="Event 0xc6, including RM9301 event10 EVT+0x61a",
        owner="SYS ts_flg via flags[12] and gov_md0..3; original task14 runs bhControlGameOver",
        state="consume2, clear task suppression bit 14, zero four mode bytes",
        failure="preflight rejects truncated instruction or unbound SYS before execution")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhGameOverSet", tofile="event_links.inc:bhGameOverSet"))
    return new, row, patch


def framecheck_source(original):
    """Complete predicate; reached frame borrow follows the original consume6."""
    old = extract(original, "bhFrameCheck")
    new = old
    replacements = [
        ("unsigned int bhFrameCheck()", "static int source_bhFrameCheck(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("int v4, v5;", "int32_t v4, v5;\n    uint32_t frame_bits;\n    int result;"),
        ("O_WRK* e_ip;     // not from DWARF\n    ETTY_WORK* enep; // not from DWARF\n    BH_PWORK* e_ep;  // not from DWARF", "/* Frame borrows remain at each original branch access. */"),
        ("bhScePtr", "(*cursor)"),
        ("*(unsigned short*)(*cursor)", "read16(*cursor)"),
        ("v4 = v3 << 16;", "frame_bits = (uint32_t)v3 << 16;"),
        ("v4 += 32767 + 1;", "frame_bits += 32768u;"),
        ("    switch (v0)", "    memcpy(&v4, &frame_bits, sizeof(v4));\n\n    switch (v0)"),
        ("v5 = plp->frm_no;", "result = event_framecheck_frame(runtime, *cursor, 0u, (unsigned)v1, &v5);\n        if (result) return result;"),
        ("enep = &rom->enep[v1];\n\t\te_ep = &ene[enep->wrk_no];\n\n\t\tv5 = e_ep->frm_no;", "result = event_framecheck_frame(runtime, *cursor, 1u, (unsigned)v1, &v5);\n        if (result) return result;"),
        ("e_ip = &sys->obwp[v1];\n\n\t\tv5 = e_ip->frm_no;", "result = event_framecheck_frame(runtime, *cursor, 2u, (unsigned)v1, &v5);\n        if (result) return result;"),
        ("\t\tbreak;\n    }", "\t\tbreak;\n    default: return -1; /* Native precheck rejects source undefined kind. */\n    }"),
    ]
    for before, after in replacements:
        expected = None if before == "bhScePtr" else 1
        if not new.count(before) or (expected is not None and new.count(before) != expected):
            raise ValueError("FrameCheck source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "plp->", "rom->", "sys->", "ene[", "frm_no", "e_ip", "e_ep", "enep")):
        raise ValueError("FrameCheck unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("FrameCheck inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("FrameCheck full-body inverse mismatch")
    row = dict(function="bhFrameCheck", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x38 direct and FD/F3 conditions; RM2040 event3/table5 eight sealed record0/id91 checks, distinct from LoadWork record1/id96",
        owner="existing player frame, enemy record-to-pool actor frame, bound equipment callback or ordinary object motion frame; no retained borrow",
        state="unsigned byte kind/index/half and LE16 threshold; consume6 before frame read; uint32 low32 16.16 plus any nonzero half reinterpreted int32; signed compare returns original0/1",
        failure="unknown-kind/truncation precheck remains malformed; consumed leaf refusal locks before nested dispatch can restore outer identity; direct late graph and successful nested outer-loop late graph refusals retain their actual accepted identities")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhFrameCheck", tofile="event_links.inc:bhFrameCheck"))
    return new, row, patch


def setdispobj_source(original):
    """Complete display writer; target fields are borrowed after source consume4."""
    old = extract(original, "bhSetDispObj")
    new = old
    replacements = [
        ("unsigned int bhSetDispObj()", "static int source_bhSetDispObj(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("BH_PWORK* e_workp;", "uint32_t *model_flags = NULL;"),
        ("ETTY_WORK* enep; // not from DWARF", "int result;"),
        ("bhScePtr", "(*cursor)"),
        ("e_workp = plp;", "result = event_setdispobj_flags(runtime, *cursor, 0u, (unsigned)v0, &model_flags);\n        if (result) return result;"),
        ("enep = &rom->enep[v0];\n        e_workp = &ene[enep->wrk_no];", "result = event_setdispobj_flags(runtime, *cursor, 1u, (unsigned)v0, &model_flags);\n        if (result) return result;"),
        ("e_workp = (BH_PWORK*)&sys->obwp[v0];", "result = event_setdispobj_flags(runtime, *cursor, 2u, (unsigned)v0, &model_flags);\n        if (result) return result;"),
        ("e_workp = (BH_PWORK*)&sys->itwp[v0];", "result = event_setdispobj_flags(runtime, *cursor, 3u, (unsigned)v0, &model_flags);\n        if (result) return result;"),
        ("e_workp->mdflg", "(*model_flags)"),
    ]
    for before, after in replacements:
        count = new.count(before)
        expected = 2 if before == "e_workp->mdflg" else None if before == "bhScePtr" else 1
        if not count or (expected is not None and count != expected):
            raise ValueError("SetDispObj source seam drift: " + before)
        new = new.replace(before, after)
    if any(token in new for token in ("bhScePtr", "BH_PWORK", "e_workp", "enep", "mdflg")):
        raise ValueError("SetDispObj unmapped source seam")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("SetDispObj inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("SetDispObj full-body inverse mismatch")
    row = dict(function="bhSetDispObj", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x20; RM2040 event3/table5 six sealed callers EVTce0/ce4/cf2/cf6/d3a/d3e, ordinary object13/id1152 and17/id1148",
        owner="existing player/enemy/hand/room model_flags; ordinary delta import to same O_WORK.mdflg/witness and shared draw owner; no retained borrow",
        state="unsigned byte index/kind/value, consume4 before target field access, value0 sets bit1 and any nonzero clears bit1; stored queue freeze difference untouched",
        failure="native malformed unknown-kind/truncation precheck and target callback errors unchanged; consumed owner refusal and late graph negative keep accepted mdflg/cursor and shared terminal lock; pre-execute rejection does not latch")
    patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhSetDispObj", tofile="event_links.inc:bhSetDispObj"))
    return new, row, patch


def message_end_source(original):
    """Complete original scene message cleanup; preserve its consumed prefix."""
    old = extract(original, "bhMesDispEndSet")
    new = old
    replacements = [
        ("unsigned int bhMesDispEndSet()", "static int source_bhMesDispEndSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("{\n", "{\n    int result;\n    uint32_t *state;\n"),
        ("bhScePtr", "(*cursor)"),
        ("sys->mes_ct = 0;", "result = event_message_end_owner(runtime, *cursor);\n    if (result) return result;\n    runtime->message->count = 0;"),
        ("sys->mes_tim", "runtime->message->timer"),
        ("sys->mes_fls", "runtime->message->flash"),
        ("sys->mes_sel = 0;", "runtime->message->selection = 0;\n    runtime->message_selection = runtime->message->selection;"),
        ("sys->st_flg &= ~0x200;", "result = event_message_end_state(runtime, &state);\n    if (result) return result;\n    *state &= ~0x200u;"),
    ]
    for before, after in replacements:
        expected = None if before == "bhScePtr" else 1
        if not new.count(before) or (expected is not None and new.count(before) != expected):
            raise ValueError("MesDispEndSet source seam drift: " + before)
        new = new.replace(before, after)
    if "sys->" in new or "bhScePtr" in new:
        raise ValueError("MesDispEndSet unmapped source owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("MesDispEndSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("MesDispEndSet full-body inverse mismatch")
    row = dict(function="bhMesDispEndSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x5c; RM2040 event8/table10 EVT11a2/RDX165ee2 5c00, original scene skip cleanup",
        owner="existing message_runtime count/timer/flash/selection and live SYS.state_flags; selection cache is a derived mirror; no presentation/voice/pointer/callback reset",
        state="consume2 then four signed32 zero writes then state clear200; preserve count/timer/flash/selection if final state admission refuses",
        failure="missing message/state required -2 at reached access; consumed failure and post-success generic graph refusal share terminal lock; truncation/count/malloc pre-execution refusals stay unconsumed")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhMesDispEndSet",tofile="event_links.inc:bhMesDispEndSet"))
    return new,row,patch


def deferred_bgm_sources(original):
    """Complete deferred BGM callers; source owns reads, cursor and request order."""
    bodies, rows, patches = [], [], []
    for name, width, call, service, caller in (
        ("bhBgmOff2", 2, "StopBgm2();", "event_deferred_bgm_stop(runtime, *cursor)",
         "RM6010 scd1 EVT152/RDX1a53d2 9300, cb23/ETC0 and rm15 SET"),
        ("bhBgmOn2", 4, "PlayBgm2(v0, v2);", "event_deferred_bgm_play(runtime, *cursor, v0, v2)",
         "RM6010 task4/event6/table8 EVT4e6/RDX1a5766 951f0000, ev444 SET, number31/fixed-45"),
        ("bhBgmOn2Ex", 4, "PlayBgm2(v0, v1);", "event_deferred_bgm_play(runtime, *cursor, v0, v1)",
         "Existing shared A7 caller RM3010 scd0 EVT10e/RDXbd24e a7222000, number34/volume-32; no new RM6010 A7 claim"),
    ):
        old = extract(original, name)
        new = old
        signature = "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)"
        replacements = [
            ("unsigned int " + name + "()", signature, 1),
            ("{", "{\n    int result;", 1 if name != "bhBgmOn2" else 2),
            ("bhScePtr", "(*cursor)", None),
            (call, "result = " + service + ";\n    if (result) return result;", 1),
        ]
        for before, after, expected in replacements:
            if not new.count(before) or (expected is not None and new.count(before) != expected):
                raise ValueError(name + " deferred source seam drift: " + before)
            new = new.replace(before, after, 1) if before == "{" else new.replace(before, after)
        new = "\n".join(line.rstrip() for line in new.splitlines())
        if "bhScePtr" in new or call in new:
            raise ValueError(name + " unmapped deferred source service")
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                      source=old[a:b], adapted=new[c:d])
                 for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
                 if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a, b = span["adapted_start"], span["adapted_end"]
            if inverse[a:b] != span["adapted"]:
                raise ValueError(name + " deferred inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old:
            raise ValueError(name + " deferred full-body inverse drift")
        bodies.append(new)
        rows.append(dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans,
            inverse_matches_source=True, caller=caller, consumed_bytes=width,
            owner="same Monitor game_sound_context and original PlayBgm2/StopBgm2 globals; original departure/arrival consumer and existing ADX/session retirement",
            source_order="original unsigned8 reads and selector branch; consume2/4 before callback, original return1 only after service accepted",
            differences="93 requests stop only;95 retains selector byte and fixed-45 in both branches;A7 negates unsigned volume byte without clamp or widening lower admission",
            failure="callback-2 maps malformed-1, other nonzero required-2, missing required-2; leaf and both wrappers retain consumed request/cursor first failure; preconsume count/malloc/fits unlocked",
            root_budget="ALFRED-RETREAT-RETURN-FIX-01/BGM2 historical1/2 -> source-v2 actual2/2; no new root ID or additional old-root budget"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name)))
    return bodies, rows, patches


def sound_stop_sources(original):
    """Complete two original sound retirement callers over the existing owner."""
    bodies, records, patches = [], [], []
    for name, declaration, call, service, caller in (
        ("bhBgmOff", "unsigned int v0;", "StopBgm(v0 * 10);", "event_bgm_stop(runtime, *cursor, v0 * 10)",
         "Event0x16; RM2040 event8/table10 EVT11a6/RDX165ee6 161e, rate300"),
        ("bhSeOff", "unsigned char v0;", "StopNativeEventSe(v0);", "event_native_se_stop(runtime, *cursor, v0)",
         "Event0x18; RM2040 event8/table10 EVT11a8/aa/ac/ae 1800/01/02/03"),
    ):
        old = extract(original, name)
        new = old
        replacements = [
            ("unsigned int " + name + "()", "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
            (declaration, declaration + "\n    int result;"),
            ("bhScePtr", "(*cursor)"),
            (call, "result = " + service + ";\n    if (result) return result;"),
        ]
        for before, after in replacements:
            expected = None if before == "bhScePtr" else 1
            if not new.count(before) or (expected is not None and new.count(before) != expected):
                raise ValueError(name + " source seam drift: " + before)
            new = new.replace(before, after)
        if "bhScePtr" in new or call in new:
            raise ValueError(name + " unmapped source service")
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
            if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b = span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError(name + " inverse drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError(name + " full-body inverse mismatch")
        bodies.append(new)
        records.append(dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
            caller=caller, owner="same Monitor game_sound_context and existing BGM ADX or reversed native event SE slot/MIDI Stop FIFO owner",
            state="original unsigned8 read and local type retained; consume2 before same callback; BgmOff unsigned times10; original return1 after accepted service including authored slot drop",
            failure="missing callback required -2; callback -2 maps malformed -1, other nonzero required -2; consumed and post-success graph refusal share terminal lock; pre-execution truncation/count/malloc stays unconsumed"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="event_links.inc:"+name)))
    return bodies,records,patches


def fade_source(original):
    """Complete original Fade caller; defined32bit color and consumed service seam."""
    old = extract(original, "bhFadeSet")
    new = old
    replacements = [
        ("unsigned int bhFadeSet()", "static int source_bhFadeSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("int v0, v1, v2, v3, v4;", "int v0, v1, v2, v3, v4;\n    int result;"),
        ("bhScePtr", "(*cursor)"),
        ("bhSetScreenFade(v3 | ((v2 << 8) | ((v0 << 24) | (v1 << 16))), v4);",
         "result = event_fade_set(runtime, *cursor, (uint32_t)v3 | (((uint32_t)v2 << 8) | (((uint32_t)v0 << 24) | ((uint32_t)v1 << 16))), (unsigned)v4);\n    if (result) return result;"),
    ]
    for before, after in replacements:
        expected = None if before == "bhScePtr" else 1
        if not new.count(before) or (expected is not None and new.count(before) != expected):
            raise ValueError("FadeSet source seam drift: " + before)
        new = new.replace(before, after)
    if "bhScePtr" in new or "bhSetScreenFade(" in new:
        raise ValueError("FadeSet unmapped source service")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("FadeSet inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("FadeSet full-body inverse mismatch")
    row = dict(function="bhFadeSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event0x36; RM2040 event8/table10 EVT11b0/11be, 36ff00000005 / 360000000005",
        owner="same Monitor set_fade callback and original SYS screen_fade setter/controller; no new fade clock or presentation owner",
        state="original int locals and unsigned8 reads; consume6 before same service; return1 after callback0",
        portability="Channel casts to uint32_t before shifts define intended32bit ARGB, including actual255<<24 ISO C signed UB; unsigned duration cast preserves0..255",
        failure="missing callback or callback-1 required-2; other nonzero malformed-1; consumed or post-success graph refusal terminal latch; pre-execution fits/task/count/malloc stays unconsumed")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhFadeSet",tofile="event_links.inc:bhFadeSet"))
    return new,row,patch


def set_flag_source(original):
    """Complete bhSet over the same live flag banks; byte cursor avoids alignment."""
    old = extract(original, "bhSet")
    new = old
    replacements = [
        ("unsigned int bhSet()", "static int source_bhSet(RecvxEventRuntime *runtime, const unsigned char **cursor)", 1),
        ("int* a0;", "uint32_t *a0;", 1),
        ("unsigned short* a1;", "const unsigned char *a1;\n    unsigned group = 0;\n    int result;", 1),
        ("(unsigned short*)bhScePtr", "*cursor", 1),
        ("a1 += 3;", "a1 += 6;", 1),
        ("bhScePtr = (unsigned char*)a1;", "*cursor = a1;", 1),
        ("a1 -= 3;", "a1 -= 6;", 1),
        ("a1++;", "a1 += 2;", 2),
        ("switch (*a1 >> 8)", "switch (read16(a1) >> 8)", 1),
        ("v1 = *a1;", "v1 = read16(a1);", 2),
        ("a0 += (v1 & 0x3E0) >> 5;", "result = event_set_flag_word(runtime, *cursor, group, (v1 & 0x3E0) >> 5, &a0);\n    if (result) return result;", 1),
        ("v0 = v1 & 0x1F;", "v0 = (int)(v1 & 0x1F);", 1),
        ("0x80000000", "UINT32_C(0x80000000)", 3),
        ("0xFFFFFFFF", "UINT32_MAX", 3),
        ("// no return", "/* Undefined source operation is rejected by dispatch before entry. */\n    return -1;", 1),
    ]
    for before, after, expected in replacements:
        if new.count(before) != expected: raise ValueError("Set source seam drift: " + before)
        new = new.replace(before, after)
    owners = [
        ("(int*)&sys->ev_flg", 1), ("(int*)&sys->ky_flg", 2),
        ("(int*)&sys->ed_flg", 3), ("(int*)&sys->rm_flg", 4),
        ("(int*)&sys->st_flg", 5), ("(int*)&sys->sp_flg", 6),
        ("(int*)sys->it_flg", 7), ("(int*)sys->mp_flg", 8),
        ("(int*)sys->ic_flg", 9), ("(int*)&sys->cb_flg", 10),
        ("(int*)&sys->gm_flg", 11), ("(int*)&sys->ts_flg", 12),
        ("(int*)plp", 13), ("(int*)&plp->stflg", 14),
        ("(int*)&plp->flg2", 15), ("(int*)&sys->ssd_flg", 16),
    ]
    for owner, group in owners:
        before = "a0 = " + owner + ";"
        if new.count(before) != 1: raise ValueError("Set owner drift: " + owner)
        new = new.replace(before, "group = " + str(group) + "u;")
    if any(token in new for token in ("sys->", "plp", "bhScePtr", "unsigned short*")):
        raise ValueError("Set unmapped owner")
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
        if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Set inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Set full-body inverse mismatch")
    row = dict(function="bhSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
        caller="Event05; RM2040 event9/table11 EVT1254/RDX165f94 050517000001 clear SYS.st23/0x100",
        owner="same live flags1..16 words; group13 word0 publishes existing SYS/player views after original write",
        state="original consume6 before bank access; unsigned LE16 reads, word/bit and six MSB-first operations; uint32 word type avoids aliasing/signed conversions",
        portability="byte cursor with read16 preserves halfword reads without host alignment; UINT32_C/MAX define original32bit masks; explicit bounded0..31 int cast preserves shift count; group0/unknown group stays malformed; unknown operation retains prior missing-bank required precedence then malformed; undefined source tail returns-1",
        failure="missing words required-2; out-of-bank malformed-1 at consumed6; successful flag and player publication prefix retained; both wrappers lock consumed/postgraph failures; truncated/undefined/pre-snapshot stays unconsumed")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhSet",tofile="event_links.inc:bhSet"))
    return new,row,patch


def movie_sources(original):
    """Complete movie request/predicate over the existing request and worker."""
    bodies, records, patches = [], [], []
    for name in ("bhMovieStart", "bhMovieCk"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        if name == "bhMovieStart":
            write = "    sys->mvi_no = v0;"
            if new.count(write) != 1: raise ValueError("Movie number source seam drift")
            new = new.replace(write, "    runtime->movie_number = (uint8_t)v0;")
            write = "    sys->cb_flg |= 0x4000000;"
            if new.count(write) != 1: raise ValueError("Movie callback source seam drift")
            new = new.replace(write,
                "    if (!runtime->flags[10].words || !runtime->flags[10].count) return -2;\n"
                "    runtime->flags[10].words[0] |= 0x04000000u;")
        else:
            if new.count("int ret;") != 1 or new.count("    v0 = CheckPlayEndMovie();") != 1:
                raise ValueError("Movie check source seam drift")
            new = new.replace("int ret;", "int ret;\n    int result;")
            new = new.replace("    v0 = CheckPlayEndMovie();",
                "    result = event_movie_check(runtime, bhScePtr, &v0);\n"
                "    if (result) return result;")
        new = new.replace("bhScePtr", "(*cursor)")
        if "sys->" in new or "bhScePtr" in new or "CheckPlayEndMovie()" in new:
            raise ValueError("Unmapped movie source owner")
        new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b = span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]: raise ValueError("Movie inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old: raise ValueError("Movie complete body inverse mismatch")
        bodies.append(new)
        records.append(dict(function=name,complete=True,classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c",source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
            caller="RM5001 event5/table7 EVTae0 movie5 and EVTaee While; adjacent RM5000 event10/table12 EVT8fe/908 movie4",
            owner="same Event movie_number/callback request and unique Monitor movie_task/runtime worker; cue remains derived",
            state=("consume4 then unsigned-byte movie number to uint8 (source int same value domain), then reached callback word OR04000000; return1" if name == "bhMovieStart" else
                "consume6 before existing movie active query; only native0/1 reach original zero/nonzero branch; terminal0 retained"),
            failure="leaf consumed failure locks before nested Ewhile restores identity; dual-wrapper late graph and accepted nested outer-loop failures retain actual prefix; pre-execution refusal unlocked",
            remaining="native MSVC/runtime/current installation/natural route/initial-return/Load/freeze/save/GPU/audio and historical catalog dedup open"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="event_links.inc:"+name)))
    return bodies, records, patches


def enemy_death_progress_sources(original):
    """Complete death-progress callers over shared ed words and reached work fields."""
    bodies, rows, patches = [], [], []
    for name, mask, field_no, variable in (("bhDieCk", 0x3ff, 1, "enemy_flags"),
                                          ("bhEneSetCk", 0x1ff, 0, "enemy_status")):
        old = extract(original, name)
        new = old
        signature = ("static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor,\n"
                     "    int (*field)(void *, unsigned, unsigned, unsigned, uint32_t **), void *context)")
        replacements = [
            ("unsigned int " + name + "()", signature, 1),
            ("int* v0;", "uint32_t *v0;\n    int result;", 1),
            ("unsigned char* a0;", "const unsigned char *a0;", 1),
            ("ETTY_WORK* e_enep;", "uint32_t *" + variable + ";", 1),
            ("bhScePtr", "(*cursor)", None),
            ("*(unsigned short*)(*cursor)", "read16(*cursor)", 1),
            ("(int*)&sys->ed_flg", "runtime->flags[3].words", 1),
        ]
        if name == "bhDieCk":
            replacements += [
                ("if (((v0[(v2 & 0x3FF) >> 5] << (v2 & 0x1F)) < 0) ^ 1)",
                 "result = event_enemy_death_word(runtime, *cursor, (v2 & 0x3FFu) >> 5, &v0);\n"
                 "    if (result) return result;\n\n"
                 "    if (((*v0 << (v2 & 0x1Fu)) & UINT32_C(0x80000000)) == 0u)", 1),
                ("e_enep = &rom->enep[*++a0];", "result = field(context, 1u, (unsigned)*++a0, 1u, &enemy_flags);\n"
                 "        if (result) return result;", 1),
                ("ene[e_enep->wrk_no].flg", "(*enemy_flags)", 1),
                ("v0[(v2 & 0x3E0) >> 5] |= 0x80000000 >> v1;",
                 "*v0 |= UINT32_C(0x80000000) >> v1;", 1),
            ]
        else:
            replacements += [
                ("    BH_PWORK* e_ep; // not from DWARF\n", "", 1),
                ("if (!(((v0[(v2 & 0x1FF) >> 5] << (v2 & 0x1F)) < 0) ^ 1))",
                 "result = event_enemy_death_word(runtime, *cursor, (v2 & 0x1FFu) >> 5, &v0);\n"
                 "    if (result) return result;\n\n"
                 "    if (((*v0 << (v2 & 0x1Fu)) & UINT32_C(0x80000000)) != 0u)", 1),
                ("e_enep = &rom->enep[*++a0];", "result = field(context, 1u, (unsigned)*++a0, 0u, &enemy_status);\n"
                 "        if (result) return result;", 1),
                ("        e_ep = &ene[e_enep->wrk_no];\n", "", 1),
                ("e_ep->stflg", "(*enemy_status)", 1),
            ]
        for before, after, expected in replacements:
            if not new.count(before) or (expected is not None and new.count(before) != expected):
                raise ValueError("Enemy death-progress seam drift: " + name + ": " + before)
            new = new.replace(before, after)
        new = "\n".join(line.rstrip() for line in new.splitlines())
        if any(token in new for token in ("sys->", "rom->", "ene[", "bhScePtr", "unsigned short*", "BH_PWORK", "ETTY_WORK")):
            raise ValueError("Enemy death-progress unmapped owner: " + name)
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                      source=old[a:b], adapted=new[c:d])
                 for tag, a, b, c, d in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
                 if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a, b = span["adapted_start"], span["adapted_end"]
            if inverse[a:b] != span["adapted"]:
                raise ValueError("Enemy death-progress inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old:
            raise ValueError("Enemy death-progress full-body inverse drift")
        bodies.append(new)
        rows.append(dict(function=name, complete=True, classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans,
            inverse_matches_source=True, ed_mask=mask, source_field="flg" if field_no else "stflg",
            caller="RM6010 scd1 EVTfc/100/104/108 and task5/event7 EVT532/536/53a/53e, records3/1/2/0 ed186..189",
            owner="same SYS edit_flags bank and actual source BH_PWORK field borrowed only on original conditional access; host views derived",
            source_order="consume2, unsigned16 ed read, conditional enemy field read/write, consume2 tail; no active/model gate",
            portability="uint32 MSB test defines original signed shift/sign intent; unaligned operand uses LE16 read",
            failure="consumed2/4 and accepted ed/source field prefix retained by leaf and both wrapper locks; preconsume refusal unlocked",
            remaining="MSVC/runtime/natural combat, return/Load/freeze/save/audio visual and historical catalog dedup"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name)))
    return bodies, rows, patches


def mask_request_sources(original):
    bodies,rows,patches = [],[],[]
    for name in ("bhMaskSet", "bhLipSet"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        declaration = re.search(r"[ \t]*ETTY_WORK\* enep;[^\n]*", new).group(0)
        new = new.replace(declaration, "    EventMaskRequestTarget target;\n    int result;")
        actor_declaration = "    BH_PWORK* e_ep;  // not from DWARF" if name == "bhMaskSet" else "\tBH_PWORK* pp;"
        if new.count(actor_declaration) != 1: raise ValueError("Mask request actor declaration drift")
        new = new.replace(actor_declaration, "")
        actor = "e_ep" if name == "bhMaskSet" else "pp"
        before = "    enep = &rom->enep[v1];\n    " + actor + " = &ene[enep->wrk_no];"
        if new.count(before) != 1: raise ValueError("Mask request record source drift")
        new = new.replace(before,
            "    result = event_mask_request_target(runtime, bhScePtr, (unsigned)v1, &target);\n"
            "    if (result) return result;")
        if name == "bhMaskSet":
            before = "    bhSetMask(e_ep, v2, 0);"
            after = "    result = event_mask_request(runtime, &target, (unsigned)v2, 0u, 0u);\n    if (result) return result;"
            unused = "    v0 = *bhScePtr;"
            if new.count(unused) != 1: raise ValueError("MaskSet unused kind drift")
            new = new.replace(unused,unused+"\n    (void)v0; /* Original unused kind operand. */")
        else:
            # One existing checked service performs the consecutive original
            # base write then bhSetLip; no duplicate field write or owner.
            before = "    ((int*)pp->exp0)[4] = v0;\n    \n    bhSetLip(pp, v2);"
            after = "    result = event_mask_request(runtime, &target, (unsigned)v2, 1u, (unsigned)v0);\n    if (result) return result;"
        if new.count(before) != 1: raise ValueError("Mask request service source drift")
        new = new.replace(before,after).replace("bhScePtr","(*cursor)")
        if any(t in new for t in ("rom->", "ene[", "exp0", "BH_PWORK", "ETTY_WORK", "bhSetMask(", "bhSetLip(")):
            raise ValueError("Mask request unmapped source seam")
        new = "\n".join(line.rstrip() for line in new.splitlines())+"\n"
        spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
            source=old[a:b],adapted=new[c:d]) for tag,a,b,c,d in
            difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for s in reversed(spans):
            a,b = s["adapted_start"],s["adapted_end"]
            if inverse[a:b] != s["adapted"]: raise ValueError("Mask request inverse span drift")
            inverse = inverse[:a]+s["source"]+inverse[b:]
        if inverse != old: raise ValueError("Mask request full body inverse mismatch")
        bodies.append(new)
        rows.append(dict(function=name,complete=True,classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c",source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
            caller="RM6000 task0/event4 thirteen3c and same request-owner task3/event7 eight3d; original unsigned operands",
            owner="same actor mask_context/control and existing checked recvx_room_set_mask/lip -> original lower source bodies",
            source_order="consume4 before ETTY/owner; Lip base write immediately precedes lower in one existing service; normal lower0/1 ignored, all prefixes retained",
            failure="leaf and dual-wrapper shared MASK prefix lock; negative host required/malformed retained; preconsume refusal unlocked; old locks win",
            budget="same FACE-CONTROL-PREFIX source-v2 remainingsecondversion, not new root allowance",
            remaining="native compiler/runtime/natural Antarctic task lifecycle/Load/freeze/save/audio visual and historical catalog dedup"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="event_links.inc:"+name)))
    return bodies,rows,patches


def event_init_shadow_source(original):
    old = extract(original, "bhInitSetKage")
    new = old.replace("unsigned int bhInitSetKage()",
        "static int source_bhInitSetKage(const unsigned char **cursor, EventShadowCall *call)")
    new = new.replace("    BH_PWORK* e_ep;", "    uint32_t *flags;\n    int result;")
    new = new.replace("    ETTY_WORK* enep; // not from DWARF", "")
    before = "    enep = &rom->enep[v0];\n    e_ep = &ene[enep->wrk_no];"
    if new.count(before) != 1: raise ValueError("InitSetKage source selection drift")
    new = new.replace(before,
        "    result = event_init_shadow_fields(call, (unsigned)v0, &flags);\n"
        "    if (result) return result;")
    new = new.replace("e_ep->flg", "(*flags)")
    for x,z in (("4.5f","3.5f"),("6.5f","4.5f")):
        before = "bhSetShadow(NULL, (unsigned char*)e_ep, 1, " + x + ", 4.0f, " + z + ");"
        expected = 4 if x == "4.5f" else 1
        if new.count(before) != expected: raise ValueError("InitSetKage allocation branch drift")
        new = new.replace(before,
            "result = event_init_shadow_allocate(call, " + x + ", 4.0f, " + z + ");\n"
            "            if (result) return result;")
    new = new.replace("bhScePtr", "(*cursor)")
    if any(t in new for t in ("rom->", "e_ep", "enep", "bhScePtr", "bhSetShadow(")):
        raise ValueError("InitSetKage unmapped source owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=old[a:b],adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("InitSetKage inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("InitSetKage complete inverse mismatch")
    row = dict(function="bhInitSetKage",complete=True,classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c",source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
        caller="RM6000 scd0 EVT19e/1a2, record0/id93 and record1/id91; Event2f",
        owner="one source BH_PWORK.flg then original source512 bhSetShadow/O_WRK; room flags are derived",
        failure="consume4 then ETTY/flags; OR800 before allocation; full-pool normal drop; consumed cursor and writes retained with terminal replay lock",
        remaining="source comment98.88% matchesGC; bhEff001 type0/legacy alias/fullGS parity and MSVC/runtime/natural route remain open")
    return new,row,"".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhInitSetKage",tofile="event_links.inc:bhInitSetKage"))


def event_skip_set_source(original):
    """Original 6a body over the existing SYS.gm_flg word."""
    old = extract(original, "bhEventSkipSet")
    new = old.replace("unsigned int bhEventSkipSet()",
        "static int source_bhEventSkipSet(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    for write in ("sys->gm_flg |= 0x40000000;", "sys->gm_flg &= ~0x40000000;"):
        if new.count(write) != 1: raise ValueError("EventSkipSet flag write drift")
        new = new.replace(write,
            "if (!runtime->flags[11].words || !runtime->flags[11].count) return -2;\n"
            "        " + write.replace("sys->gm_flg", "runtime->flags[11].words[0]"))
    new = new.replace("bhScePtr", "(*cursor)")
    if "sys->" in new or "bhScePtr" in new: raise ValueError("EventSkipSet unmapped owner")
    new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
    spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=old[a:b], adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("EventSkipSet inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("EventSkipSet inverse mismatch")
    row = dict(function="bhEventSkipSet", complete=True,
        source_file="src/ps2/veronica/prog/event.c", classification="complete-source-production-wired",
        source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="Event6a; RM6000 scd0/table0 EVT12e/RDX17f7ee 6a00; shared zero/nonzero operands",
        owner="same Monitor-bound SYS.gm_flg via flags11; no new input/skip state machine",
        failure="consume2 before reached flag access; leaf and both wrapper exits retain cursor/accepted flag on refusal; pre-execution stays unlocked")
    patch = "".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhEventSkipSet",tofile="event_links.inc:bhEventSkipSet"))
    return new,row,patch



def player_look_sources(original):
    bodies, rows, patches = [], [], []
    for name, caller, first_access in (
        ("bhLookGsetPlStart", "0x40", "((int*)plp->exp1)[0] |= 0x18;"),
        ("bhLookGsetPlStop", "0x41", "v0 = (int*)plp->exp1;"),
    ):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static int source_" + name + "(RecvxEventRuntime *runtime, const unsigned char **cursor)")
        if new.count(first_access) != 1:
            raise ValueError(name + " first EXP1 access drift")
        new = new.replace(first_access,
            "unsigned char *head = recvx_room_actor_graph_player_event_head(runtime->room,\n"
            "        runtime->player_head_workspace);\n"
            "    if (!head) return -2;\n    " + first_access)
        new = new.replace("plp->exp1", "head")
        new = new.replace("*(unsigned short*)bhScePtr", "(float)read16(*cursor)")
        new = new.replace("bhScePtr", "(*cursor)")
        new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
        inverse = new
        for span in reversed(spans):
            a,b = span["adapted_start"],span["adapted_end"]
            if inverse[a:b] != span["adapted"]:
                raise ValueError(name + " inverse span drift")
            inverse = inverse[:a] + span["source"] + inverse[b:]
        if inverse != old:
            raise ValueError(name + " inverse mismatch")
        bodies.append(new)
        rows.append(dict(function=name, complete=True,
            source_file="src/ps2/veronica/prog/event.c", classification="complete-source-production-wired",
            source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
            reversible_spans=spans, inverse_matches_source=True, caller="bhScenarioJmpT " + caller,
            owner="Live player EXP1 shared with bhControlPlayerHead and bhSetHeadRotation",
            failure="Consume 2 before EXP1 admission; retain cursor and refuse replay"))
        patches.append("".join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:" + name,tofile="event_links.inc:" + name)))
    return bodies, rows, patches


def subcontrol_sources(original):
    # Deliberately partial Sub_controll: preserve other native selectors and
    # refuse unsupported ones; do not count this slice as a complete body.
    whole = extract(original, "Sub_controll")
    start = whole.index("    case 143:")
    end = whole.index("    case 146:", start)
    old = whole[start:end]
    if hashlib.sha256(old.encode()).hexdigest() != "7199580c700afa97f5d54f925e6a649536e3a32ec8afbc4cf8e3fb2970d52ee8":
        raise ValueError("SubCtr143 source span drift")
    new = old.replace("bhCetask->work->mnwP = sys->emtp[bhCetask->work->id];",
        "result = event_subcontrol_parent(context, 1);\n        if (result) return result;")
    new = new.replace("((char*)bhCetask->work->exp1)[12] = 1;",
        "result = event_subcontrol_child_mode(context, &child_mode);\n            if (result) return result;\n            *child_mode = 1;")
    new = new.replace("((void**)bhCetask->work->exp1)[215] = sys->emtp[bhCetask->work->id];",
        "result = event_subcontrol_child_bank(context);\n            if (result) return result;")
    fields = {"id":"(*context->fields.id)", "type":"(*context->fields.type)",
        "ct2":"(*context->fields.counter2)", "stflg":"(*context->fields.status_flags)",
        "flg":"(*context->fields.flags)", "mtn_md":"(*context->fields.motion_mode)",
        "mdflg":"(*context->fields.model_flags)", "hokan_rate":"(*context->fields.interpolation_rate)"}
    for i in range(4): fields["mode"+str(i)]="(*context->fields.mode["+str(i)+"])"
    for a,b in fields.items():new=new.replace("bhCetask->work->"+a,b)
    for a,b in [("mode0","mode0"),("mode1","mode1"),("mtn_md","motion_mode"),
                ("mdflg","model_flags"),("hokan_rate","interpolation_rate")]:
        new=new.replace("bhCetask->"+a,"context->task->"+b)
    new=new.replace("bhScePtr","(*cursor)")
    new=new.replace("&= ~0x10000", "&= ~UINT32_C(0x10000)").replace("&= ~0x200000", "&= ~UINT32_C(0x200000)")
    if "bhCetask" in new or "sys->" in new:raise ValueError("Unmapped SubCtr143 owner")
    partial = ("static int source_Sub_controll143(EventSubControl *context, const unsigned char **cursor)\n"
        "{\n    int result;\n    uint8_t *child_mode;\n    switch (**cursor) {\n" + new +
        "    default: return -2;\n    }\n    return 0; /* Original int has no return; caller ignores it. Adapter status only. */\n}\n")
    case147 = whole[whole.index("    case 147:"):whole.index("    case 148:")]
    if hashlib.sha256(case147.encode()).hexdigest() != "8fc3c98b24ffbd65d7e15089d162e390045b168d9b8ca005f56e7541ff241dee":
        raise ValueError("SubCtr147 source span drift")
    modes = case147.replace("        bhCetask->work->mode0 = *bhScePtr;",
        "        result = event_subcontrol_parent(context, 0);\n        if (result) return result;\n"
        "        bhCetask->work->mode0 = *bhScePtr;")
    for field in ("mode0", "mode1", "mode2", "mode3", "type"):
        modes = modes.replace("bhCetask->work->" + field, fields[field])
    modes = modes.replace("bhScePtr", "(*cursor)")
    if "bhCetask" in modes or "sys->" in modes:
        raise ValueError("Unmapped SubCtr147 owner")
    partial147 = ("static int source_Sub_controll147(EventSubControl *context, const unsigned char **cursor)\n"
        "{\n    int result;\n    switch (**cursor) {\n" + modes +
        "    default: return -2;\n    }\n    return 0; /* Adapter status. */\n}\n")
    caller=extract(original,"bhSubCtr")
    adapted=caller.replace("unsigned int bhSubCtr()",
        "static int source_bhSubCtr(EventSubControl *context, const unsigned char **cursor)")
    adapted=adapted.replace("    Sub_controll();",
        "    const int result = **cursor == 147u ? source_Sub_controll147(context, cursor) :\n"
        "        source_Sub_controll143(context, cursor);\n    if (result) return result;")
    adapted=adapted.replace("bhScePtr", "(*cursor)")
    rows=[];patch=[]
    for name,a,b,complete in [("Sub_controll.case143",old,partial,False),
            ("Sub_controll.case147",case147,partial147,False),("bhSubCtr",caller,adapted,True)]:
        spans=[dict(source_start=i,source_end=j,adapted_start=k,adapted_end=l,source=a[i:j],adapted=b[k:l])
            for tag,i,j,k,l in difflib.SequenceMatcher(None,a,b,autojunk=False).get_opcodes() if tag!="equal"]
        inverse=b
        for span in reversed(spans):
            i,j=span["adapted_start"],span["adapted_end"]
            if inverse[i:j]!=span["adapted"]:raise ValueError("SubCtr inverse span drift: " + name)
            inverse=inverse[:i]+span["source"]+inverse[j:]
        if inverse!=a:raise ValueError("SubCtr inverse mismatch: " + name)
        rows.append(dict(function=name,complete=complete,source_sha256=hashlib.sha256(a.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(b.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
            caller="Event67 selector143; RM6010 task10/event9 EVT5e4/5ee/5f8/602; LoadWork records2/0/1/3",
            owner="call-local exact fields of authoritative BH_PWORK; graph-free host compatibility at same accesses; task borrowed without ABI cast",
            failure="opcode1 then parent bank; modes/type; cursor6; ct2 low byte/flags/task; child mode then bank; retained fields last; prefix publication and leaf/both wrapper replay lock",
            scope="selector143 only; Sub_controll slice never counted complete; original no-return becomes adapter status ignored on success"))
        if name == "Sub_controll.case147":
            rows[-1].update(
                caller="Event67 selector147; RM9050 EVT+b00/c08/f4a/fd8/101c/1082",
                owner="selected room enemy BH_PWORK mode/type; graph-free room actor fields",
                failure="consume opcode and selector before first owner access; refusal retains cursor and locks replay",
                scope="selector147 only; mode0..3 and type low byte, no bank or task writes")
        elif complete:
            rows[-1].update(
                caller="Event67 selectors143/147; RM6010 event9 and RM9050 events9/10/11",
                failure="retain cursor and accepted writes on refusal at the original owner access",
                scope="complete bhSubCtr caller; Sub_controll only has source slices for 143 and 147")
        patch.extend(difflib.unified_diff(a.splitlines(True),b.splitlines(True),fromfile="event.c:"+name,tofile="event_links.inc:"+name))
    return [partial,partial147,adapted],rows,patch


def main():
    if source_pin() != PIN:
        raise ValueError("Review event link family before changing the PS2 pin")
    original = source("src/ps2/veronica/prog/event.c")
    bodies, evidence, patches = [], [], []
    map_old = extract(original, "bhMapSystemOn")
    map_new = map_old
    map_edits = [
        ("unsigned int bhMapSystemOn()", "static unsigned int source_bhMapSystemOn(const unsigned char **cursor, unsigned int params[4], uint32_t *callback_flags)"),
        ("bhScePtr", "(*cursor)"),
        ("sys->mp_prm[", "params["),
        ("sys->cb_flg", "(*callback_flags)"),
    ]
    for before, after in map_edits:
        if before not in map_new:
            raise ValueError("MapSystemOn source drift: " + before)
        map_new = map_new.replace(before, after)
    inverse = map_new
    for before, after in map_edits:
        inverse = inverse.replace(after, before)
    if inverse != map_old:
        raise ValueError("MapSystemOn inverse drift")
    bodies.append(map_new)
    evidence.append(dict(function="bhMapSystemOn", complete=True, inverse_matches_source=True,
        source_sha256=hashlib.sha256(map_old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(map_new.encode()).hexdigest(),
        replacements=map_edits, caller="EVT A0 -> next Game bhCheckSubTask",
        owner="live SYS.mp_prm and cb_flg"))
    patches.extend(difflib.unified_diff(map_old.splitlines(True),map_new.splitlines(True),
        fromfile="event.c:bhMapSystemOn",tofile="event_links.inc:bhMapSystemOn"))
    for name, target, parent in (
        ("bhObjLinkSet", "obwp", "enemy"),
        ("bhObjLinkSetEneItem", "itwp", "enemy"),
        ("bhObjLinkSetObjItem", "itwp", "object"),
        ("bhObjLinkSetObjObj", "obwp", "object"),
        ("bhObjLinkSetPly", "obwp", "player"),
        ("bhObjLinkSetPlyItem", "itwp", "player"),
    ):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static unsigned int source_" + name +
            "(const unsigned char **cursor, RecvxRoomRuntimeView *room)")
        if parent == "enemy":
            new = new.replace("BH_PWORK* e_ep;", "uint32_t parent_slot;")
            new = new.replace("ETTY_WORK* enep;", "")
            new = new.replace("enep = &rom->enep[v0];", "parent_slot = room->enemy_pool_slot[v0];")
            new = new.replace("e_ep = &ene[enep->wrk_no];", "")
            new = new.replace(f"sys->{target}[v1].lkwkp = (unsigned char*)e_ep;",
                f"event_link_parent(room, &sys->{target}[v1], RECVX_ROOM_LINK_ENEMY, parent_slot, (uint32_t)v0);")
        elif parent == "object":
            new = new.replace(f"sys->{target}[v1].lkwkp = (unsigned char*)&sys->obwp[v0];",
                f"event_link_parent(room, &sys->{target}[v1], RECVX_ROOM_LINK_OBJECT, (uint32_t)v0, UINT32_MAX);")
        else:
            player_child = "v1" if target == "itwp" else "v0"
            new = new.replace(f"sys->{target}[{player_child}].lkwkp = (unsigned char*)plp;",
                f"event_link_parent(room, &sys->{target}[{player_child}], RECVX_ROOM_LINK_PLAYER, 0u, UINT32_MAX);")
            new = new.replace("sys->obwp[v0]", "room->object_state[v0]")
        new = new.replace("sys->obwp[v1]", "room->object_state[v1]")
        new = new.replace("sys->itwp[v1]", "room->item_state[v1]")
        for old_field, new_field in (("lkono", "link_node"), ("flg", "flags"),
                                     ("lox", "link_offset[0]"), ("loy", "link_offset[1]"),
                                     ("loz", "link_offset[2]")):
            new = new.replace("." + old_field, "." + new_field)
        new = new.replace("bhScePtr", "(*cursor)")
        new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
        if any(token in new for token in ("sys->", "rom->", "e_ep", "enep", "bhScePtr")):
            raise ValueError("Unmapped source owner in " + name)
        bodies.append(new)
        evidence.append({"function": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        if parent == "enemy":
            evidence[-1].update({"owner": "same room child link fields; capture record source generation at lkwkp write",
                "remaining": "shared parent resolver rejects missing/stale allocation; node/model checked only at consumption"})
        if name == "bhObjLinkSetObjObj":
            # Same room-local identity as object->item; preserve every original
            # write, including identity/node/offset updates on detach.
            spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                source=old[a:b], adapted=new[c:d])
                for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
                if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["adapted_start"],span["adapted_end"]
                if inverse[a:b] != span["adapted"]: raise ValueError("Object-link inverse span drift")
                inverse = inverse[:a] + span["source"] + inverse[b:]
            if inverse != old: raise ValueError("Object-link full-body inverse drift")
            evidence[-1].update(complete=True, classification="complete-source-production-wired",
                source_file="src/ps2/veronica/prog/event.c", reversible_spans=spans,
                inverse_matches_source=True,
                caller="Event0x59; RM6050 scd0 EVT+280 parent6/child9, +28c parent5/child8; twelve bytes",
                owner="same room object_state logical parent/node/flags/offset; ordinary scalar/model consumers",
                failure="no model borrow at setter; source-order writes retained; downstream Game failure locks until room retirement",
                remaining="MSVC and runtime; session child0..3/parent3 remain required")
        if name == "bhObjLinkSetPlyItem":
            # Original detach still writes parent, node and all three offsets.
            # Borrow the current player model only in the reached consumer.
            spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                source=old[a:b], adapted=new[c:d])
                for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
                if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["adapted_start"],span["adapted_end"]
                if inverse[a:b] != span["adapted"]: raise ValueError("Player-item link inverse span drift")
                inverse = inverse[:a] + span["source"] + inverse[b:]
            if inverse != old: raise ValueError("Player-item link full-body inverse drift")
            evidence[-1].update(complete=True, classification="complete-source-production-wired",
                source_file="src/ps2/veronica/prog/event.c", reversible_spans=spans,
                inverse_matches_source=True,
                caller="Event0xa3; RM6060 scd0 EVT+3e2 attach/+4a2 detach; scd1 +6b0 detach; item2/id39 player/node5; twelve bytes",
                owner="same room item_state logical PLAYER/index0/node/flags/offset; source item scalar and current session player model consumers",
                failure="source-order writes retained, including detach; no model borrow at setter; downstream item prefix failure locks until retirement",
                remaining="MSVC and runtime; natural entry/return/Load/freeze/profile replacement and full audio/visual acceptance remain open")
        if name == "bhObjLinkSetPly":
            # One original cursor/writer for room objects and session equipment.
            # Borrow at the original parent assignment, after consume2 only.
            new = old.replace("unsigned int bhObjLinkSetPly()",
                "static int source_bhObjLinkSetPly(const unsigned char **cursor, RecvxEventRuntime *runtime)")
            new = new.replace("    int v0; // not from DWARF",
                "    int v0; // not from DWARF\n    uint32_t *flags, *node;\n    float *offset;\n    int result;")
            new = new.replace("    sys->obwp[v0].lkwkp = (unsigned char*)plp;",
                "    result = event_player_link_fields(runtime, (unsigned)v0, &flags, &node, &offset);\n"
                "    if (result) return result;")
            for field, target_field in (("lkono", "(*node)"), ("flg", "(*flags)"),
                    ("lox", "offset[0]"), ("loy", "offset[1]"), ("loz", "offset[2]")):
                new = new.replace("sys->obwp[v0]." + field, target_field)
            new = new.replace("bhScePtr", "(*cursor)")
            new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
            if any(token in new for token in ("sys->", "plp", "bhScePtr", "unsigned short*")):
                raise ValueError("Player object link owner seam drift")
            spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                source=old[a:b], adapted=new[c:d])
                for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
                if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["adapted_start"],span["adapted_end"]
                if inverse[a:b] != span["adapted"]: raise ValueError("Player object link inverse span drift")
                inverse = inverse[:a] + span["source"] + inverse[b:]
            if inverse != old: raise ValueError("Player object link inverse drift")
            bodies[-1] = new
            evidence[-1].update(complete=True, classification="complete-source-production-wired",
                generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
                reversible_spans=spans, inverse_matches_source=True,
                caller="Event0x34; RM2040 event9/table11 EVT11dc/11e8/11f4, hands0/9 and1/13, hair2/5 offset0/1.58/0.77",
                owner="same room ordinary object or current session hands/hair link scalars; call-local borrow at original parent write; detach retains identity",
                failure="consume2 before parent owner access, node/flags/unsigned16 axes retain original cursor/write order; consumed and later graph refusal terminal in both wrappers",
                remaining="missing installed owner required; model/node read only by existing continuous consumer; runtime/return/Load/freeze/save/audio visual open")
        if name in ("bhObjLinkSet", "bhObjLinkSetEneItem"):
            # Resolve the actual ETTY after consume2, then borrow the one child
            # owner at the original lkwkp write. No model read at this setter.
            new = old.replace("unsigned int " + name + "()",
                "static int source_" + name + "(const unsigned char **cursor, RecvxEventRuntime *runtime)")
            new = new.replace("    BH_PWORK* e_ep;  // not from DWARF",
                "    uint32_t parent_slot;\n    uint32_t *flags, *node;\n    float *offset;\n    int result;")
            new = new.replace("    ETTY_WORK* enep; // not from DWARF", "")
            access = "    enep = &rom->enep[v0];\n    e_ep = &ene[enep->wrk_no];"
            if new.count(access) != 1: raise ValueError("Enemy link parent selection drift")
            new = new.replace(access,
                "    result = event_enemy_link_slot(runtime, (unsigned)v0, &parent_slot);\n"
                "    if (result) return result;")
            item = 1 if name == "bhObjLinkSetEneItem" else 0
            write = "    sys->" + target + "[v1].lkwkp = (unsigned char*)e_ep;"
            if new.count(write) != 1: raise ValueError("Enemy link parent write drift")
            new = new.replace(write,
                "    result = event_enemy_link_fields(runtime, " + str(item) + "u, (unsigned)v1,\n"
                "        (unsigned)v0, parent_slot, &flags, &node, &offset);\n"
                "    if (result) return result;")
            for field, value in (("lkono", "(*node)"), ("flg", "(*flags)"),
                                 ("lox", "offset[0]"), ("loy", "offset[1]"), ("loz", "offset[2]")):
                new = new.replace("sys->" + target + "[v1]." + field, value)
            new = new.replace("bhScePtr", "(*cursor)")
            new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
            if any(t in new for t in ("sys->", "rom->", "e_ep", "enep", "bhScePtr", "unsigned short*")):
                raise ValueError("Enemy link unmapped source seam")
            new = "\n".join(line.rstrip() for line in new.splitlines()) + "\n"
            spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
                source=old[a:b],adapted=new[c:d])
                for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["adapted_start"],span["adapted_end"]
                if inverse[a:b] != span["adapted"]: raise ValueError("Enemy link inverse span drift")
                inverse = inverse[:a]+span["source"]+inverse[b:]
            if inverse != old: raise ValueError("Enemy link inverse mismatch")
            bodies[-1] = new
            evidence[-1].update(complete=True,classification="existing-complete-body-source-prefix-rewired",
                source_file="src/ps2/veronica/prog/event.c",
                generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
                reversible_spans=spans,inverse_matches_source=True,
                caller="Event32/53; RM6000 scd0 EVT140/14c/158/164 parent91/93 ordinary children4..7",
                owner="same logical room ordinary/item link or actual session hands/hair; borrow at original lkwkp write; no model read",
                failure="consume2 before ETTY/parent/child access; leaf and both wrappers retain cursor/ordered fields on refusal; no preconsumption lock",
                accounting="already adopted body; no new B/P/M registration",
                remaining="continuous consumers reused; natural route/Load/freeze/save/audio visual open")
        if name in ("bhObjLinkSetObjItem", "bhObjLinkSetObjObj"):
            # Reuse both complete originals; borrow only at their lkwkp write.
            # Their cursor prefixes differ: item2, object3. Preserve both.
            new = old.replace("unsigned int " + name + "()",
                "static int source_" + name + "(const unsigned char **cursor, RecvxEventRuntime *runtime)")
            declaration = "\tint v1;" if name == "bhObjLinkSetObjItem" else "    int v2, v3; // not from DWARF"
            if new.count(declaration) != 1: raise ValueError("Object-parent declaration drift")
            new = new.replace(declaration, declaration + "\n    uint32_t *flags, *node;\n    float *offset;\n    int result;")
            item = 1 if name == "bhObjLinkSetObjItem" else 0
            target = "itwp" if item else "obwp"
            write = "    sys->" + target + "[v1].lkwkp = (unsigned char*)&sys->obwp[v0];"
            if new.count(write) != 1: raise ValueError("Object-parent lkwkp write drift")
            new = new.replace(write,
                "    runtime->pc = (uint32_t)((*cursor) - runtime->data);\n"
                "    result = event_object_link_fields(runtime, " + str(item) + "u, (unsigned)v0, (unsigned)v1, &flags, &node, &offset);\n"
                "    if (result) return result;")
            for field, mapped in (("lkono", "(*node)"), ("flg", "(*flags)"),
                    ("lox", "offset[0]"), ("loy", "offset[1]"), ("loz", "offset[2]")):
                new = new.replace("sys->" + target + "[v1]." + field, mapped)
            new = new.replace("bhScePtr", "(*cursor)").replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
            if any(token in new for token in ("sys->", "bhScePtr", "unsigned short*")):
                raise ValueError("Unmapped object-parent link owner")
            spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
                source=old[a:b], adapted=new[c:d])
                for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes()
                if tag != "equal"]
            inverse = new
            for span in reversed(spans):
                a,b = span["adapted_start"],span["adapted_end"]
                if inverse[a:b] != span["adapted"]: raise ValueError("Object-parent inverse span drift")
                inverse = inverse[:a] + span["source"] + inverse[b:]
            if inverse != old: raise ValueError("Object-parent full-body inverse drift")
            bodies[-1] = new
            evidence[-1] = dict(function=name, complete=True, classification="complete-source-production-wired",
                source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
                generated_sha256=hashlib.sha256(new.encode()).hexdigest(), reversible_spans=spans, inverse_matches_source=True,
                caller="Event52 RM6080 event5/task3 EVT966 object5/item0; Event59 RM6050 scd0 EVT280/28c object6/9 and5/8",
                owner="same room item/object logical parent and link fields; call-local borrow at original lkwkp write; no model read",
                failure="52 consume2 and59 consume3 before parent/child access; both direct scalar transactions retain cursor/fields with existing leaf replay lock; truncation stays unconsumed",
                accounting="existing adopted complete bodies; no new B/P/M registration",
                remaining="existing59 reserved/session restrictions retained;52 installed-parent reads remain downstream; natural entry/return/Load/freeze/save/audio visual open")
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name))
    # Complete reverse object-parent/enemy-child setter. The caller resolves
    # record -> source allocation at the original selection point; model/joint
    # admission remains at the subsequent source consumer.
    enemy_link_old = extract(original, "bhObjLinkSetObjEne")
    enemy_link_new = enemy_link_old.replace("unsigned int bhObjLinkSetObjEne()",
        "static unsigned int source_bhObjLinkSetObjEne(const unsigned char **cursor, BH_PWORK *child, O_WRK *parent)")
    for declaration in ("    BH_PWORK* e_ep;", "    ETTY_WORK* enep; // not from DWARF"):
        enemy_link_new = enemy_link_new.replace(declaration, "")
    enemy_link_new = enemy_link_new.replace("    enep = &rom->enep[v1];", "")
    enemy_link_new = enemy_link_new.replace("    e_ep = (BH_PWORK*)&ene[enep->wrk_no];", "")
    enemy_link_new = enemy_link_new.replace("(unsigned char*)&sys->obwp[v0]", "(unsigned char*)parent")
    enemy_link_new = enemy_link_new.replace("e_ep->", "child->").replace("bhScePtr", "(*cursor)")
    enemy_link_new = enemy_link_new.replace("*(unsigned short*)(*cursor)", "event_enemy_link_read16(*cursor)")
    enemy_link_new = enemy_link_new.replace("    return 1;", "    (void)v0; (void)v1; /* Caller selected the actual source work. */\n    return 1;")
    if any(token in enemy_link_new for token in ("sys->", "rom->", "e_ep", "enep", "bhScePtr", "unsigned short*")):
        raise ValueError("Unmapped reverse enemy link owner")
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=enemy_link_old[a:b],adapted=enemy_link_new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,enemy_link_old,enemy_link_new,autojunk=False).get_opcodes() if tag!="equal"]
    inverse=enemy_link_new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b]!=span["adapted"]:raise ValueError("Reverse enemy link inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=enemy_link_old:raise ValueError("Reverse enemy link inverse drift")
    enemy_link_evidence=dict(function="bhObjLinkSetObjEne",complete=True,
        source_sha256=hashlib.sha256(enemy_link_old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(enemy_link_new.encode()).hexdigest(),
        inverse_matches_source=True,reversible_spans=spans,
        caller="Event opcode0x51 -> room source enemy allocation and ordinary object parent",
        owner="same BH_PWORK link fields; actual room O_WRK pointer plus room-generation witness",
        failure="source cursor and ordered partial writes retained; joint/model checked by original consumers")
    # Complete enemy-parent/enemy-child setter. Resolve both record allocations
    # in the room adapter and retain the original ordered writes and cursor.
    enemy_enemy_old = extract(original, "bhObjLinkSetEneEne")
    enemy_enemy_new = enemy_enemy_old.replace("unsigned int bhObjLinkSetEneEne()",
        "static unsigned int source_bhObjLinkSetEneEne(const unsigned char **cursor, BH_PWORK *child, BH_PWORK *parent)")
    enemy_enemy_new = enemy_enemy_new.replace("\tBH_PWORK* e_ep2;", "")
    enemy_enemy_new = enemy_enemy_new.replace("    ETTY_WORK* enep; // not from DWARF", "")
    for selection in ("    enep = &rom->enep[v1];", "    e_ep2 = &ene[enep->wrk_no];",
                      "    enep = &rom->enep[v0];"):
        enemy_enemy_new = enemy_enemy_new.replace(selection, "")
    enemy_enemy_new = enemy_enemy_new.replace("(unsigned char*)&ene[enep->wrk_no]", "(unsigned char*)parent")
    enemy_enemy_new = enemy_enemy_new.replace("e_ep2->", "child->").replace("bhScePtr", "(*cursor)")
    enemy_enemy_new = enemy_enemy_new.replace("*(unsigned short*)(*cursor)", "event_enemy_link_read16(*cursor)")
    enemy_enemy_new = enemy_enemy_new.replace("    return 1;",
        "    (void)v0; (void)v1; /* Caller selected both actual source works. */\n    return 1;")
    if any(token in enemy_enemy_new for token in ("ene[", "rom->", "e_ep2", "enep", "bhScePtr", "unsigned short*")):
        raise ValueError("Unmapped enemy-enemy link owner")
    enemy_enemy_spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=enemy_enemy_old[a:b],adapted=enemy_enemy_new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,enemy_enemy_old,enemy_enemy_new,autojunk=False).get_opcodes() if tag!="equal"]
    inverse=enemy_enemy_new
    for span in reversed(enemy_enemy_spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b]!=span["adapted"]:raise ValueError("Enemy-enemy link inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=enemy_enemy_old:raise ValueError("Enemy-enemy link inverse drift")
    enemy_enemy_evidence=dict(function="bhObjLinkSetEneEne",complete=True,
        source_sha256=hashlib.sha256(enemy_enemy_old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(enemy_enemy_new.encode()).hexdigest(),
        inverse_matches_source=True,reversible_spans=enemy_enemy_spans,
        caller="Event opcode0x54 -> parent record p1 and child record p2 resolved to actual source allocations",
        owner="same BH_PWORK link fields and room/slot-generation parent witness; no duplicate controller",
        failure="source cursor and ordered writes retained; detach retains parent; model/joint checked by original consumers")
    player_link_old = extract(original, "bhObjLinkSetObjPly")
    player_link_new = player_link_old.replace("unsigned int bhObjLinkSetObjPly()",
        "static unsigned int source_bhObjLinkSetObjPly(const unsigned char **cursor, BH_PWORK *child, O_WRK *parent)")
    player_link_new = player_link_new.replace("(unsigned char*)&sys->obwp[v0]", "(unsigned char*)parent")
    player_link_new = player_link_new.replace("plp->", "child->").replace("bhScePtr", "(*cursor)")
    player_link_new = player_link_new.replace("*(unsigned short*)(*cursor)", "event_enemy_link_read16(*cursor)")
    player_link_new = player_link_new.replace("    return 1;", "    (void)v0; /* Caller selected the source object. */\n    return 1;")
    if any(token in player_link_new for token in ("sys->", "plp->", "bhScePtr", "unsigned short*")):
        raise ValueError("Unmapped object-player link owner")
    player_link_spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=player_link_old[a:b],adapted=player_link_new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,player_link_old,player_link_new,autojunk=False).get_opcodes() if tag!="equal"]
    inverse=player_link_new
    for span in reversed(player_link_spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b]!=span["adapted"]:raise ValueError("Player link inverse span drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse!=player_link_old:raise ValueError("Player link inverse drift")
    player_link_evidence=dict(function="bhObjLinkSetObjPly",complete=True,
        source_sha256=hashlib.sha256(player_link_old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(player_link_new.encode()).hexdigest(),
        inverse_matches_source=True,reversible_spans=player_link_spans,
        caller="Event0x6f -> source player and actual room object",
        owner="same BH_PWORK link fields; room-generation witness index128; source O_WORK consumer",
        failure="ordered writes/cursor retained; joint admission deferred; detach retains parent")
    # Complete nearest-position trigger setter; actor O_WORK remains authoritative.
    old = extract(original, "bhEtcAtariEnePosSet")
    new = old
    replacements = [
        ("unsigned int bhEtcAtariEnePosSet()", "static int source_bhEtcAtariEnePosSet(RecvxEventRuntime *r, const unsigned char **cursor)"),
        ("ATR_WORK *e_etcp;", "RecvxRoomCollisionRecord *e_etcp;"),
        ("BH_PWORK *epw;", "float node[3];\n    int result;"),
        ("POS *e_posp;", "const RecvxRoomPositionView *e_posp;"),
        ("\tETTY_WORK *enep; // not from DWARF", ""),
        ("    enep = &rom->enep[v0];\n    epw = &ene[enep->wrk_no];", "    result = event_enemy_trigger_joint(r, (unsigned)v0, (unsigned)v5, node);\n    if (result) return result;"),
        ("    e_etcp = rom->etcp;\n    e_etcp += v1;", "    result = event_collision_record(r, 1u, (unsigned)v1, &e_etcp);\n    if (result) return result;"),
        ("    e_posp = rom->posp;\n    e_posp += v2;", "    result = event_enemy_trigger_positions(r, (unsigned)v2, (unsigned)v3);\n    if (result) return result;\n    e_posp = &r->room->state.positions[v2];"),
        ("njDistanceP2P((NJS_POINT3*)e_posp, (NJS_POINT3*)&epw->mlwP->owP[v5].mtx[12])", "event_trigger_distance(e_posp, node)"),
        ("    e_posp = rom->posp;\n    e_posp += cnt2;", "    e_posp = &r->room->state.positions[cnt2];"),
        ("cnt < v3", "cnt < (unsigned)v3"),
        ("e_etcp->px", "e_etcp->position[0]"), ("e_etcp->py", "e_etcp->position[1]"), ("e_etcp->pz", "e_etcp->position[2]"),
        ("e_etcp->w", "e_etcp->extent[0]"), ("e_etcp->d", "e_etcp->extent[2]"),
        ("e_posp->px", "e_posp->x"), ("e_posp->py", "e_posp->y"), ("e_posp->pz", "e_posp->z"),
        ("    sys->evt_posno[v4] = cnt2;", "    if (!r->saved_event_positions) return -2;\n    if ((unsigned)v4 >= 4u || (unsigned)v4 >= r->saved_event_position_count) return -1;\n    r->saved_event_positions[v4] = (uint8_t)cnt2;"),
        ("bhScePtr", "(*cursor)"),
    ]
    for before, after in replacements:
        if before not in new: raise ValueError("Enemy trigger position source drift: " + repr(before))
        new = new.replace(before, after)
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b, source=old[i:j], adapted=new[a:b])
        for tag,i,j,a,b in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Enemy trigger inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old: raise ValueError("Enemy trigger inverse drift")
    bodies.append(new)
    evidence.append(dict(function="bhEtcAtariEnePosSet",complete=True,source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),inverse_matches_source=True,reversible_spans=spans,
        caller="RM0110 scenario EVT6ec, enemy4/node9; common opcodeB3",owner="current source mlwP O_WORK matrix / mutable ATR / SYS evt_posno",
        boundary="consume8 before lookup; nearest half-open interval and strict tie; collision XYZ before saved-byte write; failures retain prefix"))
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="event.c:bhEtcAtariEnePosSet",tofile="event_links.inc:bhEtcAtariEnePosSet"))
    # Area predicate reads the admitted live work position; no copied controller.
    old = extract(original, "bhAreaSearchObj")
    new = old.replace("unsigned int bhAreaSearchObj()",
        "static unsigned int source_bhAreaSearchObj(const unsigned char **cursor, const RecvxRoomEntityState *e_workp)")
    start = new.index("    BH_PWORK* e_workp;")
    new = new[:start] + new[start:].replace("    BH_PWORK* e_workp;", "", 1)
    new = new.replace("    ETTY_WORK* enep; // not from DWARF", "")
    start = new.index("    switch (v1)")
    end = new.index("    bhScePtr++;", start)
    new = new[:start] + "    (void)v0; (void)v1;\n\n" + new[end:]
    new = new.replace("bhScePtr", "(*cursor)").replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
    new = new.replace("e_workp->px", "e_workp->position[0]").replace("e_workp->pz", "e_workp->position[2]")
    bodies.append(new)
    evidence.append({"function":"bhAreaSearchObj", "source_sha256":hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(new.encode()).hexdigest(),
        "state":"caller validates and selects same live player/enemy/object/item position; original half-open rectangle and cursor order"})
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhAreaSearchObj",tofile="event_links.inc:bhAreaSearchObj"))
    # Complete camera-hold event leaf. Borrow the same SYS.gm_flg word used by
    # bhSet/bhCk and the existing fixed-examine completion consumer.
    old = extract(original, "bhFixEventCamPly")
    new = old.replace("unsigned int bhFixEventCamPly()",
        "static unsigned int source_bhFixEventCamPly(const unsigned char **cursor, uint32_t *game_flags)")
    new = new.replace("bhScePtr", "(*cursor)").replace("sys->gm_flg", "(*game_flags)")
    bodies.append(new)
    evidence.append({"function": "bhFixEventCamPly", "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                     "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
                     "state": "borrow SYS.gm_flg; zero sets 0x20000, every nonzero value clears it"})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhFixEventCamPly", tofile="event_links.inc:bhFixEventCamPly"))
    # Complete two-byte casing-retirement leaf. The host service is checked;
    # its original cursor movement remains local until the caller accepts.
    old = extract(original, "bhDelYakkyou")
    new = old.replace("unsigned int bhDelYakkyou()",
        "static unsigned int source_bhDelYakkyou(const unsigned char **cursor, "
        "RecvxEventClearCasings clear, void *context, int *service)")
    new = new.replace("bhScePtr", "(*cursor)")
    new = new.replace("bhDeleteYakkyou();", "*service = clear(context);")
    bodies.append(new)
    evidence.append({"function": "bhDelYakkyou", "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                     "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
                     "state": "checked shared casing retirement; second byte ignored as source padding"})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhDelYakkyou", tofile="event_links.inc:bhDelYakkyou"))
    # Adopt complete event leaves; retain original cursor/write ordering.
    old = extract(original, "bhDelObjSe")
    new = old.replace("unsigned int bhDelObjSe()",
        "static unsigned int source_bhDelObjSe(const unsigned char **cursor, "
        "int (*release)(void *, uint8_t), void *context, int *service)")
    new = new.replace("bhScePtr", "(*cursor)")
    new = new.replace("FreeObjectSe(v0);", "*service = release(context, (uint8_t)v0);")
    bodies.append(new)
    evidence.append({"function": "bhDelObjSe", "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                     "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
                     "state": "checked shared object sound retirement; original two-byte instruction"})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhDelObjSe", tofile="event_links.inc:bhDelObjSe"))
    # Complete single-slot stop leaf. Both cursor increments precede the
    # checked service; the runtime publishes this prefix even on refusal.
    old = extract(original, "bhEneSeOff")
    new = old.replace("unsigned int bhEneSeOff()",
        "static unsigned int source_bhEneSeOff(const unsigned char **cursor, "
        "RecvxEventStopEnemySe stop, void *context, int *service)")
    new = new.replace("bhScePtr", "(*cursor)")
    new = new.replace("StopEnemySe(v0);", "*service = stop ? stop(context, (unsigned)v0) : -1;")
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=old[i:j], adapted=new[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = new
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]:
            raise ValueError("Enemy stop inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != old:
        raise ValueError("Enemy stop complete inverse drift")
    bodies.append(new)
    evidence.append({"function": "bhEneSeOff", "complete": True,
        "classification": "complete-source-production-wired",
        "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
        "reversible_spans": spans, "inverse_matches_source": True,
        "caller": "Event opcode0x7a through generation-bound persistent game_sound_context",
        "owner": "existing StopEnemySe and SeInfo; retain EnemySlotInfo identity/flags, EnemyInfo and RequestList",
        "state": "both source cursor increments before checked stop; publish prefix on refusal; shared enemy task/session failure owner"})
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhEneSeOff", tofile="event_links.inc:bhEneSeOff"))
    for name in ("bhPlItemChangeM", "bhPlItemTamaSet"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static unsigned int source_" + name + "(const unsigned char **cursor, uint32_t items[16])")
        new = new.replace("bhScePtr", "(*cursor)").replace("sys->itm", "items")
        new = new.replace("(sys->ply_id * 16)", "0")
        new = new.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
        if "sys->" in new or "unsigned short*" in new:
            raise ValueError("Unmapped item replacement owner")
        bodies.append(new)
        evidence.append({"function": name, "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
                         "generated_sha256": hashlib.sha256(new.encode()).hexdigest(),
                         "state": "borrow active player's 16-word bank; first match in slots2..11, replace entire word; explicit LE16 quantity"})
        patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="event.c:" + name, tofile="event_links.inc:" + name))
    # Player binding has authored writes before the final operand skip.
    old = extract(original, "bhLoadWork")
    a = old.index("        bhCetask->work = plp;")
    z = old.index("        break;", a)
    body = old[a:z]
    adapted = body.replace("        bhCetask->work = plp;", "")
    adapted = adapted.replace("bhCetask->work->mode0", "player->mode[0]")
    adapted = adapted.replace("bhCetask->work->mode2", "player->mode[2]")
    adapted = adapted.replace("*(unsigned char*)&bhCetask->work->mtn_no = 42;",
        "player->motion_number = (player->motion_number & ~0xffu) | 42u;")
    adapted = adapted.replace("        bhCetask->work->stflg |= 0x10000;",
        "        if (!status) return -2;\n        (*status) |= 0x10000;")
    adapted = adapted.replace("bhCetask->work->stflg", "(*status)")
    adapted = adapted.replace("bhCetask->model_cno", "task->model_cno")
    adapted = adapted.replace("        bhCetask->work->flg |= 0x10000;",
        "        if (!flags) return -2;\n        (*flags) |= 0x10000;")
    adapted = adapted.replace("bhScePtr", "(*cursor)")
    generated = ("static inline int source_PlayerLoadWorkPrefix(const unsigned char **cursor,\n"
        "    RecvxRoomActorState *player, RecvxEventTask *task, uint32_t *status, uint32_t *flags)\n{\n" +
        adapted + "    return 0;\n}\n")
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=body[i:j], adapted=generated[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = generated
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Player LoadWork inverse span drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != body or "bhCetask" in generated: raise ValueError("Player LoadWork owner drift")
    bodies.append(generated)
    evidence.append(dict(function="bhLoadWork/case0", complete=False,
        source_sha256=hashlib.sha256(body.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        owner="same native player modes/motion low byte, host player_status_flags and flags13; task model0",
        caller="Event opcode65 player binding; status/flags refusal retains preceding writes/cursor"))
    patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
        fromfile="event.c:bhLoadWork/case0", tofile="event_links.inc:PlayerLoadWorkPrefix"))
    player_control = extract(original, "Player_controll")
    a = player_control.index("    case 128:")
    z = player_control.index("    case 139:", a)
    original_case = player_control[a:z]
    body = original_case[original_case.index("        bhCetask->work->mtn_add"):]
    adapted = body.replace("bhCetask->work->mtn_add", "effect->motion_add")
    adapted = adapted.replace("bhCetask->work->mnwP = (MN_WORK*)sys->plmthp;",
        "if (!bank) return -2;\n        effect->motion_bank = bank;")
    for source_field, field in (("flg", "flags"), ("stflg", "status_flags"),
            ("mode0", "mode"), ("mode1", "mode1"), ("mode2", "mode2"), ("mode3", "mode3")):
        adapted = adapted.replace("bhCetask->work->" + source_field, "effect->" + field)
    generated = "static inline int source_PlayerEffect128(RecvxEffectInstance *effect, const RecvxRoomMotionBank *bank)\n{\n" + adapted + "    return 0;\n}\n"
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=body[i:j], adapted=generated[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = generated
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("PlayerEffect128 inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != body or any(x in generated for x in ("bhCetask", "MN_WORK", "sys->")):
        raise ValueError("PlayerEffect128 owner drift")
    bodies.append(generated)
    evidence.append(dict(function="Player_controll/case128/effect", complete=False,
        source_sha256=hashlib.sha256(body.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="bhPlCtr after LoadWork kind4; same authoritative NONE instance, no player reset/tick",
        owner="live shared512 RecvxEffectInstance; motion_add/motion_bank/modes/flags/status retained in same slot",
        failure="bank refusal after motion_add and flag10; selector unconsumed, existing reset-prefix lock",
        scope="case128 selected-effect slice only; existing Common139 fallthrough; other work owners remain required"))
    patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
        fromfile="event.c:Player_controll/case128", tofile="event_links.inc:PlayerEffect128"))
    a = player_control.index("    case 131:")
    z = player_control.index("    case 140:", a)
    original_case = player_control[a:z]
    body = original_case[original_case.index("        unsigned int"):original_case.index("        break;")]
    adapted = body.replace("bhScePtr", "(*cursor)")
    for i in range(4):
        adapted = adapted.replace("bhCetask->work->mode" + str(i), "mode[" + str(i) + "]")
    adapted = adapted.replace("mode[1] = v1;", "mode[1] = (uint8_t)v1;")
    adapted = adapted.replace("mode[2] = v0;", "mode[2] = (uint8_t)v0;")
    generated = "static inline void source_PlayerCommon131(const unsigned char **cursor, uint8_t mode[4])\n{\n" + adapted + "}\n"
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=body[i:j], adapted=generated[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = generated
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Player131 inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != body or "bhCetask" in generated: raise ValueError("Player131 source owner drift")
    bodies.append(generated)
    evidence.append(dict(function="Player_controll/case131", complete=False,
        source_sha256=hashlib.sha256(body.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="Event Player131 after bhPlCtr task.mode0=1; operands precede player mode accesses"))
    patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
        fromfile="event.c:Player_controll/case131", tofile="event_links.inc:PlayerCommon131"))
    a = player_control.index("    case 140:")
    z = player_control.index("    case 12:", a)
    original_case = player_control[a:z]
    body = original_case[original_case.index("        unsigned int"):original_case.index("        break;")]
    adapted = body.replace("bhScePtr", "(*cursor)")
    adapted = adapted.replace("unsigned int v0;", "uint32_t v0, bits;")
    for i in range(4):
        adapted = adapted.replace("bhCetask->work->mode" + str(i), "player->mode[" + str(i) + "]")
    adapted = adapted.replace("bhCetask->work->ct0", "player->counters[0]")
    adapted = adapted.replace("bhCetask->bpx", "task->bpx").replace("bhCetask->bpz", "task->bpz")
    adapted = adapted.replace("*(unsigned short*)(*cursor)", "read16(*cursor)")
    adapted = adapted.replace("player->mode[2] = v0 + 4;", "player->mode[2] = (uint8_t)(v0 + 4u);")
    adapted = adapted.replace("player->counters[0] = v0 << 16;", "bits = v0 << 16;\n            memcpy(&player->counters[0], &bits, sizeof(bits));")
    adapted = adapted.replace("player->counters[0] = (v0 * -1) << 16;", "bits = (0u - v0) << 16;\n            memcpy(&player->counters[0], &bits, sizeof(bits));")
    adapted = adapted.replace("player->counters[0] |= v0;", "memcpy(&bits, &player->counters[0], sizeof(bits));\n            bits |= v0;\n            memcpy(&player->counters[0], &bits, sizeof(bits));")
    adapted = adapted.replace("player->counters[0] |= v0 * -1;", "memcpy(&bits, &player->counters[0], sizeof(bits));\n            bits |= 0u - v0;\n            memcpy(&player->counters[0], &bits, sizeof(bits));")
    generated = "static inline void source_PlayerCommon140(const unsigned char **cursor, RecvxRoomActorState *player, const RecvxEventTask *task)\n{\n" + adapted + "}\n"
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=body[i:j], adapted=generated[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = generated
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Player140 inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != body or "bhCetask" in generated or "unsigned short*" in generated:
        raise ValueError("Player140 source owner drift")
    bodies.append(generated)
    evidence.append(dict(function="Player_controll/case140", complete=False,
        source_sha256=hashlib.sha256(body.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="Event Player140 same player modes/ct0, preserved source 32bit sign/or; continuous submode admission independent"))
    patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
        fromfile="event.c:Player_controll/case140", tofile="event_links.inc:PlayerCommon140"))
    for selector, following in ((132,143),(143,145),(145,137)):
        a = player_control.index("    case " + str(selector) + ":")
        z = player_control.index("    case " + str(following) + ":", a)
        original_case = player_control[a:z]
        body = original_case[original_case.index("        unsigned int"):original_case.index("        break;")]
        adapted = body.replace("bhScePtr", "(*cursor)")
        bank_read = "bhCetask->work->mnwP = " + ("sys->rmthp;" if selector==145 else "(MN_WORK*)sys->plmthp;")
        adapted = adapted.replace(bank_read, "if (!bank) return -2;\n        player->motion_bank = bank;")
        adapted = adapted.replace("bhCetask->work->mtn_add", "player->motion_add")
        for i in range(4):
            adapted = adapted.replace("bhCetask->work->mode"+str(i), "player->mode["+str(i)+"]")
            adapted = adapted.replace("bhCetask->work->ct"+str(i), "player->counters["+str(i)+"]")
            adapted = adapted.replace("player->mode["+str(i)+"] = v0;", "player->mode["+str(i)+"] = (uint8_t)v0;")
            adapted = adapted.replace("player->counters["+str(i)+"] = v0;", "player->counters["+str(i)+"] = (int32_t)v0;")
        generated = "static inline int source_PlayerCommon"+str(selector)+"(const unsigned char **cursor, RecvxRoomActorState *player, const RecvxRoomMotionBank *bank)\n{\n"+adapted+"    return 0;\n}\n"
        generated = "\n".join(line.rstrip() for line in generated.splitlines())+"\n"
        spans = [dict(source_start=i,source_end=j,adapted_start=a,adapted_end=b,source=body[i:j],adapted=generated[a:b])
            for op,i,j,a,b in difflib.SequenceMatcher(None,body,generated,autojunk=False).get_opcodes() if op!='equal']
        inverse = generated
        for span in reversed(spans):
            a,b=span['adapted_start'],span['adapted_end']
            if inverse[a:b]!=span['adapted']: raise ValueError('Player bank control inverse drift')
            inverse=inverse[:a]+span['source']+inverse[b:]
        if inverse!=body or any(x in generated for x in ('bhCetask','MN_WORK','sys->')):
            raise ValueError('Player bank control owner drift')
        bodies.append(generated)
        evidence.append(dict(function='Player_controll/case'+str(selector),complete=False,
            source_sha256=hashlib.sha256(body.encode()).hexdigest(),generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
            reversible_spans=spans,inverse_matches_source=True,caller='Event player bank control writer; continuous mode5 required independently'))
        patches.extend(difflib.unified_diff(body.splitlines(True),generated.splitlines(True),fromfile='event.c:Player'+str(selector),tofile='event_links.inc:Player'+str(selector)))
    a = player_control.index("    case 139:")
    z = player_control.index("    case 7:", a)
    old_case = player_control[a:z]
    body = old_case[old_case.index("        bhCetask->mode1"):old_case.index("        break;")]
    adapted = body.replace("bhCetask->", "task->").replace("bhScePtr", "(*cursor)")
    generated = "static inline void source_PlayerCommon139(const unsigned char **cursor, RecvxEventTask *task)\n{\n" + adapted + "}\n"
    generated = "\n".join(line.rstrip() for line in generated.splitlines()) + "\n"
    spans = [dict(source_start=i, source_end=j, adapted_start=a, adapted_end=b,
        source=body[i:j], adapted=generated[a:b])
        for op, i, j, a, b in difflib.SequenceMatcher(None, body, generated, autojunk=False).get_opcodes()
        if op != "equal"]
    inverse = generated
    for span in reversed(spans):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("Player139 inverse drift")
        inverse = inverse[:a] + span["source"] + inverse[b:]
    if inverse != body: raise ValueError("Player139 source range drift")
    bodies.append(generated)
    evidence.append(dict(function="Player_controll/case139", complete=False,
        source_sha256=hashlib.sha256(body.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),
        reversible_spans=spans, inverse_matches_source=True,
        caller="Event Player139 and Player128 fallthrough; task-only release, no work dereference"))
    patches.extend(difflib.unified_diff(body.splitlines(True), generated.splitlines(True),
        fromfile="event.c:Player_controll/case139", tofile="event_links.inc:PlayerCommon139"))
    # Complete display setter. Resolve the authoritative status word only
    # after the original four-byte decoder; retain original branch/write order.
    old = extract(original, "bhEffDispSet")
    new = old
    display_replacements = [
        ("unsigned int bhEffDispSet()", "static int source_bhEffDispSet(RecvxEventRuntime *runtime, const unsigned char **cursor)"),
        ("O_WRK* e_ep;", "uint32_t *status, *view;\n    int admission;"),
        ("bhScePtr", "(*cursor)"),
        ("e_ep = &eff[sys->efid[v0]];", "admission = event_effect_display_work(runtime, v0, v1, &status, &view);\n    if (admission) return admission;"),
        ("e_ep->stflg", "(*status)"),
        ("    return 1;", "    *view = *status; /* Derived view; no second controller or import. */\n    return 1;"),
    ]
    checked = []
    for before, after in display_replacements:
        count = new.count(before)
        if not count: raise ValueError("Display source operand drift: " + before)
        new = new.replace(before, after)
        checked.append((before, after, count))
    inverse = new
    for before, after, count in reversed(checked):
        if inverse.count(after) != count: raise ValueError("Display inverse operand drift")
        inverse = inverse.replace(after, before)
    if inverse != old: raise ValueError("Display full-body inverse mismatch")
    bodies.append(new)
    evidence.append(dict(function="bhEffDispSet", complete=True, classification="complete-source-production-wired",
        source_file="src/ps2/veronica/prog/event.c", source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(), replacements=checked, inverse_matches_source=True,
        caller="Event opcode0x43; RM5001 scd0 record6/8 id202 and later hide/show callers; dynamic reach unverified",
        owner="checked room record/shared slot -> ACTOR or SOURCE_FIRE original O_WRK.stflg; NONE/weapon existing status owner; callback only for non-source slots",
        state="record byte, display byte, pad; consume four bytes before lookup; only stflg bit0x01000000; publish one derived status word",
        failure="owner/operand refusal retains consumed cursor and accepted prefix; same room Event source-write lock until bind retirement"))
    patches.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhEffDispSet", tofile="event_links.inc:bhEffDispSet"))
    # Complete black-smoke request and relative object control. Checked seams
    # enter at the original read/write positions and retain accepted prefixes.
    for name in ('bhEffectKokuenSet', 'Obj_controll', 'bhEffectSensyaSet'):
        old = extract(original, name)
        if name == 'bhEffectKokuenSet':
            new = old.replace('unsigned int bhEffectKokuenSet()',
                'static int source_bhEffectKokuenSet(RecvxEventRuntime *runtime, const unsigned char **cursor,\n'
                '    const RecvxEventTask *task, const RecvxRoomEquipmentEffectFields *fields)')
            new = new.replace('    int v0;', '    int v0, result;\n    float root;')
            for source_field, field in (('id','id'), ('flg','flags'), ('mdlver','model_version'),
                ('type','type'), ('flr_no','floor'), ('sx','scale[0]'), ('sy','scale[1]'),
                ('sz','scale[2]'), ('px','position[0]'), ('py','position[1]'),
                ('pz','position[2]'), ('ay','angle_y')):
                new = new.replace('sys->ef.' + source_field, '(*fields->' + field + ')')
            new = new.replace('bhCetask->', 'task->').replace('bhScePtr', '(*cursor)')
            new = new.replace('    v0 = *(*cursor);',
                '    if (!event_script_span(runtime, *cursor, 1u)) return -1;\n    v0 = *(*cursor);')
            for axis in (0, 2):
                target = 'bhEtask[v0].work->mlwP->objP->pos[' + str(axis) + ']'
                for line in list(new.splitlines()):
                    if target in line:
                        prefix = ('        if (!event_script_span(runtime, *cursor, 2u)) return -1;\n'
                            '        result = event_task_model_root_position(runtime, (unsigned)v0, ' + str(axis) + 'u, &root);\n'
                            '        if (result) return result;\n')
                        new = new.replace(line, prefix + line.replace(target, 'root'))
            for line in list(new.splitlines()):
                if '(*fields->position[1]) =' in line:
                    new = new.replace(line, '        if (!event_script_span(runtime, *cursor, 2u)) return -1;\n' + line)
            new = new.replace('*(unsigned short*)(*cursor)', 'read16(*cursor)')
            new = new.replace('    bhSetEffectTb(&sys->ef, NULL, NULL, 0);',
                '    result = event_kokuen_allocate(runtime, fields);\n    if (result) return result;')
        elif name == 'bhEffectSensyaSet':
            new = old.replace('unsigned int bhEffectSensyaSet()',
                'static int source_bhEffectSensyaSet(RecvxEventRuntime *runtime, const unsigned char **cursor, RecvxEventTask *task)')
            new = new.replace('POINT pnt;', 'float point[6];\n    int allocated, result;')
            for field, axis in (('px',0),('py',1),('pz',2),('ox',3),('oy',4),('oz',5)):
                new = new.replace('pnt.' + field, 'point[' + str(axis) + ']')
            new = new.replace('bhScePtr', '(*cursor)')
            before = '    bhCetask->ev_eff_no = bhSetEffect(120, &pnt, (unsigned char*)bhCetask->work, 0);'
            if new.count(before) != 1: raise ValueError('Sensya request source drift')
            new = new.replace(before,
                '    result = event_sensya_allocate(runtime, task, point, &allocated);\n'
                '    if (result) return result;\n'
                '    task->event_effect_number = allocated; /* Original signed int32, including -1. */')
        else:
            new = old.replace('int Obj_controll()',
                'static int source_Obj_controll(RecvxEventRuntime *runtime, const unsigned char **cursor, RecvxEventTask *task)')
            new = new.replace('    unsigned char v0;', '    unsigned char v0;\n    int result;')
            new = new.replace('bhScePtr', '(*cursor)').replace('bhCetask->mode1', 'task->mode1')
            new = new.replace('    v0 = *(*cursor);',
                '    if (!event_script_span(runtime, *cursor, 1u)) return -1;\n    v0 = *(*cursor);', 1)
            new = new.replace('        v0 = *(*cursor);',
                '        if (!event_script_span(runtime, *cursor, 2u)) return -1;\n        v0 = *(*cursor);')
            for axis, field in ((0, 'px'), (2, 'pz')):
                before = '        bhCetask->work->' + field + ' += bhEtask[v0].work->mlwP->objP->pos[' + str(axis) + '];'
                new = new.replace(before, '        result = event_task_relative_add(runtime, task, (unsigned)v0, ' + str(axis) + 'u);\n        if (result) return result;')
            new = new.replace('return; // no value', 'return 1; /* Original caller ignores return value. */')
            end = new.rfind('}')
            new = new[:end] + '    return 1;\n' + new[end:]
        if any(token in new for token in ('sys->', 'bhCetask', 'bhEtask', 'bhScePtr', 'bhSetEffectTb', 'unsigned short*')):
            raise ValueError('Kokuen/relative source seam drift')
        spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
            source=old[a:b], adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != 'equal']
        inverse = new
        for span in reversed(spans):
            a,b = span['adapted_start'],span['adapted_end']
            if inverse[a:b] != span['adapted']: raise ValueError('Kokuen/relative inverse span drift')
            inverse = inverse[:a] + span['source'] + inverse[b:]
        if inverse != old: raise ValueError('Kokuen/relative inverse mismatch')
        bodies.append(new)
        evidence.append(dict(function=name,complete=True,classification='complete-source-production-wired',
            source_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
            reversible_spans=spans,inverse_matches_source=True,
            state='persistent SYS.ef; checked target task enemy pool/mlwP node0; object4+ source position; ordered cursor/writes; failure locks until room Event bind',
            boundary='other target kinds and non-ordinary destination owners required; source-only, no runtime acceptance'))
        patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile='event.c:'+name,tofile='event_links.inc:'+name))
    helper = '''/* Logical lkwkp write: stable room-local identity, no retained host pointer.
 * Admission validates record/slot bounds before entering original setters.
 * Bone/model validation remains at source consumption, including detach. */
static void event_link_parent(const RecvxRoomRuntimeView *room, RecvxRoomEntityState *child,
    unsigned kind, uint32_t index, uint32_t record)
{
    child->link_parent_kind = (uint8_t)kind;
    child->link_parent_index = index;
    memset(&child->link_enemy_identity, 0, sizeof(child->link_enemy_identity));
    if (kind == RECVX_ROOM_LINK_ENEMY && record < room->enemy_count &&
        record < RECVX_ROOM_RUNTIME_MAX_ENEMIES && room->actor_source_valid[record] &&
        room->actor_source_identity[record].slot == index)
        child->link_enemy_identity = room->actor_source_identity[record];
    child->linked_enemy_slot = kind == RECVX_ROOM_LINK_ENEMY ? index : UINT32_MAX;
    child->link_valid = 1;
}
'''
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text() + "*/\n"
    out = WORKSPACE / "source/build/generated"
    out.mkdir(parents=True, exist_ok=True)
    old = extract(original, "bhInitModelSet")
    new = old.replace("unsigned int bhInitModelSet()",
        "static inline int source_bhInitModelSet(void *context, "
        "int (*borrow)(void *, unsigned, unsigned, unsigned, uint32_t **), "
        "const unsigned char **cursor, int *sleep, "
        "unsigned stage, unsigned room_number, unsigned room_case)")
    declaration = "    unsigned int v2, v3, v4;"
    if new.count(declaration) != 1: raise ValueError("InitModelSet declaration drift")
    new = new.replace(declaration, declaration + "\n    uint32_t *status, *flags;\n    int result;")
    for declaration in ("BH_PWORK* e_ep;", "O_WRK* e_ip;", "ETTY_WORK* enep; // not from DWARF"):
        new = new.replace(declaration, "")
    for statement in ("enep = &rom->enep[v3];", "e_ep = &ene[enep->wrk_no];",
                       "e_ip = &sys->obwp[v3];", "e_ip = &sys->itwp[v3];"):
        new = new.replace(statement, "")
    # Guard each reached field, after the source cursor and any earlier writes.
    # field0 is stflg; field1 is the enemy flg read/write, never an active gate.
    for field, replacement, ordinal, expected in (
            ("plp->stflg", "(*status)", 0, 2),
            ("e_ep->stflg", "(*status)", 0, 2),
            ("e_ip->stflg", "(*status)", 0, 4),
            ("e_ep->flg", "(*flags)", 1, 3)):
        if new.count(field) != expected: raise ValueError("InitModelSet field drift: " + field)
        lines = []
        for line in new.splitlines(True):
            if field in line:
                if line.count(field) != 1: raise ValueError("InitModelSet combined field")
                indent = line[:len(line) - len(line.lstrip())]
                name = "flags" if ordinal else "status"
                lines.append(indent + "result = borrow(context, v2, v3, " + str(ordinal) + "u, &" + name + ");\n" +
                             indent + "if (result) return result;\n")
                line = line.replace(field, replacement)
            lines.append(line)
        new = "".join(lines)
    if new.count("pl_sleep_cnt = 2;") != 1: raise ValueError("InitModelSet sleep drift")
    new = new.replace("pl_sleep_cnt = 2;", "if (!sleep) return -2;\n                (*sleep) = 2;")
    for old_field, field in (("sys->stg_no", "stage"), ("sys->rom_no", "room_number"),
                              ("sys->rcase", "room_case"), ("bhScePtr", "(*cursor)")):
        new = new.replace(old_field, field)
    if any(token in new for token in ("sys->", "rom->", "plp->", "e_ep", "e_ip", "enep", "bhScePtr", "pl_sleep_cnt")):
        raise ValueError("Unmapped model-set owner")
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=old[a:b],adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("InitModelSet inverse drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old: raise ValueError("InitModelSet inverse mismatch")
    model_set = new
    model_evidence = dict(function="bhInitModelSet",complete=True,
        source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
        reversible_spans=spans,inverse_matches_source=True,
        caller="Event0x24; RM1090 event11/12/13 enemy/object/player show-hide",
        owner="call-local reached-field borrow of existing player/session or generation-checked source work; views/witness derive only borrowed fields",
        failure="four-byte cursor before work; stflg before enemy flg or special sleep; retained prefix and both wrapper exits use existing interpreter lock")
    model_patch = "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
        fromfile="event.c:bhInitModelSet", tofile="event_common_type.h:bhInitModelSet"))
    # Complete shadow-switch leaf: borrow the selected owner's stflg without
    # casting host objects to BH_PWORK or retaining another shadow state.
    shadow_old = extract(original, "bhKageSwSet")
    shadow = shadow_old.replace("unsigned int bhKageSwSet()",
        "static unsigned int source_bhKageSwSet(const unsigned char **cursor, uint32_t *status)")
    for declaration in ("BH_PWORK* e_ep;", "O_WRK* e_ip;", "ETTY_WORK* enep; // not from DWARF"):
        shadow = shadow.replace(declaration, "")
    for statement in ("enep = &rom->enep[v3];", "e_ep = &ene[enep->wrk_no];",
                      "e_ep = (BH_PWORK*)&sys->obwp[v3];", "e_ep = (BH_PWORK*)&sys->itwp[v3];"):
        shadow = shadow.replace(statement, "")
    for field in ("plp->stflg", "e_ep->stflg"):
        shadow = shadow.replace(field, "(*status)")
    shadow = shadow.replace("bhScePtr", "(*cursor)")
    shadow = shadow.replace("return 1;", "(void)v3; /* Record lookup is checked by the borrowing caller. */\n    return 1;")
    if any(token in shadow for token in ("sys->", "rom->", "plp->", "e_ep", "e_ip", "enep", "bhScePtr")):
        raise ValueError("Unmapped shadow-switch owner")
    shadow_evidence = {"function": "bhKageSwSet", "source_sha256": hashlib.sha256(shadow_old.encode()).hexdigest(),
                       "generated_sha256": hashlib.sha256(shadow.encode()).hexdigest()}
    shadow_patch = "".join(difflib.unified_diff(shadow_old.splitlines(True), shadow.splitlines(True),
        fromfile="event.c:bhKageSwSet", tofile="event_common_type.h:bhKageSwSet"))
    # Complete enemy render-pass selector; borrow live BH_PWORK.mdflg.
    render_old = extract(original, "bhEneRenderSet")
    render = render_old.replace("unsigned int bhEneRenderSet()",
        "static unsigned int source_bhEneRenderSet(const unsigned char **cursor, uint32_t *model_flags)")
    for declaration in ("BH_PWORK* epw;", "ETTY_WORK* enep;"):
        render = render.replace(declaration, "")
    for statement in ("enep = &rom->enep[v0];", "epw = &ene[enep->wrk_no];"):
        render = render.replace(statement, "")
    render = render.replace("bhScePtr", "(*cursor)").replace("epw->mdflg", "(*model_flags)")
    render = render.replace("return 1;", "(void)v0; /* Caller checked record-to-live-pool identity. */\n    return 1;")
    render_evidence = {"function":"bhEneRenderSet", "complete":True,
        "classification":"complete-source-production-wired",
        "source_sha256":hashlib.sha256(render_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(render.encode()).hexdigest(),
        "caller":"Event opcode0xa5 initial/return entry and rescue tasks",
        "owner":"generation-checked live BH_PWORK.mdflg, room entity is derived view",
        "consumer":"bhDrawEnemy mdflg0x200 gate against SYS.st_flg0x20; native actor/morph/shadow presentation"}
    render_patch = "".join(difflib.unified_diff(render_old.splitlines(True),render.splitlines(True),
        fromfile="event.c:bhEneRenderSet",tofile="event_common_type.h:bhEneRenderSet"))
    # Common50 is a complete scalar leaf: it only writes the low type byte.
    # Borrow the authoritative field directly; never mutate an imported record.
    common = extract(original, "Common_controll")
    hand_motion, hand_motion_evidence, hand_motion_patch = hand_motion_sources(common)
    player_motion, player_motion_evidence, player_motion_patch = hand_motion_sources(common, player=True)
    hand_motion += "\n" + player_motion
    hand_motion_evidence += player_motion_evidence
    hand_motion_patch += player_motion_patch
    angle_reader, angle_reader_evidence, angle_reader_patch = equipment_angle_reader(common)
    interpolation, interpolation_evidence, interpolation_patch = equipment_interpolation(common)
    node_writers, node_writers_evidence, node_writers_patch = equipment_node_writers(common)
    enemy_nodes, enemy_nodes_evidence, enemy_nodes_patch = enemy_node_writers(common)
    frame_path, frame_path_evidence, frame_path_patch = equipment_frame_path(common)
    task_operands, task_operands_evidence, task_operands_patch = equipment_task_operands(common)
    control_fields, control_fields_evidence, control_fields_patch = equipment_control_fields(common)
    path51, path51_evidence, path51_patch = equipment_path51(common)
    mode_old = common[common.index("        case 53:"):common.index("        case 51:")]
    mode_body = mode_old[mode_old.index("            int v0;"):mode_old.rindex("        }")]
    mode_body = mode_body.replace("bhScePtr", "(*cursor)")
    mode_body = mode_body.replace("((BH_PWORK *)bhCetask->work->exp1)->mtn_md", "(*child_mode)")
    mode_body = mode_body.replace("bhCetask->work->mtn_md", "(*mode)")
    mode_body = mode_body.replace("bhCetask->work->id == 0x1", "child_mode != NULL")
    mode_generated = ("static inline void source_Common53(const unsigned char **cursor, "
        "uint32_t *mode, uint32_t *child_mode)\n{\n" + mode_body + "}\n")
    if "bhCetask" in mode_generated:
        raise ValueError("Unmapped Common53 source owner")
    mode_evidence = {"function":"Common_controll/case53",
        "source_sha256":hashlib.sha256(mode_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(mode_generated.encode()).hexdigest(),
        "state":"borrow authoritative mtn_md; caller requires ID1 primary child; original write/cursor order"}
    mode_patch = "".join(difflib.unified_diff(mode_old.splitlines(True),mode_generated.splitlines(True),
        fromfile="event.c:Common53",tofile="event_common_type.h:Common53"))
    # Parent bit0x20 precedes the first ID1 child dereference.
    reached53 = mode_generated.replace("static inline void source_Common53", "static inline int source_ReachedCommon53")
    reached53 = reached53.replace("uint32_t *mode, uint32_t *child_mode)",
        "uint32_t *mode, int has_child, int (*select)(void *, uint32_t **), void *context)")
    reached53 = reached53.replace("child_mode != NULL", "has_child")
    needle53 = "\n            if (has_child)"
    if reached53.count(needle53) != 1: raise ValueError("Common53 first child seam drift")
    reached53 = reached53.replace(needle53,
        "\n            uint32_t *child_mode = NULL;\n"
        "            if (has_child) {\n"
        "                const int admitted = select(context, &child_mode);\n"
        "                if (admitted) return admitted;\n"
        "            }\n" + needle53, 1)
    reached53 = reached53.rsplit("}\n", 1)[0] + "    return 0;\n}\n"
    range53 = mode_old[mode_old.index("            int v0;"):mode_old.rindex("        }")]
    spans53 = []
    for tag, a, b, c, d in difflib.SequenceMatcher(a=range53, b=reached53, autojunk=False).get_opcodes():
        if tag != "equal": spans53.append(dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,source=range53[a:b],adapted=reached53[c:d]))
    inverse53 = reached53
    for span in reversed(spans53):
        a, b = span["adapted_start"], span["adapted_end"]
        if inverse53[a:b] != span["adapted"]: raise ValueError("Common53 inverse span drift")
        inverse53 = inverse53[:a] + span["source"] + inverse53[b:]
    if inverse53 != range53: raise ValueError("Common53 inverse range drift")
    reached53_evidence = dict(source_case_sha256=hashlib.sha256(mode_old.encode()).hexdigest(),
        source_range_sha256=hashlib.sha256(range53.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(reached53.encode()).hexdigest(),
        inverse_spans=spans53,inverse_matches_source_range=True,
        owner="source parent mtn_md bit0x20 before synchronous ID1 child generation admission")
    mode_patch += "".join(difflib.unified_diff(range53.splitlines(True),reached53.splitlines(True),
        fromfile="event.c:Common53.reached-range",tofile="event_common_type.h:ReachedCommon53"))
    angle_functions, angle_evidence, angle_patches = [], [], []
    for selector, following in ((15, 16), (16, 36)):
        angle_start = common.index(f"\n        case {selector}:\n        {{") + 1
        angle_end = common.index(f"\n        case {following}:", angle_start) + 1
        angle_old = common[angle_start:angle_end]
        angle_body = angle_old[angle_old.index("            int v0;"):angle_old.rindex("        }")]
        angle_body = angle_body.replace("bhScePtr", "(*cursor)")
        angle_body = angle_body.replace("unsigned char* a0;", "const unsigned char* a0;")
        angle_body = angle_body.replace("= v0 * 182.04445f;", "= (int)(v0 * 182.04445f);")
        for axis, name in enumerate(("ax", "ay", "az")):
            angle_body = angle_body.replace(f"bhCetask->b{name}", f"signs[{axis}]")
            angle_body = angle_body.replace(f"bhCetask->work->{name}b", f"(*previous[{axis}])")
            angle_body = angle_body.replace(f"bhCetask->work->{name}", f"(*angles[{axis}])")
        angle_body = angle_body.replace("bhCetask->work->mlwP->objP->ang", "node_angles")
        angle_body = angle_body.replace("bhCetask->work->mlwP->objP[0x1].ang", "node_angles")
        angle_generated = (f"static inline void source_Common{selector}(const unsigned char **cursor, " +
            ("int *angles[3], int *previous[3], const unsigned char signs[3], " if selector == 15 else "") +
            "int node_angles[3])\n{\n" + angle_body + "}\n")
        if "bhCetask" in angle_generated:
            raise ValueError(f"Unmapped Common{selector} angle owner")
        angle_functions.append(angle_generated)
        angle_evidence.append({"function":f"Common_controll/case{selector}",
            "source_sha256":hashlib.sha256(angle_old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(angle_generated.encode()).hexdigest(),
            "state":"borrow checked work/previous/node angles; original cursor/write order; explicit float-to-int truncation; const disk view"})
        angle_patches.extend(difflib.unified_diff(angle_old.splitlines(True),angle_generated.splitlines(True),
            fromfile=f"event.c:Common{selector}",tofile=f"event_common_type.h:Common{selector}"))
    # Common15 root-X/backup writes precede its first mlwP node read.
    reached15 = angle_functions[0].replace("static inline void source_Common15", "static inline int source_ReachedCommon15")
    reached15 = reached15.replace("int node_angles[3])", "int (*select)(void *, int **), void *context)")
    needle15 = "            node_angles[0x0] ="
    if reached15.count(needle15) != 1:raise ValueError("Common15 reached node seam drift")
    reached15 = reached15.replace(needle15, "            int *node_angles = NULL;\n            const int admitted = select(context, &node_angles);\n            if (admitted) return admitted;\n" + needle15)
    reached15 = reached15.rsplit("}\n", 1)[0] + "    return 0;\n}\n"
    start15 = common.index("\n        case 15:\n        {") + 1
    end15 = common.index("\n        case 16:", start15) + 1
    case15 = common[start15:end15]
    range15 = case15[case15.index("            int v0;"):case15.rindex("        }")]
    spans15 = []
    for tag, a, b, c, d in difflib.SequenceMatcher(None, range15, reached15, autojunk=False).get_opcodes():
        if tag != "equal":spans15.append(dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d, source=range15[a:b], adapted=reached15[c:d]))
    inverse15 = reached15
    for span in reversed(spans15):
        c, d = span['adapted_start'], span['adapted_end']
        if inverse15[c:d] != span['adapted']:raise ValueError('Common15 inverse drift')
        inverse15 = inverse15[:c] + span['source'] + inverse15[d:]
    if inverse15 != range15:raise ValueError('Common15 inverse mismatch')
    reached15_evidence = dict(function='Common_controll/case15/reached-node', complete=False,
        source_case_sha256=hashlib.sha256(case15.encode()).hexdigest(), source_range_sha256=hashlib.sha256(range15.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(reached15.encode()).hexdigest(), inverse_spans=spans15, inverse_matches_source_range=True)
    angle_functions.append(reached15)
    angle_patches.extend(difflib.unified_diff(range15.splitlines(True), reached15.splitlines(True), fromfile='event.c:Common15', tofile='event_common_type.h:ReachedCommon15'))
    old = common[common.index("        case 50:"):common.index("        case 47:")]
    body = old[old.index("            bhScePtr++;"):old.index("        break;")]
    body = body.replace("bhScePtr", "(*cursor)")
    body = body.replace("&bhCetask->work->type", "type")
    generated = "static void source_Common50(const unsigned char **cursor, uint16_t *type)\n{\n" + body + "}\n"
    node_old = common[common.index("        case 38:"):common.index("        case 0:", common.index("        case 38:"))]
    node_body = node_old[node_old.index("            int v0;"):node_old.rindex("        }")]
    node_body = node_body.replace("bhScePtr", "(*cursor)")
    node_body = node_body.replace("*(unsigned short *)(*cursor)",
        "(float)((unsigned)(*cursor)[0] | ((unsigned)(*cursor)[1] << 8))")
    node_body = node_body.replace("bhCetask->work->mlwP->objP[v0].pos", "position")
    node_body += "    (void)v0; /* Selected node storage is checked by the caller. */\n"
    node_generated = "static inline void source_Common38(const unsigned char **cursor, float position[3])\n{\n" + node_body + "}\n"
    if "bhCetask" in node_generated or "unsigned short *" in node_generated:
        raise ValueError("Unmapped Common38 node/unaligned disk read")
    node_evidence = {"function":"Common_controll/case38",
        "source_sha256":hashlib.sha256(node_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(node_generated.encode()).hexdigest(),
        "state":"borrow checked mlwP node position; unsigned LE16 magnitudes/sign bits; no model evaluation"}
    visibility_old = common[common.index("        case 42:"):common.index("        case 41:")]
    visibility_body = visibility_old[visibility_old.index("            bhScePtr++;"):visibility_old.rindex("        }")]
    visibility_body = visibility_body.replace("bhScePtr", "(*cursor)").replace("            owk += v1;", "            (void)v1; /* Caller selected and checked node. */")
    visibility_body = visibility_body.replace("owk->flg", "(*flags)").replace("                break;", "                return;")
    visibility_generated = "static inline void source_Common42(const unsigned char **cursor, uint32_t *flags)\n{\n    int v0, v1;\n" + visibility_body + "}\n"
    visibility_evidence = {"function":"Common_controll/case42", "source_sha256":hashlib.sha256(visibility_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(visibility_generated.encode()).hexdigest(),
        "owner":"checked current model O_WORK flag; player work imported by existing source binding, no model tick"}
    (out / "event_common_type.h").write_text(notice + "#pragma once\n#include <stdint.h>\n#include <stddef.h>\n#include <string.h>\n#include <math.h>\n#include \"versions/ps2/runtime/event_runtime.h\"\n" + model_set + "\n" + shadow + "\n" + render + "\n" + generated + "\n" + mode_generated + "\n" + reached53 + "\n" + node_generated + "\n" + visibility_generated + "\n" + "\n".join(angle_functions) + "\n" + hand_motion + "\n" + angle_reader + "\n" + interpolation + "\n" + node_writers + "\n" + frame_path + "\n" + task_operands + "\n" + control_fields + "\n" + path51 + "\n" + enemy_nodes,
        encoding="utf-8", newline="\n")
    (out / "event_common_type.json").write_text(json.dumps({"upstream": PIN,
        "model_set": model_evidence, "shadow_switch": shadow_evidence, "enemy_render":render_evidence, "node_position":node_evidence, "node_visibility":visibility_evidence,
        "motion_flags":mode_evidence, "reached_motion_flags":reached53_evidence, "hand_motion":hand_motion_evidence, "equipment_angle_reader":angle_reader_evidence, "equipment_interpolation":interpolation_evidence, "equipment_node_writers":node_writers_evidence, "enemy_node_writers":enemy_nodes_evidence, "reached_angle15":reached15_evidence, "equipment_frame_path":frame_path_evidence, "equipment_task_operands":task_operands_evidence, "equipment_control_fields":control_fields_evidence, "equipment_path51":path51_evidence,
        "model_angles":angle_evidence,
        "function": "Common_controll/case50", "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
        "generated_sha256": hashlib.sha256(generated.encode()).hexdigest(),
        "state": "borrowed authoritative uint16_t type field; little-endian low-byte write"}, indent=2) + "\n",
        encoding="utf-8", newline="\n")
    (out / "event_common_type.patch").write_text("".join(difflib.unified_diff(old.splitlines(True),
        generated.splitlines(True), fromfile="event.c:Common50", tofile="event_common_type.h")) + model_patch + shadow_patch + render_patch +
        "".join(difflib.unified_diff(node_old.splitlines(True),node_generated.splitlines(True),
            fromfile="event.c:Common38",tofile="event_common_type.h:Common38")) + "".join(angle_patches) + mode_patch + hand_motion_patch + angle_reader_patch + interpolation_patch + node_writers_patch + enemy_nodes_patch + frame_path_patch + task_operands_patch + control_fields_patch + path51_patch + "".join(difflib.unified_diff(visibility_old.splitlines(True), visibility_generated.splitlines(True), fromfile="event.c:Common42", tofile="event_common_type.h:Common42")),
        encoding="utf-8", newline="\n")


    # Complete side-effecting B1 predicate over checked source angle storage.
    dpos_old = extract(original, "bhObjDposCk")
    dpos_new = dpos_old.replace("unsigned int bhObjDposCk()",
        "static int source_bhObjDposCk(EventObjDposCall *call, const unsigned char **cursor, int **written, char *error, size_t error_size)")
    dpos_replacements = [
        ("    BH_PWORK *e_ep;", ""),
        ("    NJS_CNK_OBJECT *objP;", ""),
        ("\tETTY_WORK *enep; // not from DWARF", ""),
        ("    O_WRK *op;       // not from DWARF", ""),
        ("        op = &sys->obwp[v0];", "        int *angle = NULL;\n        const int selected = event_obj_dpos_select(call, (unsigned)v0, 0u, &angle, error, error_size);\n        if (selected) return selected;\n        *written = angle;"),
        ("        enep = &rom->enep[v0];\n        e_ep = &ene[enep->wrk_no];\n\n        objP = e_ep->mdl->objP;\n        objP += v4;", "        int *angle = NULL;\n        const int selected = event_obj_dpos_select(call, (unsigned)v0, (unsigned)v4, &angle, error, error_size);\n        if (selected) return selected;\n        *written = angle;"),
        ("bhScePtr", "(*cursor)"),
        ("op->ay", "(*angle)"),
        ("objP->ang[0]", "(*angle)"),
        ("v2 * (65536.0f / 360.0f)", "(int)(v2 * (65536.0f / 360.0f))"),
        ("v3 * (65536.0f / 360.0f)", "(int)(v3 * (65536.0f / 360.0f))"),
        ("(short)(*angle)", "event_common_angle_low((*angle))"),
        ("(short)eay2", "event_common_angle_low(eay2)"),
        ("(short)eay", "event_common_angle_low(eay)"),
        ("(unsigned short)", "(uint16_t)"),
    ]
    for before, after in dpos_replacements:
        if before not in dpos_new: raise ValueError("ObjDpos source drift: " + repr(before))
        dpos_new = dpos_new.replace(before, after)
    if any(token in dpos_new for token in ("sys->", "rom->", "ene[", "objP", "bhScePtr", "(short)")):
        raise ValueError("Unmapped ObjDpos source access")
    dpos_spans = [dict(source_start=a, source_end=b, adapted_start=c, adapted_end=d,
        source=dpos_old[a:b], adapted=dpos_new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,dpos_old,dpos_new,autojunk=False).get_opcodes() if tag != "equal"]
    dpos_inverse = dpos_new
    for span in reversed(dpos_spans):
        a,b = span["adapted_start"],span["adapted_end"]
        if dpos_inverse[a:b] != span["adapted"]: raise ValueError("ObjDpos inverse span drift")
        dpos_inverse = dpos_inverse[:a] + span["source"] + dpos_inverse[b:]
    if dpos_inverse != dpos_old: raise ValueError("ObjDpos full body inverse drift")
    (out/"event_obj_dpos.inc").write_text(notice+dpos_new+"\n",encoding="utf-8",newline="\n")
    (out/"event_obj_dpos.json").write_text(json.dumps({"upstream":PIN,"function":{
        "function":"bhObjDposCk","complete":True,"classification":"complete-source-production-wired",
        "source_file":"src/ps2/veronica/prog/event.c","source_sha256":hashlib.sha256(dpos_old.encode()).hexdigest(),
        "generated_sha256":hashlib.sha256(dpos_new.encode()).hexdigest(),"reversible_spans":dpos_spans,"inverse_matches_source":True,
        "caller":"opcode B1 directly and original While/Ewhile/Ewhile2 predicate; RM1090 event8/9",
        "owner":"same session root ay for slots0..2, source O_WRK.ay for ordinary/id52, or record->pool BH_PWORK.mdl[0].objP[node].ang[0]; derived publication only",
        "failure":"six bytes consumed before storage resolution; accepted normalization/step retained; interpreter replay lock"}},indent=2)+"\n",encoding="utf-8",newline="\n")
    (out/"event_obj_dpos.patch").write_text("".join(difflib.unified_diff(dpos_old.splitlines(True),dpos_new.splitlines(True),
        fromfile="event.c:bhObjDposCk",tofile="event_obj_dpos.inc")),encoding="utf-8",newline="\n")

    # Complete initialization-pause family over the same original BH_PWORK.
    # Read parent/ID1 child generations only at the source selection points.
    motion_init_bodies, motion_init_rows, motion_init_patches = [], [], []
    for name in ("bhInitMotionPause", "bhInitMotionPauseEx"):
        old = extract(original, name)
        new = old.replace("unsigned int " + name + "()",
            "static unsigned int source_" + name + "(RecvxActorGraphRoomOwner *owner, const unsigned char **cursor, BH_PWORK **written)")
        replacements = [
            ("    ETTY_WORK* enep; // not from DWARF", ""),
            ("    enep = &rom->enep[v0];\n    e_ep = &ene[enep->wrk_no];",
             "    e_ep = event_motion_init_parent(owner, v0);\n    if (!e_ep) return 0;\n    *written = e_ep;"),
            ("    if (e_ep->id == 1) \n    {",
             "    if (e_ep->id == 1) \n    {\n        BH_PWORK *child = event_motion_init_child(owner, e_ep);\n        if (!child) return 0;"),
            ("((BH_PWORK*)e_ep->exp1)->", "child->"),
            ("sys->rmthp", "owner->source.system.rmthp"),
            ("bhScePtr", "(*cursor)"),
        ]
        for before, after in replacements:
            if before == "sys->rmthp" and name == "bhInitMotionPause": continue
            if before not in new: raise ValueError(name + " motion-init source drift: " + repr(before))
            new = new.replace(before, after)
        if any(token in new for token in ("rom->", "ene[", "bhScePtr", "e_ep->exp1")):
            raise ValueError("Unmapped initialization-pause source owner")
        spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
            source=old[a:b],adapted=new[c:d])
            for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag!="equal"]
        inverse = new
        for span in reversed(spans):
            a,b=span["adapted_start"],span["adapted_end"]
            if inverse[a:b]!=span["adapted"]: raise ValueError("Motion-init inverse span drift")
            inverse=inverse[:a]+span["source"]+inverse[b:]
        if inverse != old: raise ValueError("Motion-init full-body inverse drift")
        motion_init_bodies.append(new)
        motion_init_rows.append(dict(function=name,complete=True,classification="complete-source-production-wired",
            source_file="src/ps2/veronica/prog/event.c",source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),reversible_spans=spans,inverse_matches_source=True,
            caller="Event opcode0x2d/0x30 -> room record and current source actor allocation",
            owner="same BH_PWORK parent/primary child; Ex borrows SYS.rmthp without sampling or changing child bank",
            failure="cursor consumed before parent; missing child retains parent prefix and room retirement lock"))
        motion_init_patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="event.c:"+name,tofile="event_motion_init.inc"))
    (out/"event_motion_init.inc").write_text(notice+"\n".join(motion_init_bodies)+"\n",encoding="utf-8",newline="\n")
    (out/"event_motion_init.json").write_text(json.dumps({"upstream":PIN,"functions":motion_init_rows},indent=2)+"\n",encoding="utf-8",newline="\n")
    (out/"event_motion_init.patch").write_text("".join(motion_init_patches),encoding="utf-8",newline="\n")
    link_fields, link_record, link_patch = equipment_link_fields(original)
    (out / "equipment_link_fields.h").write_text(notice + "#pragma once\n#include <stdint.h>\n" + link_fields, encoding="utf-8", newline="\n")
    (out / "equipment_link_fields.json").write_text(json.dumps({"upstream":PIN,"scalar_suffix":link_record},indent=2)+"\n", encoding="utf-8", newline="\n")
    (out / "equipment_link_fields.patch").write_text(link_patch, encoding="utf-8", newline="\n")
    (out / "event_enemy_links.inc").write_text(notice +
        "static unsigned event_enemy_link_read16(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }\n" + enemy_link_new + "\n" + enemy_enemy_new + "\n" + player_link_new,
        encoding="utf-8",newline="\n")
    (out / "event_enemy_links.json").write_text(json.dumps({"upstream":PIN,"function":enemy_link_evidence,"functions":[enemy_link_evidence,enemy_enemy_evidence,player_link_evidence]},indent=2)+"\n",encoding="utf-8",newline="\n")
    (out / "event_enemy_links.patch").write_text("".join(difflib.unified_diff(enemy_link_old.splitlines(True),enemy_link_new.splitlines(True),
        fromfile="event.c:bhObjLinkSetObjEne",tofile="event_enemy_links.inc")) + "".join(difflib.unified_diff(enemy_enemy_old.splitlines(True),enemy_enemy_new.splitlines(True),
        fromfile="event.c:bhObjLinkSetEneEne",tofile="event_enemy_links.inc")) + "".join(difflib.unified_diff(player_link_old.splitlines(True),player_link_new.splitlines(True),
        fromfile="event.c:bhObjLinkSetObjPly",tofile="event_enemy_links.inc")),encoding="utf-8",newline="\n")
    player_item_body, player_item_row, player_item_patch = player_item_check_source(original)
    bodies.append(player_item_body)
    evidence.append(player_item_row)
    patches.append(player_item_patch)
    collision_bodies, collision_rows, collision_patches = collision_writer_sources(original)
    bodies.extend(collision_bodies)
    evidence.extend(collision_rows)
    patches.extend(collision_patches)
    item_body, item_row, item_patch = item_trigger_source(original)
    bodies.append(item_body)
    evidence.append(item_row)
    patches.append(item_patch)
    item_set_body, item_set_row, item_set_patch = item_set_source(original)
    bodies.append(item_set_body)
    evidence.append(item_set_row)
    patches.append(item_set_patch)
    mode_body, mode_row, mode_patch = effect_mode_source(original)
    bodies.append(mode_body)
    evidence.append(mode_row)
    patches.append(mode_patch)
    heffect_body, heffect_row, heffect_patch = heffect_source(original)
    bodies.append(heffect_body)
    evidence.append(heffect_row)
    patches.append(heffect_patch)
    initcam_body, initcam_row, initcam_patch = init_camera_source(original)
    bodies.append(initcam_body)
    evidence.append(initcam_row)
    patches.append(initcam_patch)
    defmodel_body, defmodel_row, defmodel_patch = def_model_source(original)
    bodies.append(defmodel_body)
    evidence.append(defmodel_row)
    patches.append(defmodel_patch)
    caminfo_body, caminfo_row, caminfo_patch = cam_info_source(original)
    bodies.append(caminfo_body)
    evidence.append(caminfo_row)
    patches.append(caminfo_patch)
    light_body, light_row, light_patch = light_source(original)
    bodies.append(light_body)
    evidence.append(light_row)
    patches.append(light_patch)
    bgse_body, bgse_row, bgse_patch = bgse_on_source(original)
    bodies.append(bgse_body)
    evidence.append(bgse_row)
    patches.append(bgse_patch)
    bgse2_body, bgse2_row, bgse2_patch = bgse_on2_source(original)
    bodies.append(bgse2_body)
    evidence.append(bgse2_row)
    patches.append(bgse2_patch)
    easyse_body, easyse_row, easyse_patch = easyse_source(original)
    bodies.append(easyse_body)
    evidence.append(easyse_row)
    patches.append(easyse_patch)
    native_se_body, native_se_row, native_se_patch = native_se_source(original)
    bodies.append(native_se_body)
    evidence.append(native_se_row)
    patches.append(native_se_patch)
    voice_bodies, voice_rows, voice_patches = voice_sources(original)
    bodies.extend(voice_bodies)
    evidence.extend(voice_rows)
    patches.extend(voice_patches)
    footse_body, footse_row, footse_patch = footse_source(original)
    bodies.append(footse_body)
    evidence.append(footse_row)
    patches.append(footse_patch)
    bgmex_body, bgmex_row, bgmex_patch = bgmex_source(original)
    bodies.append(bgmex_body)
    evidence.append(bgmex_row)
    patches.append(bgmex_patch)
    gameover_body, gameover_row, gameover_patch = gameover_set_source(original)
    bodies.append(gameover_body)
    evidence.append(gameover_row)
    patches.append(gameover_patch)
    syukan_body, syukan_row, syukan_patch = syukan_mode_source(original)
    bodies.append(syukan_body)
    evidence.append(syukan_row)
    patches.append(syukan_patch)
    framecheck_body, framecheck_row, framecheck_patch = framecheck_source(original)
    bodies.append(framecheck_body)
    evidence.append(framecheck_row)
    patches.append(framecheck_patch)
    setdisp_body, setdisp_row, setdisp_patch = setdispobj_source(original)
    bodies.append(setdisp_body)
    evidence.append(setdisp_row)
    patches.append(setdisp_patch)
    message_end_body, message_end_row, message_end_patch = message_end_source(original)
    bodies.append(message_end_body)
    evidence.append(message_end_row)
    patches.append(message_end_patch)
    sound_stop_bodies, sound_stop_rows, sound_stop_patches = sound_stop_sources(original)
    bodies.extend(sound_stop_bodies)
    evidence.extend(sound_stop_rows)
    patches.extend(sound_stop_patches)
    fade_body, fade_row, fade_patch = fade_source(original)
    bodies.append(fade_body)
    evidence.append(fade_row)
    patches.append(fade_patch)
    set_flag_body, set_flag_row, set_flag_patch = set_flag_source(original)
    bodies.append(set_flag_body)
    evidence.append(set_flag_row)
    patches.append(set_flag_patch)
    # Complete bhCineSet; checked borrows stay at each original SYS access.
    old = extract(original, "bhCineSet")
    new = old.replace("unsigned int bhCineSet()",
        "static int source_bhCineSet(RecvxEventRuntime *runtime, const unsigned char **cursor)")
    declaration = "    unsigned int v0;"
    if new.count(declaration) != 1: raise ValueError("CineSet declaration drift")
    new = new.replace(declaration, declaration + "\n    uint32_t *flag;\n    float *cinema;\n    int result;")
    access_map = [
        ("sys->cb_flg", "event_cine_flag_word(runtime, 10u, &flag)", "(*flag)", 11),
        ("sys->st_flg", "event_cine_flag_word(runtime, 5u, &flag)", "(*flag)", 6),
        ("sys->sp_flg", "event_cine_flag_word(runtime, 6u, &flag)", "(*flag)", 2),
        ("sys->cine_ap", "event_cine_scalar(runtime, 0u, &cinema)", "(*cinema)", 4),
        ("sys->cine_an", "event_cine_scalar(runtime, 1u, &cinema)", "(*cinema)", 4)]
    for field, guard, replacement, expected in access_map:
        if new.count(field) != expected: raise ValueError("CineSet access drift: " + field)
        lines = []
        for line in new.splitlines(True):
            if field in line:
                if line.count(field) != 1: raise ValueError("CineSet combined access: " + field)
                indent = line[:len(line) - len(line.lstrip())]
                lines.append(indent + "result = " + guard + ";\n" + indent + "if (result) return result;\n")
                line = line.replace(field, replacement)
            lines.append(line)
        new = "".join(lines)
    new = new.replace("bhScePtr", "(*cursor)")
    if "sys->" in new or "bhScePtr" in new: raise ValueError("Unmapped CineSet owner")
    spans = [dict(source_start=a,source_end=b,adapted_start=c,adapted_end=d,
        source=old[a:b],adapted=new[c:d])
        for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes() if tag != "equal"]
    inverse = new
    for span in reversed(spans):
        a,b=span["adapted_start"],span["adapted_end"]
        if inverse[a:b] != span["adapted"]: raise ValueError("CineSet inverse drift")
        inverse=inverse[:a]+span["source"]+inverse[b:]
    if inverse != old: raise ValueError("CineSet inverse mismatch")
    bodies.append(new)
    evidence.append(dict(function="bhCineSet",complete=True,
        source_sha256=hashlib.sha256(old.encode()).hexdigest(),
        generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
        reversible_spans=spans,inverse_matches_source=True,
        caller="Event opcode12 modes0..5; RM6060 event37 EVT26b4/2708 and RM3160/3170 card-reader camera transitions",
        owner="borrowed same SYS state/callback/special and cinema target/current at original access points; room retirement rebinds",
        failure="source two-byte cursor precedes branch accesses; retained writes and consumed PC lock native interpreter on late refusal including actor publication"))
    patches.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
        fromfile="event.c:bhCineSet",tofile="event_links.inc:bhCineSet"))
    movie_bodies, movie_rows, movie_patches = movie_sources(original)
    bodies.extend(movie_bodies)
    evidence.extend(movie_rows)
    patches.extend(movie_patches)
    skip_body, skip_row, skip_patch = event_skip_set_source(original)
    bodies.append(skip_body)
    evidence.append(skip_row)
    patches.extend(skip_patch)
    shadow_body, shadow_row, shadow_patch = event_init_shadow_source(original)
    bodies.append(shadow_body)
    evidence.append(shadow_row)
    patches.extend(shadow_patch)
    mask_bodies, mask_rows, mask_patches = mask_request_sources(original)
    bodies.extend(mask_bodies)
    evidence.extend(mask_rows)
    patches.extend(mask_patches)
    death_bodies, death_rows, death_patches = enemy_death_progress_sources(original)
    bodies.extend(death_bodies)
    evidence.extend(death_rows)
    patches.extend(death_patches)
    sub_bodies, sub_rows, sub_patches = subcontrol_sources(original)
    bodies.extend(sub_bodies)
    evidence.extend(sub_rows)
    patches.extend(sub_patches)
    deferred_bodies, deferred_rows, deferred_patches = deferred_bgm_sources(original)
    bodies.extend(deferred_bodies)
    evidence.extend(deferred_rows)
    patches.extend(deferred_patches)
    object_se_body, object_se_row, object_se_patch = object_se_source(original)
    bodies.append(object_se_body)
    evidence.append(object_se_row)
    patches.append(object_se_patch)
    fog_color_body, fog_color_row, fog_color_patch = fog_color_source(original)
    bodies.append(fog_color_body)
    evidence.append(fog_color_row)
    patches.append(fog_color_patch)
    ambient_body, ambient_row, ambient_patch = ambient_source(original)
    bodies.append(ambient_body)
    evidence.append(ambient_row)
    patches.append(ambient_patch)
    item_use_bodies, item_use_rows, item_use_patches = item_use_sources(original)
    bodies.extend(item_use_bodies)
    evidence.extend(item_use_rows)
    patches.extend(item_use_patches)
    fixed_body, fixed_row, fixed_patch = fixed_camera_source(original)
    bodies.append(fixed_body)
    evidence.append(fixed_row)
    patches.append(fixed_patch)
    inventory_loss_body, inventory_loss_row, inventory_loss_patch = inventory_loss_source(original)
    bodies.append(inventory_loss_body)
    evidence.append(inventory_loss_row)
    patches.append(inventory_loss_patch)
    extended_bodies, extended_rows, extended_patches = extended_inventory_sources(original)
    bodies.extend(extended_bodies)
    evidence.extend(extended_rows)
    patches.extend(extended_patches)
    inventory_block_body, inventory_block_row, inventory_block_patch = inventory_block_source(original)
    bodies.append(inventory_block_body)
    evidence.append(inventory_block_row)
    patches.append(inventory_block_patch)
    look_bodies, look_rows, look_patches = player_look_sources(original)
    bodies.extend(look_bodies)
    evidence.extend(look_rows)
    patches.extend(look_patches)
    aspect_body, aspect_row, aspect_patch = object_aspect_speed_source(original)
    bodies.append(aspect_body)
    evidence.append(aspect_row)
    patches.append(aspect_patch)
    hand_change_body, hand_change_row, hand_change_patch = player_hand_change_source(original)
    bodies.append(hand_change_body)
    evidence.append(hand_change_row)
    patches.append(hand_change_patch)
    (out / "event_links.inc").write_text(notice + helper + "\n".join(bodies), encoding="utf-8", newline="\n")
    (out / "event_links.patch").write_text("".join(patches), encoding="utf-8", newline="\n")
    (out / "event_links.json").write_text(json.dumps({"upstream": PIN, "functions": evidence,
        "state": "direct room object/item owners; enemy record-to-pool mapping; no retained projection",
        "pointer_mapping": "lkwkp maps to kind/index; linked_enemy_slot is the existing enemy-consumer mirror",
        "lifecycle": "room initialization/retirement owns identities; setters retain identity on detach"}, indent=2) + "\n")


if __name__ == "__main__":
    main()
