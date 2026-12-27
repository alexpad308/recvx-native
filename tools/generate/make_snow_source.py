"""Adopt pinned effsub5 snow bodies through the weather pool and draw facades."""
import difflib
import hashlib
import re

from make_pad_source import source
from make_title_state import extract

NAMES = (
    "bhEff219", "CreateEff5SnowRect", "DeleteEff5SnowRect", "ExecEff5SnowRect",
    "DrawEff5SnowRect", "SetEff5SnowRectAreaCenter", "SetEff5SnowRectAreaCenterAndSize",
    "SetEff5SnowRectParticleMax", "MovEff5SnowRectParticleMax",
    "ArrangeEff5SnowRectParticle", "SetEff5SnowRectParticleTexture",
    "SetEff5SnowRectParticleColor", "SetEff5SnowRectParticleSize",
    "GetEff5SnowRectCurrentWindVector",
)


def append_snow(parts, evidence, diffs):
    filename = "src/ps2/veronica/prog/effsub5.c"
    original = source(filename)
    if hashlib.sha256(original.encode()).hexdigest() != "3e7b7996b94ab9e27ab67302152424b227345871b724aeef4ac952817314c9bd":
        raise ValueError("Pinned snow source drift")
    for name in NAMES:
        if name in ("bhEff219", "DeleteEff5SnowRect", "DrawEff5SnowRect"):
            continue  # Exported to the room weather host.
        signature = extract(original, name).split("{", 1)[0].split("//", 1)[0].strip()
        if name == "GetEff5SnowRectCurrentWindVector":
            signature = signature.replace("void* unused, ", "")
        parts.append("static " + signature.replace("NJS_TEXLIST*", "int*") + ";")

    for name in NAMES:
        old = extract(original, name)
        new = old
        if name not in ("bhEff219", "DeleteEff5SnowRect", "DrawEff5SnowRect"):
            new = "static " + new
        new = new.replace("NJS_TEXLIST*", "int*")
        if name == "bhEff219":
            new = new.replace("(void*)DrawEff5SnowRect", "DrawEff5SnowRect")
            new = new.replace("sys->ef_tn[409]", "409u")
            new = new.replace("(op->ax * 850) / 32760", "(int)(((int64_t)op->ax * 850) / 32760)")
        elif name == "CreateEff5SnowRect":
            new = new.replace("(EFF5SNOWRECT*)bhSetExtraEffectWork()",
                              "recvx_weather_snow_header()")
            new = new.replace("(NJS_POINT3*)bhSetExtraEffectWork()", "recvx_weather_snow_points()")
            new = re.sub(r"(?m)^[ \t]*[^\n]+ = \(NJS_POINT3\*\)\(\(int\)[^\n]+ \+ 4\);\s*\n", "", new)
        elif name == "DeleteEff5SnowRect":
            new = new.replace("pSnowGrp->pPointTop[-1].z = 0;", "recvx_weather_snow_release(pSnowGrp->pPointTop);")
            new = new.replace("pSnow->pSnowVector[-1].z = 0;", "recvx_weather_snow_release(pSnow->pSnowVector);")
            new = new.replace("pSnow->flg = 0;", "pSnow->flg = 0;\n    recvx_weather_snow_release(pSnow);")
        elif name == "DrawEff5SnowRect":
            new = new.replace("    NJS_MATRIX Matrix; // should be a pointer?\n", "")
            new = re.sub(r"(?m)^[ \t]*nj(?:PushMatrixEx|PopMatrixEx|GetMatrix|SetMatrix|TranslateEx|UnitRotPortion|RotateZ|RotateY)\([^\n]+?;\n", "", new)
            new = re.sub(r"(?m)^[ \t]*nj(?:PushMatrixEx|PopMatrixEx)\(\);\s*\n", "", new)
            new = new.replace("njSetTexture(pSnow->pSnowTexList);", "")
            new = new.replace("njSetTextureNum(pSnow->ulSnowTexNum);", "recvx_weather_snow_texture(pSnow->pSnowTexList, pSnow->ulSnowTexNum);")
            new = new.replace("njCalcVector(NULL, &Vector, &Vector);", "recvx_weather_snow_view_vector(&Vector);")
            new = new.replace("MIN(pSnowGrp->lPointMax, lDrawRest)",
                              "(lDrawRest > pSnowGrp->lPointMax) ? pSnowGrp->lPointMax : lDrawRest")
            new = new.replace("njDrawTexture3DEx(pModel, 4, 1);",
                              "recvx_weather_snow_quad(pModel, pPoint, aAngleZ, 0);", 1)
            new = new.replace("njDrawTexture3DEx(pModel, 4, 1);",
                              "recvx_weather_snow_quad(pModel, pPoint, aAngleZ,\n"
                              "                    recvx_weather_snow_turn(pPoint, op->sz));", 1)
        if name == "GetEff5SnowRectCurrentWindVector":
            new = new.replace("void* unused, ", "")
            new = new.replace("sys->winds", "sys->wind->strength").replace("sys->windr", "sys->wind->angle")
        else:
            new = new.replace("GetEff5SnowRectCurrentWindVector(pSnow, ", "GetEff5SnowRectCurrentWindVector(")
        if name == "SetEff5SnowRectParticleSize":
            new = new.replace("pSnow->SnowModel[0].x =", "pSnowModel[0].x =")
            new = new.replace("pSnow->SnowModel[1].x =", "pSnowModel[1].x =")
        new = re.sub(r"[ \t]+(?=\n)", "", new)
        new = re.sub(r"\n{3,}", "\n\n", new)
        spans = [(a, b, c, d, old[a:b]) for tag, a, b, c, d in
                 difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes() if tag != "equal"]
        restored = new
        for a, b, c, d, before in reversed(spans):
            restored = restored[:c] + before + restored[d:]
        if restored != old:
            raise ValueError("Snow inverse drift: " + name)
        parts.append(new)
        diffs.append("".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                     fromfile=filename + ":" + name, tofile="weather_source.c:" + name)))
        evidence.append(dict(function=name, source_file=filename, complete=True,
            source_sha256=hashlib.sha256(old.encode()).hexdigest(),
            generated_sha256=hashlib.sha256(new.encode()).hexdigest(),
            inverse_matches_source=True, inverse_span_count=len(spans),
            caller="bhControlEffect ID219 and ef_fnc snow draw",
            owner="Shared room effect slots, live SYS wind/RNG, and draw camera"))
