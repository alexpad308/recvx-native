"""Adopt the original Spotter controller and searchlight effect."""

import re

from make_pad_source import source
from make_title_state import extract

PROG = "src/ps2/veronica/prog/"
EMPTY = {"bhEne11_Nage", "bhEne11_Damage", "bhEne11_Die"}


def append_spotter(parts, record, receipts):
    def emit(filename, name, original, adapted):
        record(name, original, adapted)
        receipts[-1].update(source_file=PROG + filename, complete=name not in EMPTY,
                            owner="shared room actor/effect work")

    text = source(PROG + "en11.c")
    names = re.findall(r"^(?:int|void) (bhEne11\w*)\(", text, re.M)
    tables = text[text.index("typedef void"):text.index("// 100% matching!")]
    tables = re.sub(r"\b(Mode0_proc|BrainType_proc|MoveMode2_proc)\b",
                    r"Spotter_\1", tables)
    tables = re.sub(r"^(Spotter_\w+) ", r"static const \1 ", tables, flags=re.M)
    bodies = {name: extract(text, name) for name in names}

    def signature(name):
        result = bodies[name].split("{", 1)[0].strip()
        if name == "bhEne11":
            return result.replace(name, "recvx_raw_bhEne11", 1)
        if name in EMPTY:
            return "static void " + name + "(BH_PWORK* epw)"
        return result if name == "bhEne11_LightControl" else "static " + result

    parts.extend(signature(name) + ";" for name in names)
    parts.append(tables)
    parts.append("""#define EXP0_I(o) (*(int *)(epw->exp0 + (o)))
#define EXP0_F(o) (*(float *)(epw->exp0 + (o)))
#define EXP0_UC(o) (*(unsigned char *)(epw->exp0 + (o)))
static float spotter_random(void)
{
    const float value = (float)recvx_actor_source_rand() / 2147483648.0f;
    return value < 1.0f ? value : 0.99999994f;
}
""")
    wall = extract(source(PROG + "en03.c"), "bhEne03_GetWallDir")
    emit("en03.c", "bhEne03_GetWallDir", wall, "static " + wall.replace(
        "// no return", 'recvx_actor_source_invalid("spotter.wall-direction");'))
    light = "*(O_WRK **)(epw->exp0 + 0x60)"
    wall = "*(ATR_WORK **)(epw->exp0 + 0x58)"
    for name, old in bodies.items():
        new = signature(name) + "\n" + old[old.index("{"):]
        if name in EMPTY:
            new = new.replace("{", "{\n    (void)epw;", 1)
        new = new.replace("bhEne_CallocWork(0x70, 8)", "recvx_actor_spotter_allocate(epw)")
        new = new.replace(light + " = &eff[eff_id];", "recvx_actor_spotter_bind(epw, eff_id);")
        new = new.replace(light + " == NULL", "recvx_actor_spotter_light(epw, 0) == NULL")
        new = new.replace("(" + light + ")", "recvx_actor_spotter_light(epw, 1)")
        new = new.replace(wall, "(*recvx_actor_spotter_wall(epw))")
        if light in new or wall in new:
            raise ValueError("Spotter PS2 pointer operand was not adapted: " + name)
        new = new.replace("EXP0_I(0x58) != 0", "*recvx_actor_spotter_wall(epw) != NULL")
        new = new.replace("bhSetMotion(epw,", "recvx_actor_source_set_motion(epw,")
        new = new.replace("ChechPlayEnemySe(", "recvx_actor_enemy_sound_check(")
        new = new.replace("njRotate(NULL,", "recvx_actor_spider_rotate(NULL,")
        new = new.replace("njRandom()", "spotter_random()").replace("dir = dir =", "dir =")
        for node in (0, 1, 2, 3):
            operand = f"&epw->mlwP->owP[{node}]" if node else "epw->mlwP->owP"
            new = new.replace(operand + ";", f"recvx_actor_model_joint_work(epw->mlwP, {node});")
        new = new.replace("= &epw->mlwP->objP[2];", "= recvx_actor_model_object(epw->mlwP, 2);")
        new = new.replace("njRotateEx(objP[0].ang, 0);",
                          "njRotateXYZ(NULL, objP[0].ang[0], objP[0].ang[1], objP[0].ang[2]);")
        new = new.replace("njRotateEx(objP[1].ang, 0);",
                          "objP = recvx_actor_model_object(epw->mlwP, 3);\n"
                          "        njRotateXYZ(NULL, objP->ang[0], objP->ang[1], objP->ang[2]);")
        new = new.replace("objP = epw->mlwP->objP;\n    objP[2].ang[1] = ax;\n    objP[3].ang[0] = ay;",
                          "recvx_actor_model_object(epw->mlwP, 2)->ang[1] = ax;\n"
                          "    recvx_actor_model_object(epw->mlwP, 3)->ang[0] = ay;")
        if name == "bhEne11_CollisionBoxEdge2":
            new, count = re.subn(r"    }\n[ \t]*\n    for", "        default:\n"
                              '            recvx_actor_source_invalid("spotter.wall-direction");\n'
                              "    }\n\n    for", new, count=1)
            if count != 1:
                raise ValueError("Spotter wall switch drift")
        if name in {"bhEne11", "bhEne11_MV03", "bhEne11_MV06"}:
            # The controller validates the five authored orientations at entry.
            new = new.replace("NJS_VECTOR v;", "NJS_VECTOR v = {0};")
        emit("en11.c", name, old, new)
    parts.append("#undef EXP0_I\n#undef EXP0_F\n#undef EXP0_UC")

    append_spotter_searchlight(parts, record, receipts)


