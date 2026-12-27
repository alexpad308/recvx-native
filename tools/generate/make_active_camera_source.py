"""Adopt the pinned static-camera initialization/control family over CAM_WORK."""
from project_paths import WORKSPACE
from source_inputs import enhanced_source, source_pin
import difflib
import hashlib
import json
import re
from make_pad_source import ROOT, UP, PIN, source
from make_title_state import extract



def emit_camera_view(out, notice):
    path = "src/ps2/veronica/prog/camera.c"
    original = extract(source(path), "bhControlCamera")
    reference = extract(enhanced_source(path), "bhControlCamera")
    if reference != original:
        raise ValueError("Review camera view selected fork divergence")
    replacements = [
        ("void bhControlCamera()", "void source_bhControlCamera(CameraViewContext *context)"),
        ("NJS_VECTOR", "CameraViewVector"),
        ("cam.", "context->work."),
        ("cmat", "camera_view_base"),
        ("(CameraViewVector*)&context->work.vx", "&context->work.direction"),
        ("(CameraViewVector*)&context->work.wpx", "&context->work.eye"),
        ("context->work.vx", "context->work.direction.x"),
        ("context->work.vy", "context->work.direction.y"),
    ]
    replacements += [(name+"(", service+"(context, ") for name,service in (
        ("njSetPerspective", "camera_view_perspective"),
        ("njSetMatrix", "camera_view_set"), ("njGetMatrix", "camera_view_get"),
        ("njUnitMatrix", "camera_view_unit"), ("njTranslate", "camera_view_translate"),
        ("njRotateX", "camera_view_rotate_x"), ("njRotateY", "camera_view_rotate_y"),
        ("njRotateZ", "camera_view_rotate_z"), ("njCalcVector", "camera_view_vector"),
        ("njCalcPoint", "camera_view_point"))]
    adopted = original
    for before, after in replacements:
        if before not in adopted:
            raise ValueError("Camera view operand drift: "+before)
        adopted = adopted.replace(before, after)
    inverse = adopted
    for before, after in reversed(replacements):
        inverse = inverse.replace(after, before)
    if inverse != original:
        raise ValueError("Camera view inverse drift")
    adopted = "static " + adopted
    (out/"camera_view_source.inc").write_text(notice+adopted+"\n", encoding="utf-8")
    (out/"camera_view_source.patch").write_text("".join(difflib.unified_diff(
        original.splitlines(True), adopted.splitlines(True), fromfile=path+":bhControlCamera",
        tofile="camera_view_source.inc:source_bhControlCamera")), encoding="utf-8")
    (out/"camera_view_source.json").write_text(json.dumps({
        "upstream": PIN, "functions": [{"function":"bhControlCamera", "source":path,
        "source_sha256":hashlib.sha256(original.encode()).hexdigest(),
        "adopted_sha256":hashlib.sha256(adopted.encode()).hexdigest(),
        "generated_symbol":"source_bhControlCamera", "complete":True,
        "wrapper_prefix":"static ", "replacements":replacements, "inverse_matches_source":True,
        "selected_fork":{"source_sha256":hashlib.sha256(reference.encode()).hexdigest(),"review":"equal"},
        "caller":"room_camera_at/event apply/project_pose/project_offset -> lower source producer",
        "owner":"call-local derived work/matrix; live CAM_WORK and publication timing unchanged",
        "outputs":["view_matrix", "direction", "eye", "current_matrix", "screen_distance", "screen_matrix", "cone_normal/position"],
        "services":"Ninja sincos; ordered XYZ affine matrix; signed half/640 screen; CPU cone; D3D VP/depth replaces retired VU clip/register submissions",
        "boundary":"host affine W, libm/VU rounding and caller phase not PS2 byte/runtime parity"}]}, indent=2)+"\n", encoding="utf-8")

