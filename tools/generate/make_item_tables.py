"""Extract immutable item display/quantity tables from the pinned PS2 source."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import re
import difflib
import hashlib
import json
from make_pad_source import ROOT, UP, PIN, source, function
from make_title_state import extract


def table(text, name):
    match = re.search(r"\b" + name + r"(?:\[\d+\])+\s*=\s*(\{.*?\n\});", text, re.S)
    if not match:
        raise ValueError(f"Missing source table: {name}")
    return match[1]


def model_scale_family(out):
    itemview = source("src/ps2/veronica/prog/itemview.c")
    njplus = source("src/ps2/veronica/prog/njplus.c")
    bodies, evidence, patch = [], [], []
    for name, text in (("npGetWHDSizeSub", njplus), ("npGetWHDSize", njplus), ("ModelScaleSet", itemview)):
        old = function(text, name)
        new = old
        if name == "npGetWHDSizeSub":
            new = new.replace("void npGetWHDSizeSub(NJS_CNK_OBJECT* objp, NJS_POINT3* whd)",
                "static void ids_npGetWHDSizeSub(ItemDisplayMeasure *ctx, unsigned objp, ItemDisplayPoint *whd)")
            new = new.replace("NJS_POINT3* ps3;", "size_t ps3;").replace("NJS_POINT4* ps4;", "size_t ps4;")
            new = new.replace("NJS_POINT3 pd3;", "ItemDisplayPoint pd3;").replace("NJS_POINT4 pd4;", "ItemDisplayPoint pd4;")
            new = new.replace("HDR_CV* pHdrCv;", "/* Unused source local HDR_CV. */").replace("HDR_PS* pHdrPs;", "ItemDisplayHeader pHdrPs;")
            new = new.replace("njPushMatrix(NULL);", "if (!display_measure_enter(ctx,objp)) return;")
            new = new.replace("njTranslate(NULL, objp->pos[0], objp->pos[1], objp->pos[2]);",
                "display_measure_translate(ctx,ctx->pose[objp].position);")
            new = new.replace("njRotateXYZ(NULL, objp->ang[0], objp->ang[1], objp->ang[2]);",
                "display_measure_rotate_xyz(ctx,ctx->pose[objp].angles);\n    if (ctx->failure) return;")
            new = new.replace("(objp->model != NULL)", "display_measure_has_model(ctx,objp)")
            new = new.replace("objp->evalflags", "ctx->flags[objp]")
            new = new.replace("pHdrPs = (HDR_PS*)objp->model->vlist;", "if (!display_measure_header(ctx,objp,&pHdrPs)) return;")
            new = new.replace("pHdrPs->ucType", "pHdrPs.type").replace("pHdrPs->usIndexMax", "pHdrPs.count")
            new = new.replace("ps4 = (NJS_POINT4*)((unsigned int)pHdrPs + 64);", "ps4 = pHdrPs.data + 64;")
            new = new.replace("ps3 = (NJS_POINT3*)((unsigned int)pHdrPs + 8);", "ps3 = pHdrPs.data + 8;")
            new = new.replace("njCalcPoint4(NULL, ps4, &pd4);", "if (!display_measure_point(ctx,ps4,16u,&pd4)) return;")
            new = new.replace("njCalcPoint(NULL, ps3, &pd3);", "if (!display_measure_point(ctx,ps3,12u,&pd3)) return;")
            new = new.replace("ps4 = (NJS_POINT4*)((unsigned int)ps4 + 32);", "ps4 += 32;")
            new = new.replace("ps3 = (NJS_POINT3*)((unsigned int)ps3 + 24);", "ps3 += 24;")
            for link in ("child", "sibling"):
                new = new.replace("objp->" + link + " != NULL", "ctx->pose[objp]." + link + " != UINT32_MAX")
                new = new.replace("npGetWHDSizeSub(objp->" + link + ", whd);",
                    "ids_npGetWHDSizeSub(ctx,ctx->pose[objp]." + link + ",whd);\n        if (ctx->failure) return;")
            new = new.replace("njPopMatrix(1);", "display_measure_leave(ctx);")
            new = new.replace("    if (ctx->pose[objp].child != UINT32_MAX)",
                "    if (ctx->failure) return;\n    if (ctx->pose[objp].child != UINT32_MAX)")
        elif name == "npGetWHDSize":
            new = new.replace("void npGetWHDSize(NJS_CNK_OBJECT* objp, NJS_POINT3* whd)",
                "static void ids_npGetWHDSize(ItemDisplayMeasure *ctx, unsigned objp, ItemDisplayPoint *whd)")
            new = new.replace("njUnitMatrix(NULL);", "display_measure_identity(ctx);")
            new = new.replace("npGetWHDSizeSub(objp, whd);", "ids_npGetWHDSizeSub(ctx,objp,whd);")
        else:
            new = new.replace("float ModelScaleSet(SITEM* itemmodel, int flg)",
                "static float ids_ModelScaleSet(ItemDisplayMeasure *ctx, int flg)")
            new = new.replace("itemmodel->mdl.objP->child->pos", "ctx->pose[ctx->pose[0].child].position")
            new = new.replace("itemmodel->mdl.objP->pos", "ctx->pose[0].position")
            marker = "        ctx->pose[ctx->pose[0].child].position[2]"
            new = new.replace(marker, "        if (ctx->pose[0].child>=ctx->resource->model.object_count) { ctx->failure=RECVX_ROOM_BAD_MODEL; return 0; }\n\n"+marker)
            new = new.replace("npGetWHDSize(itemmodel->mdl.objP, &whd);",
                "ids_npGetWHDSize(ctx,0,&ctx->extent);\n    if (ctx->failure) return 0;")
            new = new.replace("scale00 = njScalor(&whd);",
                "scale00 = sqrtf(ctx->extent.x*ctx->extent.x+ctx->extent.y*ctx->extent.y+ctx->extent.z*ctx->extent.z);\n    if (!isfinite(scale00) || scale00<=0) { ctx->failure=RECVX_ROOM_BAD_MODEL; return 0; }")
            new = new.replace("itemmodel->mw.rdid", "ctx->resource_id")
        if re.search(r'\b(NJS_POINT3|NJS_POINT4|NJS_CNK_OBJECT|SITEM|itemmodel|njPushMatrix|njPopMatrix|njCalcPoint|njCalcPoint4|njRotateXYZ|njScalor)\b', new):
            raise ValueError("Unmapped model scale dependency: " + name)
        bodies.append(new)
        evidence.append({"function":name,"source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest()})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="PS2/"+name,tofile="native/"+name))
    generated='/* Generated PS2 ModelScaleSet/npGetWHDSize family.\n'+source('LICENSE')+'*/\n'+'\n'.join(bodies)+'\n'
    (out/'item_model_scale.inc').write_text(generated,encoding='utf-8',newline='\n')
    (out/'item_model_scale.patch').write_text(''.join(patch),encoding='utf-8',newline='\n')
    (out/'item_model_scale.json').write_text(json.dumps({'pin':PIN,'functions':evidence,'generated_sha256':hashlib.sha256(generated.encode()).hexdigest(),'adaptation':'checked host graph indices and raw vertex cursors; call-scoped matrix stack; njRotateXYZ resolves to Z/Y/X; no persistent second owner'},indent=2)+'\n',encoding='utf-8',newline='\n')


def camera_family(out):
    text = source("src/ps2/veronica/prog/itemview.c")
    bodies, evidence, patch = [], [], []
    for name in ("CameraInit", "CameraSet"):
        old = function(text, name)
        new = old.replace("void "+name+"()", "static void ids_"+name+"(RecvxItemDisplayCamera *camera)")
        new = new.replace("st_cam.", "camera->")
        for point in ("pos_0", "pos_1"):
            for axis, index in (("x",0),("y",1),("z",2)):
                new = new.replace("camera->"+point+"."+axis, "camera->"+point+"["+str(index)+"]")
        if name == "CameraInit":
            for matrix in ("cmat1", "rotmat"):
                new = new.replace("njUnitMatrix(&camera->"+matrix+");", "display_matrix_identity(camera->"+matrix+");")
        else:
            new = new.replace("njClearMatrix();", "float matrix[16]; /* Private stack root replaces the global Ninja stack. */")
            new = new.replace("njUnitMatrix(NULL);", "display_matrix_identity(matrix);")
            new = new.replace("njTranslate(NULL,", "display_matrix_translate(matrix,")
            for axis, pair in (("X","1,2"),("Y","2,0"),("Z","0,1")):
                new = new.replace("njRotate"+axis+"(NULL,", "display_rotate(matrix,"+pair+",")
            new = new.replace("njGetMatrix(&camera->cmat1);", "memcpy(camera->cmat1,matrix,sizeof(matrix));")
        if re.search(r'\b(st_cam|nj\w+)\b', new):
            raise ValueError("Unmapped camera dependency: "+name)
        bodies.append(new)
        evidence.append({"function":name,"source_sha256":hashlib.sha256(old.encode()).hexdigest(),"generated_sha256":hashlib.sha256(new.encode()).hexdigest()})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile="PS2/"+name,tofile="native/"+name))
    generated='/* Generated PS2 item CameraInit/CameraSet.\n'+source('LICENSE')+'*/\n'+'\n'.join(bodies)+'\n'
    (out/'item_camera.inc').write_text(generated,encoding='utf-8',newline='\n')
    (out/'item_camera.patch').write_text(''.join(patch),encoding='utf-8',newline='\n')
    (out/'item_camera.json').write_text(json.dumps({'pin':PIN,'functions':evidence,'generated_sha256':hashlib.sha256(generated.encode()).hexdigest(),'adaptation':'one resource-owned STCAM semantic layout; call-local Ninja matrix root; no global matrix stack or pointer overlay'},indent=2)+'\n',encoding='utf-8',newline='\n')


def display_profile_family(out):
    text = source("src/ps2/veronica/prog/itemview.c")
    bodies, evidence, patch = [], [], []
    for name in ("MdlHideCheck", "MdlEvalflagsSet", "FlagErase", "LighterOpen", "FileSyu"):
        old = function(text, name)
        new = old
        if name == "MdlEvalflagsSet":
            new = new.replace("void MdlEvalflagsSet(unsigned short evalchk)",
                "static void ids_MdlEvalflagsSet(ItemDisplayProfileContext *ctx, unsigned short evalchk)")
            new = new.replace("MdlHideCheck(sitem.mdl.objP, itemflg[(unsigned short)evalchk][0], 1);",
                "ids_MdlHideCheck(ctx,0,recvx_source_itemflg[(unsigned short)evalchk][0],1);")
        elif name in ("MdlHideCheck", "FlagErase"):
            signature = ("void MdlHideCheck(NJS_CNK_OBJECT* op, unsigned char el, unsigned char chk)"
                if name == "MdlHideCheck" else "void FlagErase(NJS_CNK_OBJECT* op)")
            args = ", unsigned char el, unsigned char chk" if name == "MdlHideCheck" else ""
            new = new.replace(signature, "static void ids_"+name+"(ItemDisplayProfileContext *ctx, unsigned op"+args+")")
            new = new.replace("{\n", "{\n    if (!display_profile_enter(ctx,op)) return;\n", 1)
            new = new.replace("op->evalflags", "ctx->flags[op]")
            for link in ("child", "sibling"):
                new = new.replace("op->"+link+" != NULL", "ctx->pose[op]."+link+" != UINT32_MAX")
                call = name+"(op->"+link+(", el, chk);" if name == "MdlHideCheck" else ");")
                replacement = "ids_"+name+"(ctx,ctx->pose[op]."+link+(",el,chk);" if name == "MdlHideCheck" else ");")
                new = new.replace(call, replacement+"\n            if (ctx->failure) return;")
        elif name == "LighterOpen":
            new = new.replace("void LighterOpen(NJS_CNK_OBJECT* object)",
                "static void ids_LighterOpen(ItemDisplayProfileContext *ctx, unsigned object)")
            new = new.replace("object->ang[2] = 29127;",
                "if (!display_profile_angle(ctx,object,0,2,29127)) return;")
        else:
            new = new.replace("void FileSyu(NJS_CNK_OBJECT* op)",
                "static void ids_FileSyu(ItemDisplayProfileContext *ctx, unsigned op)")
            for depth in (2,1,0):
                for axis in (0,1):
                    new = new.replace("op->"+"sibling->"*depth+"ang["+str(axis)+"] = 32768;",
                        "if (!display_profile_angle(ctx,op,"+str(depth)+","+str(axis)+",32768)) return;")
        if re.search(r'\b(NJS_CNK_OBJECT|sitem|itemflg)\b|\b(?:op|object)->',new):
            raise ValueError("Unmapped display profile dependency: "+name)
        bodies.append(new)
        evidence.append({"function":name,"source_sha256":hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256":hashlib.sha256(new.encode()).hexdigest()})
        patch.extend(difflib.unified_diff(old.splitlines(True),new.splitlines(True),
            fromfile="PS2/itemview.c/"+name,tofile="native/"+name))
    generated='/* Generated complete PS2 display profile family.\n'+source('LICENSE')+'*/\n'+'\n'.join(bodies)+'\n'
    (out/'item_display_profile.inc').write_text(generated,encoding='utf-8',newline='\n')
    (out/'item_display_profile.patch').write_text(''.join(patch),encoding='utf-8',newline='\n')
    (out/'item_display_profile.json').write_text(json.dumps({'pin':PIN,'functions':evidence,
        'generated_sha256':hashlib.sha256(generated.encode()).hexdigest(),
        'adaptation':'borrowed pose/flags; checked graph indices and call-local visit set; statement-ordered angle writes; no rollback'},indent=2)+'\n',encoding='utf-8',newline='\n')


def cnk_material_family(out):
    """Complete scalar material leaves for the existing bounded geometry decoder."""
    text = source("src/ps2/veronica/prog/ps2_NinjaCnk.c")
    bodies, evidence, patch = [], [], []
    declarations = []
    for symbol in ('lNaCnkSrcAlphaMode', 'lNaCnkDstAlphaMode'):
        match = re.search(r'int ' + symbol + r'\[8\] = \{[^}]+\};', text)
        if not match:
            raise ValueError('Missing original blend map ' + symbol)
        declarations.append(match[0].replace('int ', 'static const int ', 1))
    for name in ("njCnkCmD", "njCnkCmA", "njCnkCmDa", "njCnkCmS", "njCnkCmDs", "njCnkCmAs", "njCnkCmDas"):
        old = extract(text, name)
        new = re.sub(r"CHUNK_HEAD\* " + name + r"\(CHUNK_HEAD\* pCnk\)",
            "static const unsigned char *gcm_" + name + "(GeometryMaterialWork *work,const unsigned char *pCnk)", old, count=1)
        new = new.replace("unsigned char* ucpPtr;", "const unsigned char *ucpPtr;")
        new = new.replace("Ps2_njControl3D_flag", "work->control")
        new = new.replace("(pCnk->ucHeadBits >> 3)", "(pCnk[1] >> 3)").replace("pCnk->ucHeadBits &", "pCnk[1] &")
        new = new.replace("njColorBlendingModeSys(", "geometry_material_blend(work,")
        new = new.replace("ucpPtr = (unsigned char*)&pCnk[1];", "ucpPtr = pCnk + 4;")
        for symbol, field in (("NaCnkDiffuseMaterial", "diffuse"), ("NaCnkAmbientMaterial", "ambient"),
                ("NaCnkSpeculaMaterial", "specular"), ("NaCnkAmbientFunctionEm", "ambient_function_em"),
                ("NaCnkAmbientFunctionSm", "ambient_function_sm"), ("NaCnkAmbientEm", "ambient_em"),
                ("NaCnkAmbientSm", "ambient_sm"), ("fNaCnkAlphaMaterial", "alpha"), ("fNaCnkMaterialSpeE", "exponent")):
            new = re.sub(r"\b" + symbol + r"\b", "work->" + field, new)
        new = re.sub(r"\(CHUNK_HEAD\*\)&ucpPtr\[(\d+)\]", r"&ucpPtr[\1]", new)
        if re.search(r"CHUNK_HEAD|\bNaCnk\w*|\bfNaCnk\w*|pCnk->|njColorBlending", new):
            raise ValueError("Unmapped geometry material leaf " + name)
        bodies.append(new)
        evidence.append({"function": name, "source_file": "ps2_NinjaCnk.c", "source_scope": "complete function",
            "source_sha256": hashlib.sha256(old.encode()).hexdigest(),
            "generated_sha256": hashlib.sha256(new.encode()).hexdigest()})
        patch.extend(difflib.unified_diff(old.splitlines(True), new.splitlines(True),
            fromfile="PS2/ps2_NinjaCnk.c/" + name, tofile="native/" + name))
    generated = '/* Generated complete PS2 chunk material leaves.\n' + source('LICENSE') + '*/\n' + '\n'.join(declarations + bodies) + '\n'
    (out/'cnk_geometry_material.inc').write_text(generated, encoding='utf-8', newline='\n')
    (out/'cnk_geometry_material.patch').write_text(''.join(patch), encoding='utf-8', newline='\n')
    (out/'cnk_geometry_material.json').write_text(json.dumps({'pin': PIN, 'functions': evidence,
        'generated_sha256': hashlib.sha256(generated.encode()).hexdigest(),
        'adaptation': 'complete leaves over one call-local scalar owner; checked byte spans/blend service; existing per-model geometry contract, not global Ninja continuity'}, indent=2)+'\n', encoding='utf-8', newline='\n')


def main():
    if source_pin() != PIN:
        raise ValueError("Unreviewed PS2 source revision")
    text = source("src/ps2/veronica/prog/item.c")
    sub1 = source("src/ps2/veronica/prog/sub1.c")
    records = re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", table(text, "itemdata"))
    if len(records) != 156:
        raise ValueError("itemdata size drift")
    declarations = [
        ("RecvxItemDisplayProfile", "dsptbl", "[160]"),
        ("uint8_t", "itemflg", "[41][8]"),
        ("float", "hoseipos", "[10][3]"),
        ("uint32_t", "getbulletmax", "[156][4]"),
        ("uint16_t", "itemidtbl", "[16]"),
        ("uint16_t", "idsettbl", "[16]"),
        ("uint16_t", "getmestbl", "[16]"),
    ]
    output = '/* Generated from pinned PS2 source; do not edit.\n' + source("LICENSE") + '*/\n'
    output += '#include "versions/ps2/runtime/item_tables.h"\n#include <stddef.h>\n'
    for kind, name, dimensions in declarations:
        output += f"const {kind} recvx_source_{name}{dimensions} = {table(text, name)};\n"
    output += f"const int16_t recvx_source_item_check_angles[14][6] = {table(text, 'c_a')};\n"
    output += f"const uint16_t recvx_source_item_check_messages[14] = {table(text, 'mestbl')};\n"
    output += 'const uint16_t recvx_source_inventory_item_types[156] = {' + ', '.join(r[2] for r in records) + '};\n'
    output += 'const uint16_t recvx_source_inventory_item_max[156] = {' + ', '.join(r[0] for r in records) + '};\n'
    original = function(sub1, "ItemSort")
    adapted = original.replace("void ItemSort()", "static int source_item_sort(ITEM_SORT_WORK *st, uint16_t *boundary)", 1)
    adapted, count = re.subn(r"\s*S_WORK\* st;", "", adapted, count=1)
    if count != 1:
        raise ValueError("ItemSort local owner drift")
    adapted, count = re.subn(r"\s*st = &swork;", "", adapted, count=1)
    if count != 1:
        raise ValueError("ItemSort owner assignment drift")
    # PS2 texaddr is at byte8 (pip[num1+2]); never use native texture layout.
    adapted, count = re.subn(r"\(\(NJS_TEXNAME\s*\*\)\s*&st->pip\[num1\]\)->texaddr",
                            "st->pip[num1 + 2]", adapted)
    if count != 6:
        raise ValueError("ItemSort PS2 texaddr overlay drift: " + str(count))
    if adapted.count("itemdata[wpn].type") != 7 or adapted.count("swork.flgchk") != 3:
        raise ValueError("ItemSort field projection drift")
    adapted = adapted.replace("itemdata[wpn].type", "recvx_source_inventory_item_types[wpn]")
    adapted = adapted.replace("swork.flgchk", "st->flgchk").replace("sakai =", "*boundary =")
    # Reject unsafe source reads before ItemSort's first write. EraseItem
    # reaches this check only after its own original clear/decrement writes.
    adapted = adapted.replace("    num2 = 0;", "    if (inventory_sort_valid(st->pip)) return 2;\n\n    num2 = 0;", 1)
    adapted = adapted.replace("*boundary = num1 + 2;", "*boundary = (uint16_t)(num1 + 2);")
    adapted = adapted.rstrip()[:-1] + "    return 0;\n}"
    output += r'''typedef struct { uint32_t *pip; uint8_t flgchk; } ITEM_SORT_WORK;
/* Source terminal scan needs one non-priority cell. No source writes here. */
static int inventory_sort_valid(const uint32_t *items)
{
    unsigned priority = 0;
    for (unsigned i = 2; i < 12; ++i) {
        const unsigned id = (items[i] >> 16) & 255u;
        if (id >= 156u) return 2;
        if (recvx_source_inventory_item_types[id] & 0x100u) ++priority;
    }
    return priority == 10u ? 2 : 0;
}
''' + adapted + '\n'
    output += '''
int recvx_source_inventory_sort(uint32_t items[12], uint8_t check, unsigned *boundary)
{
    uint16_t narrow_boundary;
    ITEM_SORT_WORK work = {items, check};
    const int result = source_item_sort(&work, &narrow_boundary);
    if (!result) *boundary = narrow_boundary;
    return result;
}
int recvx_source_inventory_sort_live(uint32_t items[12], uint8_t check, uint16_t *boundary)
{
    if (!items || !boundary || items[0] > 11u) return 2;
    ITEM_SORT_WORK work = {items, check};
    return source_item_sort(&work, boundary);
}
'''
    erase_original = function(sub1, "EraseItem")
    erase_adapted = erase_original.replace("void EraseItem(unsigned int* wp)",
        "static int source_erase_item(unsigned int* wp, ITEM_SORT_WORK *st, uint16_t *boundary)", 1)
    erase_adapted, count = re.subn(r"\s*S_WORK\* st;", "", erase_adapted, count=1)
    if count != 1:
        raise ValueError("EraseItem local owner drift")
    erase_adapted, count = re.subn(r"\s*st = &swork;", "", erase_adapted, count=1)
    if count != 1 or erase_adapted.count("ItemSort();") != 1:
        raise ValueError("EraseItem owner/sort drift")
    erase_adapted = erase_adapted.replace("return;", "return 0;")
    erase_adapted = erase_adapted.replace("ItemSort();", "return source_item_sort(st, boundary);")
    output += erase_adapted + '''
int recvx_source_inventory_erase(uint32_t items[12], unsigned slot,
    uint8_t check, unsigned *boundary)
{
    const unsigned sorts = slot < items[0];
    uint16_t narrow_boundary = 0;
    ITEM_SORT_WORK work = {items, check};
    const int result = source_erase_item(items + slot, &work, &narrow_boundary);
    if (!result && sorts) *boundary = narrow_boundary;
    return result;
}
int recvx_source_inventory_erase_live(uint32_t items[12], unsigned slot,
    uint8_t check, uint16_t *boundary)
{
    if (!items || !boundary || slot < 1u || slot > 11u || items[0] > 11u) return 2;
    ITEM_SORT_WORK work = {items, check};
    return source_erase_item(items + slot, &work, boundary);
}
'''
    search_original = extract(sub1, "ItemSearch")
    search_adapted = search_original.replace("unsigned int* ItemSearch(unsigned short itemid)",
        "uint32_t *recvx_source_inventory_search(uint32_t items[12], uint16_t itemid)", 1)
    if search_adapted.count("swork.pip") != 1:
        raise ValueError("ItemSearch owner drift")
    search_adapted = search_adapted.replace("swork.pip", "items")
    search_adapted = search_adapted.replace("unsigned int searchid;", "/* Unused original local searchid. */")
    output += search_adapted + '\n'
    path = WORKSPACE / "source/build/generated/item_tables.c"
    path.parent.mkdir(parents=True, exist_ok=True)
    cnk_material_family(path.parent)
    model_scale_family(path.parent)
    camera_family(path.parent)
    display_profile_family(path.parent)
    path.write_text(output, encoding="utf-8", newline="\n")
    (path.parent / "item_display_tables.json").write_text(json.dumps({
        "upstream": PIN, "source": "src/ps2/veronica/prog/item.c",
        "tables": [{"name": name, "dimensions": dimensions,
                    "source_sha256": hashlib.sha256(table(text, name).encode()).hexdigest()}
                   for _, name, dimensions in declarations],
        "generated_sha256": hashlib.sha256(output.encode()).hexdigest(),
        "adaptation": "immutable source values with fixed-width host declarations; no disk overlay"
    }, indent=2) + '\n', encoding="utf-8", newline="\n")
    (path.parent / "inventory_sort.patch").write_text(''.join(difflib.unified_diff(
        original.splitlines(keepends=True), adapted.splitlines(keepends=True),
        fromfile="PS2/sub1.c/ItemSort", tofile="native/ItemSort")), encoding="utf-8", newline="\n")
    (path.parent / "inventory_sort.json").write_text(json.dumps({
        "upstream": PIN, "source": "src/ps2/veronica/prog/sub1.c",
        "original_sha256": hashlib.sha256(original.encode()).hexdigest(),
        "portable_sha256": hashlib.sha256(adapted.encode()).hexdigest(),
        "itemdata_sha256": hashlib.sha256(table(text, "itemdata").encode()).hexdigest(),
        "patch": "explicit pip[num1+2] instead of six PS2 texaddr overlays; borrowed live uint16 boundary; source-derived type table; read-only bounds/terminal-scan check before source writes; status propagation"
    }, indent=2) + '\n', encoding="utf-8", newline="\n")
    (path.parent / "inventory_erase.patch").write_text(''.join(difflib.unified_diff(
        erase_original.splitlines(keepends=True), erase_adapted.splitlines(keepends=True),
        fromfile="PS2/sub1.c/EraseItem", tofile="native/EraseItem")), encoding="utf-8", newline="\n")
    (path.parent / "inventory_erase.json").write_text(json.dumps({
        "upstream": PIN, "source": "src/ps2/veronica/prog/sub1.c",
        "original_sha256": hashlib.sha256(erase_original.encode()).hexdigest(),
        "portable_sha256": hashlib.sha256(erase_adapted.encode()).hexdigest(),
        "patch": "borrowed live pip/uint16 boundary; clear and decrement precede checked generated ItemSort; source early return and prefix writes retained"
    }, indent=2) + '\n', encoding="utf-8", newline="\n")
    (path.parent / "inventory_search.patch").write_text(''.join(difflib.unified_diff(
        search_original.splitlines(keepends=True), search_adapted.splitlines(keepends=True),
        fromfile="PS2/sub1.c/ItemSearch", tofile="native/ItemSearch")), encoding="utf-8", newline="\n")
    (path.parent / "inventory_search.json").write_text(json.dumps({
        "upstream": PIN, "source": "src/ps2/veronica/prog/sub1.c",
        "original_sha256": hashlib.sha256(search_original.encode()).hexdigest(),
        "portable_sha256": hashlib.sha256(search_adapted.encode()).hexdigest(),
        "patch": "complete function; borrowed inventory words; fixed-width public declaration; original slots1..11/first-match/no-match preserved"
    }, indent=2) + '\n', encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