def append_spotter_searchlight(parts, record, receipts):
    source_file = "src/ps2/veronica/prog/effsub2.c"
    text = source(source_file)
    bodies = (
        ("bhEff_E11_SearchLight", [
            ("(void*)bhEff_E11_SearchLightDraw", "recvx_actor_spotter_draw_callback"),
            ("(unsigned char*)bhSetExtraEffectWork()", "recvx_actor_spotter_reserve(op, AllocOworkOne())"),
            ("-rand()", "-(float)recvx_actor_source_rand()"),
        ]),
        ("bhEff_E11_SearchLightDraw", [
            ("bhEff_E11_SearchLightDraw(", "recvx_raw_bhEff_E11_SearchLightDraw("),
            ("char atr[192];", "RecvxActorLaserRenderState atr;"),
            ("&((O_WRK*)op->lkwkp)->mlwP->owP[4].mtx",
             "recvx_actor_model_joint_matrix(((BH_PWORK*)op->lkwkp)->mlwP, 4)"),
            ("p = pt = (NJS_POINT3*)&op->exp0[4];",
             "NJS_POINT3 endpoints[16];\n"
             "    unsigned char *workspace = recvx_actor_spotter_workspace(op);\n"
             "    memcpy(endpoints, workspace, sizeof(endpoints));\n"
             "    p = pt = endpoints;"),
            ("njCalcPoint(mtx, &pos, p);", "njCalcPoint(mtx, &pos, p);\n"
             "            memcpy(workspace + (size_t)i * sizeof(*p), p, sizeof(*p));"),
            ("bhCollisionCheckLine2(&p1, p, 0x4400, -1);",
             "bhCollisionCheckLine2(&p1, p, 0x4400, -1);\n"
             "            memcpy(workspace + (size_t)i * sizeof(*p), p, sizeof(*p));"),
            ("                op->ct2 = 1;\n            }", "                op->ct2 = 1;\n            }\n"
             "            memcpy(workspace + (size_t)i * sizeof(*p), p, sizeof(*p));"),
            ("njCos(182.04445f * ((360 * i) / 16))", "njCos((int)(182.04445f * ((360 * i) / 16)))"),
            ("njSin(182.04445f * ((360 * i) / 16))", "njSin((int)(182.04445f * ((360 * i) / 16)))"),
            ("0.0000958738f * op->ax", "0.0000958738f * (float)op->ax"),
            ("njCalcVector(cam.mtx,", "njCalcVector(&cam.mtx,"),
            ("njGetSystemAttr((NJS_SYS_ATTR*)atr)", "recvx_actor_laser_state_get(&atr)"),
            ("njSetSystemAttr((NJS_SYS_ATTR*)atr)", "recvx_actor_laser_state_set(&atr)"),
            ("njColorBlendingMode(", "recvx_actor_laser_blend("),
            ("njFogDisable()", "recvx_actor_laser_fog(0)"),
            ("njFogEnable()", "recvx_actor_laser_fog(1)"),
            ("njSetMatrix(NULL, cam.mtx)", "njSetMatrix(NULL, &cam.mtx)"),
            ("njDrawPolygon3D(", "recvx_actor_laser_polygon("),
            ("njDrawLine3DEx(", "recvx_actor_laser_line("),
            ("150.0f + (55.0f * op->sx)", "(unsigned char)(150.0f + (55.0f * op->sx))"),
            ("op->ct0 * 3;", "(unsigned char)(op->ct0 * 3);"),
            ("op->ct0 * 2;", "(unsigned char)(op->ct0 * 2);"),
            ("0.8f * op->ct0", "(unsigned char)(0.8f * (float)op->ct0)"),
            ("0.4f * op->ct0", "(unsigned char)(0.4f * (float)op->ct0)"),
            ("= op->ct0;", "= (unsigned char)op->ct0;"),
            # The alpha is overwritten before every use; avoid the uninitialized copy.
            ("c[2] = c[1];", "c[1].argb.a = 0;\n    c[2] = c[1];"),
            ("(30.0f + (15.0f * op->sx)) * rate[i];", "(unsigned char)((30.0f + (15.0f * op->sx)) * rate[i]);"),
            ("(30.0f + (15.0f * op->sx)) * rate[i + 1];", "(unsigned char)((30.0f + (15.0f * op->sx)) * rate[i + 1]);"),
            ("(30.0f + (15.0f * op->sx)) * rate[0];", "(unsigned char)((30.0f + (15.0f * op->sx)) * rate[0]);"),
            ("(op->ct1 & 0xF) / 16.0f", "(float)(op->ct1 & 0xF) / 16.0f"),
            ("64.0f * op->sy", "(unsigned char)(64.0f * op->sy)"),
            ("128.0f * op->sz", "(unsigned char)(128.0f * op->sz)"),
            ("op->ct2       << 6", "(unsigned char)(op->ct2 << 6)"),
            ("(1 - op->ct2) << 6", "(unsigned char)((1 - op->ct2) << 6)"),
        ]),
    )
    parts.append("#define cam (recvx_actor_source_active->effect_camera)")
    for name, replacements in bodies:
        old = extract(text, name)
        if name == "bhEff_E11_SearchLightDraw":
            start = old.index("    NJS_POINT3COL p3c;", old.index("area[1] = pt[i];", old.index("c[2] = c[1];")))
            end = old.index("\n    }", old.index("njDrawLine3DEx", old.index("id2 = id1")))
            lines = old[start:end]
            # Original inner scope shadows color, point, rate and submission locals.
            renamed = re.sub(r"\b(p3c|p|c|rate)\b", lambda m: "line_" + m[0], lines)
            renamed = renamed.replace("line_p3c.line_p", "line_p3c.p")
            replacements = [(lines, renamed)] + replacements
        new = old
        for before, after in replacements:
            if before not in new:
                raise ValueError("Spotter searchlight adaptation drift: " + before)
            new = new.replace(before, after)
        inverse = new
        for before, after in reversed(replacements):
            inverse = inverse.replace(after, before)
        if inverse != old:
            raise ValueError("Spotter searchlight inverse drift: " + name)
        record(name, old, new)
        receipts[-1].update(
            source_file=source_file, complete=True, replacements=replacements,
            inverse_matches_source=True,
            classification="complete-source-production-wired",
            caller="shared Effect ID261 control and ef_fnc callback",
            owner="same source O_WRK and generation-checked reserved workspace",
            remaining="D3D11 projection and natural route require user validation",
        )
    parts.append("#undef cam")