def main():
    if source_pin() != PIN:
        raise ValueError("Review active camera family before changing the PS2 pin")
    types = source("include/ps2/veronica/prog/types.h")
    declarations = []
    for name in ("CAM_WRK", "CUT_WRK", "CUT_WORK", "CAM_KEYF_WORK", "EVC_WORK"):
        declarations.append(re.search(r"typedef struct " + name + r"\s*\{.*?\} " + name + ";", types, re.S)[0])
    player_header = source("include/ps2/veronica/prog/player.h")
    # EXP_WORK is already owned by actor_source_types.h in production.  The
    # camera borrows the live SYS.plexwp allocation and must not emit a second
    # typedef into title_state's monitor translation unit.
    fork_cut = enhanced_source("src/ps2/veronica/prog/cut.c")
    fork_expansion = re.search(r"typedef struct EXP_WORK\s*\{.*?\} EXP_WORK;",
        enhanced_source("include/ps2/veronica/prog/player.h"), re.S)[0]
    expansion = re.search(r"typedef struct EXP_WORK\s*\{.*?\} EXP_WORK;", player_header, re.S)[0]
    if expansion != fork_expansion:
        raise ValueError("Review camera EXP_WORK selected fork ABI divergence")
    bodies, evidence, patches = [], [], []
    eye = extract(source("src/ps2/veronica/prog/cut.c"), "bhSetPlEyeCamera")
    if hashlib.sha256(eye.encode()).hexdigest() != "4f4c0f24e1f5d7ed4753d4251c28a45162264958cd0e63a2e1231e3b3278e108":
        raise ValueError("PS2 player eye camera source drift")
    eye_replacements = [
        ("sys->st_flg", "state"),
        ("plp->mode0", "mode0"), ("plp->mode1", "mode1"),
        ("plp->wax", "pitch"), ("plp->ay", "yaw"),
        ("njCalcPoint(&plp->mlwP->owP[5].mtx, &pos, (NJS_POINT3*)&cam.px);",
         "NJS_POINT3 transformed;\n        njCalcPoint((void *)joint, &pos, &transformed);\n        cam.px = transformed.x; cam.py = transformed.y; cam.pz = transformed.z;"),
        ("ABS(", "abs("),
        ("void bhSetPlEyeCamera()", "static void source_bhSetPlEyeCamera(uint32_t state, unsigned mode0, unsigned mode1, int pitch, int yaw, const float *joint)"),
    ]
    adapted_eye = eye
    for before, after in eye_replacements:
        if before not in adapted_eye:
            raise ValueError("PS2 eye camera operand drift: " + before)
        adapted_eye = adapted_eye.replace(before, after)
    inverse_eye = adapted_eye
    for before, after in reversed(eye_replacements):
        inverse_eye = inverse_eye.replace(after, before)
    if inverse_eye != eye:
        raise ValueError("PS2 eye camera inverse drift")
    bodies.append(adapted_eye)
    evidence.append({"function":"bhSetPlEyeCamera","complete":True,"inverse_matches_source":True,
        "source_sha256":hashlib.sha256(eye.encode()).hexdigest(),
        "adopted_sha256":hashlib.sha256(adapted_eye.encode()).hexdigest(),
        "replacements":eye_replacements,"owner":"live CAM_WORK and accepted player pose"})
    patches.extend(difflib.unified_diff((eye+"\n").splitlines(True),(adapted_eye+"\n").splitlines(True),
        fromfile="cut.c:bhSetPlEyeCamera",tofile="active_camera_source.inc:source_bhSetPlEyeCamera"))
    names = ("bhCheckCutAttribute", "bhCheckNearAttrOffCutRange", "bhCalcActiveYpos",
             "bhCalcActiveZang", "bhCalcActivePers", "bhInitActiveCamera", "bhControlActiveCamera",
             "bhMakeCameraVector", "bhGetCameraPosition", "bhSetFixedCut", "bhSetEventFixedCut", "bhSetRenderCut", "bhCheckClipPoint")
    prototypes = []
    for name in names:
        path = "src/ps2/veronica/prog/" + ("camera.c" if name in ("bhMakeCameraVector", "bhGetCameraPosition") else "cut.c")
        if name == "bhCheckClipPoint":
            path = "src/ps2/veronica/prog/pwksub.c"
        original = extract(source(path), name)
        replacements = [("&rom->cutp[cam.ncut]", "active_cut")]
        if name in ("bhInitActiveCamera", "bhControlActiveCamera"):
            replacements += [("((float*)plp->exp0)[24]", "plp->exp0->plx"),
                             ("((float*)plp->exp0)[26]", "plp->exp0->plz")]
            if name == "bhInitActiveCamera":
                replacements.append(("((float*)plp->exp0)[25]", "plp->exp0->ply"))
        selected_fork = {}
        if name in ("bhInitActiveCamera", "bhControlActiveCamera"):
            reference = extract(fork_cut, name)
            reviewed = reference
            optional = re.findall(r"#ifdef TARGET_PC\n.*?#endif\n", reviewed, re.S)
            if name == "bhControlActiveCamera":
                if len(optional) != 1 or "PC_ROOM_SLOPES" not in optional[0] or "plp->py + ci->h" not in optional[0]:
                    raise ValueError("Review active camera selected fork slope divergence")
                reviewed = reviewed.replace(optional[0], "", 1)
            if reviewed != original:
                raise ValueError("Review active camera selected fork divergence beyond optional slopes")
            selected_fork = {"source_sha256": hashlib.sha256(reference.encode()).hexdigest(),
                "review": "optional TARGET_PC slope Y excluded; remaining source equal" if optional else "equal",
                "without_optional_matches_ps2": True}
        adopted = original
        for old, new in replacements:
            adopted = adopted.replace(old, new)
        if name in ("bhSetFixedCut", "bhSetEventFixedCut"):
            adopted=adopted.replace("rom->cutp[cno]", "fixed_cut[0]").replace("rom->evcp[cno]", "fixed_event[0]")
            adopted=adopted.replace("plp->px", "plp->gpx").replace("plp->pz", "plp->gpz")
            for old,new in (("st_flg","state_flags"),("fil_no","filter_number"),("fil_rt","filter_rate")):
                adopted=adopted.replace("sys->"+old,"sys->"+new)
        if name == "bhCheckCutAttribute":
            # Only cam.ncut can be observed by this original loop. Borrow one
            # decoded CUT rather than projecting unrelated room records.
            adopted = adopted.replace("cp = rom->cutp;", "cp = active_cut;")
            adopted = adopted.replace("i = 0; i < rom->cut_n; i++, cp++", "i = cam.ncut; i <= cam.ncut; i++")
        world_helper = name in ("bhMakeCameraVector", "bhGetCameraPosition")
        helper_replacements = []
        wrapper = ""
        if world_helper:
            # One complete source body serves persistent publication and isolated
            # derived snapshots. Explicit matrices never select active_matrix.
            helper_replacements.append(("void " + name + "()",
                "void source_" + name + "(CAM_WORK *work, float *matrix)"))
            helper_replacements.append(("cam.", "work->"))
            helper_replacements += [(fn + "(" + operand, fn + "(matrix")
                for fn in ("njUnitMatrix", "njTranslate", "njRotateX", "njRotateY", "njRotateZ", "njCalcVector", "njCalcPoint")
                for operand in ("NULL", "0") if fn + "(" + operand in adopted]
            for before, after in helper_replacements:
                if not adopted.count(before):
                    raise ValueError("Camera helper operand drift: " + name + ": " + before)
                adopted = adopted.replace(before, after)
            inverse = adopted
            for before, after in reversed(helper_replacements):
                inverse = inverse.replace(after, before)
            if inverse != original:
                raise ValueError("Camera helper inverse drift: " + name)
            wrapper = "static void " + name + "(void) { source_" + name + "(&cam, NULL); }"
            prototypes.append("static void " + name + "(void);")
        if name == "bhSetRenderCut":
            reference = extract(fork_cut, name)
            if reference != original:
                raise ValueError("Review render-cut selected fork divergence")
            helper_replacements = [
                ("void bhSetRenderCut(int cno)",
                 "void source_bhSetRenderCut(int cno, CAM_WORK *work, const CUT_WORK *cut, RecvxRoomCameraView *view)"),
                ("(CAM_WRK*)&rom->cutp[cno].cam", "(CAM_WRK*)cut->cam"),
                ("bhSetHideObjLgt(cno);", "render_cut_hide(cut, work, view);"),
                ("cam.", "work->")]
            for before, after in helper_replacements:
                if before not in adopted:
                    raise ValueError("Render-cut operand drift: " + before)
                adopted = adopted.replace(before, after)
            inverse = adopted
            for before, after in reversed(helper_replacements):
                inverse = inverse.replace(after, before)
            if inverse != original:
                raise ValueError("Render-cut inverse drift")
            selected_fork = {"source_sha256": hashlib.sha256(reference.encode()).hexdigest(), "review": "equal"}
        if name == "bhCheckClipPoint":
            fork = extract(enhanced_source(path), name)
            optional = "#ifdef TARGET_PC\n    if (!pc_model_cull()) return 0;   /* option / third person: always drawn */\n#endif\n"
            reviewed = fork.replace(optional, "", 1).replace("PC_CLIP_X0", "1472.0f").replace("PC_CLIP_X1", "2624.0f")
            if reviewed != original:
                raise ValueError("Review clip-point fork divergence")
            helper_replacements = [
                ("int bhCheckClipPoint(NJS_POINT3* pos)", "int source_bhCheckClipPoint(const RecvxRoomCameraView *view, NJS_POINT3* pos)"),
                ("NJS_POINT2 p2;", "ACTIVE_CLIP_POINT2 p2;"),
                ("njProjectScreen(cam.mtx, pos, &p2);", "active_clip_project(view, pos, &p2);"),
                ("njCalcPoint(cam.mtx, pos, &p3);", "active_calc_point((void*)view->view_matrix, pos, &p3);")]
            for before, after in helper_replacements:
                if before not in adopted: raise ValueError("Clip-point operand drift: " + before)
                adopted = adopted.replace(before, after)
            inverse = adopted
            for before, after in reversed(helper_replacements): inverse = inverse.replace(after, before)
            if inverse != original: raise ValueError("Clip-point inverse drift")
            selected_fork = {"source_sha256": hashlib.sha256(fork.encode()).hexdigest(),
                "review": "TARGET_PC culling bypass and PC_CLIP_X0/X1 widescreen bounds excluded; PS2 strict bounds retained"}
        adopted = "static " + adopted
        prototypes.append(adopted.split("{", 1)[0].strip() + ";")
        bodies.append(adopted)
        if wrapper:
            bodies.append(wrapper)
        evidence.append({"function": name, "source": path,
                         "sha256": hashlib.sha256(original.encode()).hexdigest(),
                         "adopted_sha256": hashlib.sha256(adopted.encode()).hexdigest(),
                         **({"replacements": helper_replacements, "wrapper_prefix": "static ",
                             "generated_symbol": "source_" + name, "inverse_matches_source": True,
                             "owner": "explicit CAM_WORK and matrix; persistent wrappers pass sole cam/current matrix, snapshots pass call-local derived work/matrix",
                             "wrapper": wrapper, "body_already_registered": True,
                             "scope": "mathematical snapshot reuse at existing caller timing; authored publication timing remains open"}
                            if world_helper else {}),
                         **({"replacements": replacements, "wrapper_prefix": "static ", "selected_fork": selected_fork,
                             "owner": "borrow live SYS.plexwp EXP_WORK for init writes and continuous reads; native action x/z is an explicit subset writer"}
                            if name in ("bhInitActiveCamera", "bhControlActiveCamera") else {})})
        if name == "bhSetRenderCut":
            evidence[-1].update(complete=True, generated_symbol="source_bhSetRenderCut",
                replacements=helper_replacements, wrapper_prefix="static ", inverse_matches_source=True,
                selected_fork=selected_fork,
                owner="call-local copy of sole CAM_WORK; cut0 pose and hide view consumed by production auxiliary submission; live camera untouched",
                caller="recvx_camera_render_cut -> main.cpp auxiliary room/actor pass",
                boundary="complete render-cut body only; bhControlCamera/light/OT/GS destination remain separate")
        if name == "bhCheckClipPoint":
            evidence[-1].update(complete=True, generated_symbol="source_bhCheckClipPoint",
                replacements=helper_replacements, wrapper_prefix="static ", inverse_matches_source=True,
                selected_fork=selected_fork, owner="accepted camera view and live NaView aspect/offset; call-local query only",
                caller="main auxiliary admission -> recvx_camera_clip_point -> source_bhCheckClipPoint",
                boundary="source center-point gate only; Type11/initflag/OT/rendertex target remain open")
        patches.extend(difflib.unified_diff(original.splitlines(True), adopted.splitlines(True),
                       fromfile=path + ":" + name, tofile="active_camera_source.inc:" + name))
    prefix = '''
typedef NJS_POINT3 NJS_VECTOR;
typedef struct { float mtx[16]; } ACTIVE_OBJECT;
typedef struct { ACTIVE_OBJECT *owP; } ACTIVE_MODEL;
/* bhSetHideObjLgt render-cut projection: borrow only visibility bitsets.
 * Auxiliary single-light draw does not mutate persistent room light flags. */
static void render_cut_hide(const CUT_WORK *cut, const CAM_WORK *work, RecvxRoomCameraView *view) {
    const CAM_WRK *ci = &cut->cam[work->camver];
    memcpy(view->hidden_objects, ci->hidobj, sizeof(ci->hidobj));
    memcpy(view->hidden_lights, ci->hidlgt, sizeof(ci->hidlgt));
}
static CUT_WORK *active_cut;
static CUT_WORK *fixed_cut;
static EVC_WORK *fixed_event;
static void bhSetHideObjLgt(int cno);
static void bhSetEventHideObjLgt(int cno,int kno);
static void bhChangeViewClipRM(void);
static void bhChangeClipVolumeRM(void);
static void bhChangeBackColor(void);
static void bhChangeViewClip(int stage,int room,int room_case,int number);
static void bhChangeClipVolume(int stage,int room,int room_case,int number);
static void bhChangeBackColorEvt(void);
static struct { unsigned mode0, mode1, mode2; uint32_t flg, stflg;
    float gpx, gpy, gpz; int flr_no; EXP_WORK *exp0; ACTIVE_MODEL *mlwP; } active_player;
static struct { float grand[32]; } active_room;
#define plp (&active_player)
#define rom (&active_room)
#define NJM_ANG_DEG(n) ((n) * (360.0f / 65536.0f))
#define NJM_DEG_ANG(n) ((int)((n) * (65536.0f / 360.0f)))
#define njArcTan2(y,x) ((int)(atan2f((float)(y),(float)(x)) * (65536.0f / (2 * 3.141592f))))
#define njSqrt sqrtf
#define njScalor active_scalor
#define njUnitVector active_unit_vector
#define njInnerProduct active_inner_product
#define njUnitMatrix active_unit_matrix
#define njRotateX active_rotate_x
#define njRotateY active_rotate_y
#define njRotateZ active_rotate_z
#define njTranslate active_translate
#define njCalcVector active_calc_vector
#define njCalcPoint active_calc_point
static float active_matrix[16];
static float active_scalor(NJS_VECTOR *v) { return sqrtf(v->x*v->x+v->y*v->y+v->z*v->z); }
static void active_unit_vector(NJS_VECTOR *v) { float n=active_scalor(v); if(n){v->x/=n;v->y/=n;v->z/=n;} }
static float active_inner_product(NJS_VECTOR *a,NJS_VECTOR *b) { return a->x*b->x+a->y*b->y+a->z*b->z; }
static float *active_matrix_target(void *matrix) { return matrix ? (float*)matrix : active_matrix; }
static void active_unit_matrix(void *matrix) { float *m=active_matrix_target(matrix);memset(m,0,16*sizeof(float));
    m[0]=m[5]=m[10]=m[15]=1; }
static void active_rotate(float *m,unsigned a,unsigned b,int angle) { float s,c; recvx_player_sincos(angle,&s,&c);
    for(unsigned i=0;i<4;++i){float x=m[a*4+i],y=m[b*4+i];
        m[a*4+i]=c*x+s*y;m[b*4+i]=-s*x+c*y;} }
static void active_rotate_x(void *matrix,int a){active_rotate(active_matrix_target(matrix),1,2,a);}
static void active_rotate_y(void *matrix,int a){active_rotate(active_matrix_target(matrix),2,0,a);}
static void active_rotate_z(void *matrix,int a){active_rotate(active_matrix_target(matrix),0,1,a);}
static void active_translate(void *matrix,float x,float y,float z){float *m=active_matrix_target(matrix);
    for(unsigned i=0;i<3;++i)m[12+i]+=x*m[i]+y*m[4+i]+z*m[8+i];}
static void active_calc_vector(void *matrix,NJS_VECTOR *p,NJS_VECTOR *out){float *m=active_matrix_target(matrix);NJS_VECTOR v=*p;
    out->x=m[0]*v.x+m[4]*v.y+m[8]*v.z;
    out->y=m[1]*v.x+m[5]*v.y+m[9]*v.z;
    out->z=m[2]*v.x+m[6]*v.y+m[10]*v.z;}
static void active_calc_point(void *matrix,NJS_POINT3 *p,NJS_POINT3 *out){float *m=active_matrix_target(matrix);active_calc_vector(matrix,p,out);
    out->x+=m[12];out->y+=m[13];out->z+=m[14];}
'''
    prefix += """
typedef struct { float x,y; } ACTIVE_CLIP_POINT2;
static void active_clip_project(const RecvxRoomCameraView *view,NJS_POINT3 *pos,ACTIVE_CLIP_POINT2 *out) {
    NJS_POINT3 point;
    active_calc_point((void*)view->view_matrix,pos,&point);
    out->x=fNaViwOffsetX+point.x*fNaViwAspectW*view->screen_distance/point.z;
    out->y=fNaViwOffsetY+point.y*fNaViwAspectH*view->screen_distance/point.z;
}
"""
    suffix = "\n" + "\n".join("#undef " + n for n in (
        "plp", "rom", "NJM_ANG_DEG", "NJM_DEG_ANG", "njArcTan2", "njSqrt", "njScalor",
        "njUnitVector", "njInnerProduct", "njUnitMatrix", "njRotateX", "njRotateY", "njRotateZ",
        "njTranslate", "njCalcVector", "njCalcPoint")) + "\n"
    out = WORKSPACE / "source/build/generated"
    notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text() + "*/\n"
    emit_camera_view(out, notice)
    # Original short truncation and nested temporaries are intentional PS2 C.
    # Scope warnings to adopted bodies, never to host admission/decoder code.
    (out / "active_camera_source.inc").write_text(notice + "\n".join(declarations) + prefix +
        "\n".join(prototypes) + "\n#pragma warning(push)\n#pragma warning(disable:4244 4456)\n" +
        "\n".join(bodies) + "\n#pragma warning(pop)\n" + suffix, encoding="utf-8")
    (out / "active_camera_source.patch").write_text("".join(patches), encoding="utf-8")
    (out / "active_camera_source.json").write_text(json.dumps({"upstream": PIN,
        "functions": evidence, "state": "borrow authoritative CAM_WORK and live SYS.plexwp EXP_WORK; call-scoped decoded CUT/player view",
        "expansion": {"source": "include/ps2/veronica/prog/player.h", "source_sha256": hashlib.sha256(expansion.encode()).hexdigest(),
            "size": 124, "alignment": 4, "fields": {"plx": 96, "ply": 100, "plz": 104},
            "abi": "scalar native EXP_WORK matches source field types/offsets; never PS2 pointers or save overlay",
            "retired": "27-float initialization and continuous scratch owners; action target is derived on initialization"}}, indent=2))


if __name__ == "__main__":
    main()
