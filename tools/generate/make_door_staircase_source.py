"""Adopt pinned door setup/procedures with explicit native scalar ownership."""
from project_paths import WORKSPACE
from source_inputs import source_pin
import difflib
import hashlib
import json
import re
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_pad_source import ROOT, UP, PIN, source, function

if source_pin() != PIN:
    raise ValueError("Review door source before updating upstream")

header = source("include/ps2/veronica/prog/door.h")
source_types = source("include/ps2/veronica/prog/types.h")
text = source("src/ps2/veronica/prog/door.c")
def door_body(name):
    # This one original signature has a trailing DWARF comment before its
    # opening brace; preserve that source identity without changing the shared
    # extractor used by every other production family.
    if name == "LightSubAmb":
        match=re.search(r"^static void LightSubAmb\([^\n]*\n\{.*?^\}", text, re.M|re.S)
        if not match:raise ValueError("LightSubAmb source signature drift")
        return match[0]
    return function(text,name)

comparators = {"CompareFloat": "recvx_door_compare_float", "CompareSint32": "recvx_door_compare_sint32"}
names = tuple(comparators) + ("SetSoundTiming", "ControlSoundTiming", "FadeProc1", "DoorProc1", "VectorMove", "ViewProc1", "ViewProc2", "ViewProc3", "ViewProc4", "ViewProc5", "ViewProc6", "ViewProc7", "PuruProc1", "DoorProc7", "DoorProc3", "DoorProc2", "DoorProc6", "DoorProc5", "DoorProc4", "DokiProcLgt", "LightSubAmb", "LightSubPnt", "LightProc1", "LightProc2", "ryExcuteFade")
types = "\n".join(re.search(r"typedef struct " + name + r"\s*\{.*?\} " + name + ";", header, re.S)[0]
                  for name in ("LIGHTPROC_WORK", "FADEPROC_WORK", "DOORPROC1_WORK", "VIEWPROC1_WORK", "VIEWPROC2_WORK", "VIEWPROC3_WORK", "VIEWPROC4_WORK", "VIEWPROC5_WORK", "VIEWPROC6_WORK", "PURUPROC_WORK", "DOORPROC7_WORK", "DOORPROC3_WORK", "DOORPROC2_WORK", "DOORPROC5_WORK", "DOORPROC4_WORK"))
light_type = re.search(r"typedef struct LGT_WRK\s*\{.*?\} LGT_WRK;", source_types, re.S)[0]
types = light_type + "\n" + types
# View7 delegates to View1 on the same parameter record. Use one C type
# for both reads after verifying the source field declarations agree.
view1_fields = re.search(r"typedef struct VIEWPROC1_WORK\s*\{(.*?)\}", header, re.S)[1]
view7_fields = re.search(r"typedef struct VIEWPROC7_WORK\s*\{(.*?)\}", header, re.S)[1]
if re.sub(r"\s+|//[^\n]*", "", view7_fields) != re.sub(r"\s+|//[^\n]*", "", view1_fields):
    raise ValueError("View7 and View1 source layout drift")
# Keep one bhSetDoor partial identity: the source clip-selection span and
# existing contiguous status/sound suffix. Checked PMB decoding owns case
# selection; aspect/texture/device and callback-table spans remain explicit gaps.
setup_full = function(text, "bhSetDoor")
setup_start = setup_full.index("    if ((dwP->dmo_atr & 0x1))")
clip_start = setup_full.index("    near = -2.0f;")
clip_end = setup_full.index("    njClipZ(near, far);") + len("    njClipZ(near, far);")
clip_slice = setup_full[clip_start:clip_end]
clip_table = re.search(r"    static DMO_CLIP dmo_clip\[2\] =.*?    };", setup_full, re.S)[0]
clip_type = re.search(r"typedef struct DMO_CLIP\s*\{.*?\} DMO_CLIP;", header, re.S)[0]
types += "\n" + clip_type
setup_body = ("static void source_bhSetDoor_state(_door_wrk* dwP, const DoorSetupProfile* ptP)\n{\n"
    "    float near, far;\n    int i;\n" + clip_table + "\n" + clip_slice + "\n"
    + setup_full[setup_start:])
dki_puru = re.search(r"    static const PURUPROC_WORK DkiPru = .*?    };", setup_full, re.S)[0]
# Adopt the contiguous procedural loop, excluding immediate sound/draw and
# the later sound/return tail. Explicit wrapper braces close the sliced outer
# gate; this remains one partial bhControlDoor identity, never a complete body.
control_full = function(text, "bhControlDoor")
control_start = control_full.index("    lop = dwP->spd_mde;")
control_end = control_full.index("        } while (lop-- != DMO_SPD_1);") + len("        } while (lop-- != DMO_SPD_1);")
control_slice = control_full[control_start:control_end]
control_body = "static void source_bhControlDoor_pass(_door_wrk* dwP)\n{\n    int lop;\n" + control_slice + "\n    }\n}"
# Same bhControlDoor partial identity, with two more original ordered ranges.
# Entry completion is captured before the procedural loop by the existing frame
# owner; immediate has that external gate, while closing keeps its live gate.
immediate_start = control_full.index("        if ((dwP->status & 0x20000))")
immediate_end = control_full.index("        dwP->status &= ~0xF0000;") + len("        dwP->status &= ~0xF0000;")
closing_start = control_full.index("    if ((dwP->status & 0x20))", immediate_end)
closing_end = control_full.index("    if (!(dwP->status & 0x40))", closing_start)
sound_fragments = []
for name,start,end in (("immediate",immediate_start,immediate_end),("closing",closing_start,closing_end)):
    segment=control_full[start:end]
    symbol="source_bhControlDoor_"+name
    generated="static void "+symbol+"(_door_wrk* dwP)\n{\n"+segment+"\n}"
    sound_fragments.append(dict(name=name,source_start=start,source_end=end,
        source_sha256=hashlib.sha256(segment.encode()).hexdigest(),generated_symbol=symbol,
        generated_sha256=hashlib.sha256(generated.encode()).hexdigest(),generated_body=generated))
speed1 = re.search(r"DMO_SPD_1\s*=\s*(\d+)", header)
if not speed1 or speed1[1] != "0":
    raise ValueError("Review door source speed1 enum before updating")
prefix = r'''
/* Generated from pinned PS2 door.c. Preserve upstream notices; do not edit.
 * Only the scalar owner projection and Ninja/device seams are host-owned. */
#include "versions/ps2/runtime/door_motion.h"
#include "versions/ps2/runtime/player_control.h"
#include <math.h>
#include <string.h>
#include <stddef.h>
#include <limits.h>
typedef struct { float x,y,z; } NJS_POINT3;
typedef NJS_POINT3 NJS_VECTOR;
typedef float NJS_MATRIX[16];
_Static_assert(sizeof(NJS_POINT3)==12, "source point copy size");
typedef struct { float pos[3]; int ang[3]; uint32_t evalflags, model; } NJS_CNK_OBJECT;
/* Field projections only: no 32-bit PS2 pointer/union overlay is imported. */
typedef struct {
    RecvxDoorFadeDraw draw;
    unsigned blending_calls;
    int failed;
} DoorFadeCapture;
typedef struct { float x,y; } NJS_POINT2;
typedef struct { uint32_t color; } NJS_COLOR;
typedef struct {
    NJS_POINT2 *p; NJS_COLOR *col; void *tex; int num;
} NJS_POINT2COL;
_Static_assert(sizeof(NJS_POINT2)==8 && sizeof(NJS_COLOR)==4, "source fade scalar widths");
_Static_assert(sizeof(unsigned int)==4, "source fade multiplication wraps at 32 bits");
'''
owner = r'''
/* Only the checked initial PT_WORK view selector is projected, never PS2
 * PH/PT pointer arithmetic or layout. Later ViewProc phases do not reselect. */
typedef struct { int vew_no; } DoorSetupProfile;
typedef struct _door_wrk {
    uint32_t status;
    int dmo_typ,prti_no,clip_calls,clip_failed;
    RecvxDoorClip clip;
    int BgmSet[11];
    struct { unsigned obj_num; } dor_mdl;
    int time,dki_mode;
    NJS_POINT3 lgt_pnt_rte,lgt_amb_off;
    void *lpP;
    int lgt_mode,light_failed;
    RecvxDoorLight light;
    float fde_rate;
    unsigned int fde_col;
    int fde_mode, fde_reg;
    FADEPROC_WORK *fpP;
    int dmo_atr, vew_mode, vew_reg, vew_tmp, vew_ang[3];
    int vew_ang_speed, vew_yaw, vew_pitch;
    float vew_speed, vew_adj_pos, vew_adj_ang, vew_adj_pos_add, vew_adj_ang_add;
    NJS_POINT3 vew_pos, vew_bak;
    void *vpP;
    void (*vew_prcP)(struct _door_wrk *);
    int pru_mode, pru_reg, pru_tim;
    const PURUPROC_WORK *ppP;
    void (*pru_prcP)(struct _door_wrk *);
    int dor_mode,dor_reg,dor_snd,dor_snd_exd,dor_ang_speed;
    NJS_CNK_OBJECT *objP;
    int dor_yaw,dor_pitch; float dor_speed,dor_flt;
    RecvxDoorSoundRequest audio_requests[7];
    unsigned audio_count;
    int audio_failed;
    int arithmetic_failed;
    /* Only this call borrows the existing frame transaction. No persistent
     * work pointer or second gameplay owner escapes this projection. */
    const RecvxDoorParameters *control_params;
    RecvxDoorProcedures *control_state;
    unsigned control_object_count;
    int spd_mde,control_failed;
    void (*fde_prcP)(struct _door_wrk *);
    void (*dor_prcP)(struct _door_wrk *);
    void (*lgt_prcP)(struct _door_wrk *);
    void *dpP;
} _door_wrk;
/* Capture the actual negative Ninja clip inputs on this call-local owner.
 * A failed capture cannot publish the later native setup transaction. */
static void door_setup_clip(_door_wrk *w,float near_z,float far_z) {
    if(w->clip_calls || !isfinite(near_z) || !isfinite(far_z) ||
       near_z>=0.0f || far_z>=near_z) {w->clip_failed=1;return;}
    w->clip.near_z=near_z;w->clip.far_z=far_z;++w->clip_calls;
}
#define njClipZ(near_z,far_z) door_setup_clip(dwP,(near_z),(far_z))
_Static_assert(sizeof(DMO_CLIP)==0x14, "source clip table scalar layout");
_Static_assert(sizeof(LGT_WRK)==0x24, "source door point-light stride");
_Static_assert(sizeof(LIGHTPROC_WORK)==0x7c, "source door light-profile stride");
_Static_assert(offsetof(LIGHTPROC_WORK,lgt_dat)==0x10, "source door light header");
/* Ninja setters capture the actual source-authored values on this call-local
 * work. D3D11 consumes the accepted view later, without repeated submissions. */
static void njAddVector(NJS_VECTOR *dst, const NJS_VECTOR *src) {
    dst->x+=src->x;dst->y+=src->y;dst->z+=src->z;
}
static void njSubVector(NJS_VECTOR *dst,const NJS_VECTOR *src) {
    dst->x-=src->x;dst->y-=src->y;dst->z-=src->z;
}
#define njSqrt sqrtf
static int door_light_index(_door_wrk *w,int light) {
    if(light<2 || light>4) {w->light_failed=1;return -1;}
    return light-2;
}
static void door_light_ambient(_door_wrk *w,float r,float g,float b) {
    w->light.ambient[0]=r;w->light.ambient[1]=g;w->light.ambient[2]=b;
}
static void door_light_point(_door_wrk *w,int light,float x,float y,float z) {
    const int i=door_light_index(w,light);if(i<0)return;
    w->light.points[i].position[0]=x;w->light.points[i].position[1]=y;w->light.points[i].position[2]=z;
}
static void door_light_color(_door_wrk *w,int light,float r,float g,float b) {
    const int i=door_light_index(w,light);if(i<0)return;
    w->light.points[i].color[0]=r;w->light.points[i].color[1]=g;w->light.points[i].color[2]=b;
}
static void door_light_range(_door_wrk *w,int light,float near_range,float far_range) {
    const int i=door_light_index(w,light);if(i<0)return;
    w->light.points[i].near_squared=near_range*near_range;
    w->light.points[i].far_squared=far_range*far_range;
}
static void door_light_switch(_door_wrk *w,int light,int enabled) {
    const int i=door_light_index(w,light);if(i<0)return;
    if(enabled)w->light.enabled_mask|=1u<<(unsigned)i;
    else w->light.enabled_mask&=~(1u<<(unsigned)i);
}
#define njCnkSetEasyMultiAmbient(r,g,b) door_light_ambient(dwP,(r),(g),(b))
#define njCnkSetEasyMultiLightPoint(n,x,y,z) door_light_point(dwP,(n),(x),(y),(z))
#define njCnkSetEasyMultiLightColor(n,r,g,b) door_light_color(dwP,(n),(r),(g),(b))
#define njCnkSetEasyMultiLightRange(n,a,b) door_light_range(dwP,(n),(a),(b))
#define njCnkSetEasyMultiLightSwitch(n,on) door_light_switch(dwP,(n),(on))
/* Shared signed-int admission at original DoorProc1/3/7 arithmetic sites,
 * without a second procedural preflight state machine. */
_Static_assert(sizeof(int)==sizeof(int32_t), "DoorProc1 signed scalar width");
static int door_motion_add_admit(_door_wrk *work, int value, int delta) {
    const int64_t result=(int64_t)value+delta;
    if(result<INT32_MIN || result>INT32_MAX) {
        work->arithmetic_failed=1;return 0;
    }
    return 1;
}
static int door_motion_decrement_admit(_door_wrk *work, int value) {
    if(value==INT32_MIN) {work->arithmetic_failed=1;return 0;}
    return 1;
}
static int door_motion_sign_admit(_door_wrk *work, int value, int sign) {
    if(value==INT32_MIN && sign==-1) {work->arithmetic_failed=1;return 0;}
    return 1;
}
/* ViewProc2 keeps its original atan2f/scaling expression. Admit the result
 * before any float-to-int conversion, including malformed/nonfinite inputs. */
static int door_view_angle_admit(_door_wrk *work,float value) {
    if(!isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f) {
        work->arithmetic_failed=1;return 0;
    }
    return 1;
}
static void PuruProc1(_door_wrk *);
static const struct { void (*procP)(_door_wrk *); } PuruProcTbl[2] = {
    {0},{PuruProc1}
};
static void ViewProc2(_door_wrk *);
static void ViewProc3(_door_wrk *);
static void ViewProc1(_door_wrk *);
static void ViewProc5(_door_wrk *);
static void ViewProc4(_door_wrk *);
static void ViewProc6(_door_wrk *);
static void ViewProc7(_door_wrk *);
static const struct { void (*procP)(_door_wrk *); } ViewProcTbl[8] = {
    {0},{ViewProc1},{ViewProc2},{ViewProc3},{ViewProc4},{ViewProc5},{ViewProc6},{ViewProc7}
};
enum { DMO_SPD_1 = 0 };
/* Door-specific draw capture. Original source calls carry this local sink;
 * only accepted fixed-quad requests reach the existing renderer later. */
static void door_fade_blending(DoorFadeCapture *capture,int target,int mode) {
    if(capture->failed)return;
    if(capture->blending_calls==0 && target==0 && mode==8)capture->draw.blend_source=8;
    else if(capture->blending_calls==1 && target==1 && mode==6)capture->draw.blend_destination=6;
    else {capture->failed=1;return;}
    ++capture->blending_calls;
}
static void door_fade_polygon(DoorFadeCapture *capture,const NJS_POINT2COL *p,
    int count,float priority,unsigned attribute) {
    if(capture->failed)return;
    if(!p || !p->p || !p->col || p->tex || p->num!=4 || count!=4 ||
       capture->blending_calls!=2 || capture->draw.requested) {capture->failed=1;return;}
    capture->draw.requested=1;capture->draw.vertex_count=4;
    capture->draw.priority=priority;capture->draw.attribute=attribute;
    for(unsigned i=0;i<4;++i) {
        capture->draw.points[i][0]=p->p[i].x;capture->draw.points[i][1]=p->p[i].y;
        capture->draw.colors[i]=p->col[i].color;
    }
}
#define njColorBlendingMode(target,mode) door_fade_blending(capture,(target),(mode))
#define njDrawPolygon2D(p,n,pri,attr) door_fade_polygon(capture,(p),(n),(pri),(attr))
static const int PruSndTbl[1] = {10};
/* At most one immediate + five authored timing masks + one closing request.
 * Every actual source call appends to this one ordered, call-local batch. */
static void door_sound_capture(_door_wrk *work,uint32_t value,uint8_t command) {
    if(work->audio_failed)return;
    if(work->audio_count>=7u) {work->audio_failed=1;return;}
    work->audio_requests[work->audio_count++]=(RecvxDoorSoundRequest){value,command};
}
#define CallDoorSe(list) door_sound_capture(dwP,(uint32_t)(list),0)
#define SendSoundCommand(command) door_sound_capture(dwP,(uint32_t)(command),1)
/* Request capture belongs to the staged owner, never a second device call. */
static _Thread_local unsigned sound_requests, vibration_requests;
static void CallSystemSe(int unused, int number) { (void)unused; (void)number; ++sound_requests; }
static void StartVibrationEx(int port, int number) { (void)port; (void)number; ++vibration_requests; }
/* Private explicit-matrix backend for the complete source VectorMove only.
 * ps2_NaMatrix Y/X update xyz; no shared stack or general w-lane contract.
 * The selected sine-table entries use the existing PS2 angle-index service. */
static void njUnitMatrix(NJS_MATRIX *matrix) {
    static const NJS_MATRIX unit={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    memcpy(*matrix,unit,sizeof(unit));
}
static void njRotateY(NJS_MATRIX *matrix, int angle) {
    float sine,cosine;
    (void)recvx_player_sincos(angle,&sine,&cosine);
    const float negative_sine=0.0f-sine;
    for(unsigned i=0;i<3;++i) {
        const float a=(*matrix)[i],b=(*matrix)[8+i];
        (*matrix)[i]=a*cosine+b*negative_sine;
        (*matrix)[8+i]=a*sine+b*cosine;
    }
}
static void njRotateX(NJS_MATRIX *matrix, int angle) {
    float sine,cosine;
    (void)recvx_player_sincos(angle,&sine,&cosine);
    const float negative_sine=0.0f-sine;
    for(unsigned i=0;i<3;++i) {
        const float a=(*matrix)[4+i],b=(*matrix)[8+i];
        (*matrix)[4+i]=a*cosine+b*sine;
        (*matrix)[8+i]=a*negative_sine+b*cosine;
    }
}
static void njTranslate(NJS_MATRIX *matrix, float x, float y, float z) {
    for(unsigned i=0;i<3;++i) {
        float value=(*matrix)[i]*x;
        value+=(*matrix)[4+i]*y;
        value+=(*matrix)[8+i]*z;
        (*matrix)[12+i]=value+(*matrix)[12+i];
    }
}
static float njSin(int angle) { return sinf((float)(uint16_t)angle*0.00009587379924f); }
static float njCos(int angle) {
    float sine,cosine;
    (void)recvx_player_sincos(angle,&sine,&cosine);
    return cosine;
}
/* Both production door paths call the same complete source comparators.
 * Every procedure adapter admits the authored compare domain [-2,2]. */
#define CompareFloat recvx_door_compare_float
#define CompareSint32 recvx_door_compare_sint32
'''
adapter = r'''
int recvx_door_fade_draw_prepare(uint32_t color,float rate,RecvxDoorFadeDraw *output) {
    if(!output || !isfinite(rate) || rate<0 || rate>1.03125f)return -1;
    DoorFadeCapture capture={0};
    ryExcuteFade(&capture,-0.8f,color,rate);
    if(capture.failed)return -1;
    *output=capture.draw;return 0;
}
/* Fresh MPAC scalar initialization. The original read/init owner zeroes work
 * and sets point-light rate1 before this bhSetDoor suffix executes. */
int recvx_door_procedures_init(unsigned type,int32_t partition,unsigned initial_view,
    uint32_t attributes,unsigned object_count,RecvxDoorProcedures *state) {
    if(!state || type>=255u || partition<0 || initial_view>7u ||
       object_count<2u || object_count>256u)return -1;
    _door_wrk w={0};memcpy(&w.dmo_atr,&attributes,sizeof(attributes));
    /* Original dmo_typ is plain char. The sole nonnegative table key is 1;
     * either source signedness gives the same match for admitted type0..254. */
    w.dmo_typ=(int)type;w.prti_no=partition;
    w.dor_mdl.obj_num=object_count;
    const DoorSetupProfile profile={(int)initial_view};
    source_bhSetDoor_state(&w,&profile);
    if(w.clip_failed || w.clip_calls!=1)return -1;
    if((w.status&0x20000000u) &&
       (w.pru_prcP!=PuruProcTbl[1].procP || w.ppP!=&DkiPru))return -1;
    RecvxDoorProcedures next={0};next.status=w.status;next.clip=w.clip;
    memcpy(next.sound_timing.flags,w.BgmSet,sizeof(w.BgmSet));
    for(unsigned axis=0;axis<3;++axis)next.modulation.point_rate[axis]=1.0f;
    *state=next;return 0;
}
void recvx_door_sound_timing_init(RecvxDoorSoundTiming *timing) {
    if(!timing)return;
    _door_wrk w={0};SetSoundTiming(&w);
    memcpy(timing->flags,w.BgmSet,sizeof(w.BgmSet));
}
/* Isolated skip reads the same original closing control without committing
 * flags, timing masks or device requests to the production owner. */
int recvx_door_sound_close_select(uint32_t status,uint32_t *list) {
    if(!list)return -2;
    _door_wrk w={0};w.status=status;
    source_bhControlDoor_closing(&w);
    if(w.audio_failed || w.audio_count>1u ||
       (w.audio_count && w.audio_requests[0].command))return -2;
    *list=w.audio_count?w.audio_requests[0].value:0;return 0;
}
int recvx_door_sound_deliver(uint32_t entry_status,uint32_t *status,
    RecvxDoorSoundTiming *timing,RecvxDoorSoundSink sink,void *context) {
    if(!status || !timing)return -2;
    /* Admit authored masks or consumed zero; sentinel bounds the original
     * loop and at most five commands fit between immediate and closing cues. */
    _door_wrk w={0};SetSoundTiming(&w);
    for(unsigned i=0;i<10;++i)
        if(timing->flags[i]!=0 && timing->flags[i]!=w.BgmSet[i])return -2;
    if(timing->flags[10]!=-1)return -2;
    memcpy(w.BgmSet,timing->flags,sizeof(w.BgmSet));
    w.status=*status;
    if(!(entry_status&0x40u))source_bhControlDoor_immediate(&w);
    /* Source draw lies between immediate and timing. Existing native caller
     * presents the fallible staged frame first; device order parity stays open. */
    ControlSoundTiming(&w);
    source_bhControlDoor_closing(&w);
    if(w.audio_failed)return -2;
    if(w.audio_count) {
        if(!sink)return -1;
        const int result=sink(context,w.audio_requests,w.audio_count);
        if(result)return result;
    }
    *status=w.status;
    memcpy(timing->flags,w.BgmSet,sizeof(w.BgmSet));return 0;
}

/* Complete source DoorProc1 on the same accepted angular state. The local
 * five-node projection covers original active/paired leaf and knob pointers;
 * actual room counts/flags remain the resource caller's admission owner. */
int recvx_door_motion_tick(const int32_t params[20], RecvxDoorMotion *state) {
    if(!params || !state || state->mode<0 || state->mode>7)return -1;
    for(unsigned i=0;i<20;++i)if(params[i]==INT32_MIN)return -1;
    if(params[4]<-2 || params[4]>2 || params[10]<-2 || params[10]>2 ||
       params[15]<-2 || params[15]>2)return -1;
    DOORPROC1_WORK p;
    _Static_assert(sizeof(p)==80, "DoorProc1 scalar layout");
    memcpy(&p,params,sizeof(p));
    NJS_CNK_OBJECT nodes[5]={0};
    for(unsigned i=0;i<5;++i)memcpy(nodes[i].ang,state->angles[i],sizeof(nodes[i].ang));
    _door_wrk w={0};w.status=state->status;w.dpP=&p;w.objP=nodes;
    w.dor_mode=state->mode;w.dor_reg=state->wait;w.dor_snd=state->sound_wait;
    w.dor_snd_exd=state->extra_sound_wait;w.dor_ang_speed=state->speed;
    DoorProc1(&w);
    if(w.arithmetic_failed)return -1;
    state->status=w.status;state->mode=w.dor_mode;state->wait=w.dor_reg;
    state->sound_wait=w.dor_snd;state->extra_sound_wait=w.dor_snd_exd;state->speed=w.dor_ang_speed;
    for(unsigned i=0;i<5;++i)memcpy(state->angles[i],nodes[i].ang,sizeof(nodes[i].ang));
    return 0;
}
/* Complete original DoorProc2; model pointers are resource-local indices.
 * Only the accepted owner persists; local source prefixes are not published
 * when a reached arithmetic/domain check rejects this native transaction. */
int recvx_door_motion2_tick(const int32_t params[20],RecvxDoorMotion *state,unsigned count) {
    if(!params || !state || count!=RECVX_DOOR_MOTION_NODES ||
       state->mode<0 || state->mode>3 || !isfinite(state->slide_speed))return -1;
    DOORPROC2_WORK p;
    _Static_assert(sizeof(p)==28, "DoorProc2 scalar layout");
    memcpy(&p,params,sizeof(p));
    if(!isfinite(p.speed) || !isfinite(p.decel) || !isfinite(p.goal))return -1;
    /* Original initialization postincrements the final rod cursor once beyond
     * the model span; one unused scratch object keeps that cursor in bounds. */
    NJS_CNK_OBJECT nodes[RECVX_DOOR_MOTION_NODES+1]={0};
    for(unsigned i=0;i<count;++i) {
        if(state->model_source[i]>=count)return -1;
        nodes[i].model=state->model_source[i];nodes[i].evalflags=state->eval_flags[i];
        memcpy(nodes[i].pos,state->positions[i],sizeof(nodes[i].pos));
        memcpy(nodes[i].ang,state->angles[i],sizeof(nodes[i].ang));
        for(unsigned axis=0;axis<3;++axis)if(!isfinite(nodes[i].pos[axis]))return -1;
    }
    _door_wrk w={0};w.status=state->status;w.dpP=&p;w.objP=nodes;
    w.dor_mode=state->mode;w.dor_reg=state->wait;
    w.dor_yaw=state->slide_yaw;w.dor_pitch=state->slide_pitch;
    w.dor_speed=state->slide_speed;w.dor_flt=state->linkage_radius;
    DoorProc2(&w);
    if(w.arithmetic_failed || !isfinite(w.dor_speed) ||
       !isfinite(w.dor_flt) || w.dor_flt==0.0f)return -1;
    for(unsigned i=0;i<count;++i)for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(nodes[i].pos[axis]))return -1;
    state->status=w.status;state->mode=w.dor_mode;state->wait=w.dor_reg;
    state->slide_yaw=w.dor_yaw;state->slide_pitch=w.dor_pitch;
    state->slide_speed=w.dor_speed;state->linkage_radius=w.dor_flt;
    for(unsigned i=0;i<count;++i) {
        state->model_source[i]=nodes[i].model;
        memcpy(state->positions[i],nodes[i].pos,sizeof(nodes[i].pos));
        memcpy(state->angles[i],nodes[i].ang,sizeof(nodes[i].ang));
    }
    return 0;
}
/* The persistent owner remains RecvxDoorFade in the accepted door frame.
 * Original writes run on a call-local projection; no second state machine. */
int recvx_door_fade_tick(const RecvxDoorFadeParams *p, RecvxDoorFade *state) {
    if(!p || !state || state->mode<0 || state->mode>6 ||
       p->compare0<-2 || p->compare0>2 || p->compare1<-2 || p->compare1>2 ||
       !isfinite(p->rate0) || !isfinite(p->speed0) || !isfinite(p->goal0) ||
       !isfinite(p->rate1) || !isfinite(p->speed1) || !isfinite(p->goal1) ||
       !isfinite(state->rate))return -1;
    /* Only modes 0/1/3/5 decrement a wait on this invocation. Fallthrough
     * from mode0 uses wait0; other wait assignments stop before decrement. */
    if((state->mode==0 && p->wait0==INT32_MIN) ||
       ((state->mode==1 || state->mode==3 || state->mode==5) &&
        state->wait==INT32_MIN))return -1;
    FADEPROC_WORK params;
    params.wait0=p->wait0;params.color0=p->color0;
    params.rate0=p->rate0;params.speed0=p->speed0;params.goal0=p->goal0;
    params.cmp0=p->compare0;params.wait1=p->wait1;params.color1=p->color1;
    params.rate1=p->rate1;params.speed1=p->speed1;params.goal1=p->goal1;
    params.cmp1=p->compare1;params.wait2=p->wait2;
    _door_wrk w={0};w.fpP=&params;w.status=state->status;
    w.fde_col=state->color;w.fde_mode=state->mode;
    w.fde_reg=state->wait;w.fde_rate=state->rate;
    FadeProc1(&w);
    if(!isfinite(w.fde_rate))return -1;
    state->status=w.status;state->color=w.fde_col;
    state->mode=w.fde_mode;state->wait=w.fde_reg;state->rate=w.fde_rate;
    return 0;
}
/* The chain is contiguous exactly as &prmP[1] expects; it never aliases disk
 * bytes. Original View6's mutable total_time lives in the accepted work. */
typedef struct {
    VIEWPROC4_WORK v4;
    VIEWPROC6_WORK v6;
    union { VIEWPROC3_WORK v3; VIEWPROC1_WORK v7; } tail;
} Chain;
typedef struct { VIEWPROC4_WORK v4; VIEWPROC3_WORK v3; } DirectChain;
_Static_assert(offsetof(DirectChain,v3)==56, "direct View4 to View3 stride");
typedef struct { VIEWPROC4_WORK v4; VIEWPROC5_WORK v5; VIEWPROC1_WORK v1; } GateChain;
typedef struct { VIEWPROC4_WORK v4; VIEWPROC5_WORK v5, next; VIEWPROC1_WORK v1; } RepeatGateChain;
_Static_assert(offsetof(RepeatGateChain,next)==148 && offsetof(RepeatGateChain,v1)==240, "repeated View5 stride");
typedef struct { VIEWPROC4_WORK v4; VIEWPROC6_WORK v6; VIEWPROC5_WORK v5; VIEWPROC1_WORK v1; } PassageChain;
_Static_assert(offsetof(PassageChain,v6)==56 && offsetof(PassageChain,v5)==144 && offsetof(PassageChain,v1)==236, "passage chain stride");
_Static_assert(sizeof(VIEWPROC1_WORK)==80 && sizeof(VIEWPROC5_WORK)==92, "gate scalar layouts");
_Static_assert(offsetof(GateChain,v5)==56 && offsetof(GateChain,v1)==148, "gate chain stride");
static void map_view1(const RecvxDoorViewParams *p, VIEWPROC1_WORK *v) {
    /* Both are explicit scalar records, asserted here rather than disk overlays. */
    _Static_assert(sizeof(*p)==sizeof(*v), "View1 projection size");
    _Static_assert(offsetof(RecvxDoorViewParams,yaw)==offsetof(VIEWPROC1_WORK,vew0_yaw), "View1 projection offset");
    memcpy(v,p,sizeof(*v));
}
_Static_assert(sizeof(VIEWPROC4_WORK)==56 && sizeof(VIEWPROC6_WORK)==88 && sizeof(VIEWPROC3_WORK)==148, "source scalar layouts");
_Static_assert(offsetof(Chain,v6)==56 && offsetof(Chain,tail)==144, "source chain stride");
static void map_chain(const RecvxDoorParameters *p, Chain *c) {
    memset(c,0,sizeof(*c));
#define POINT(dst,src) memcpy(&(dst),(src),12)
#define ANG(dst,src) memcpy((dst),(src),12)
    POINT(c->v4.pos_low,p->view4.pos_low); POINT(c->v4.pos_high,p->view4.pos_high);
    ANG(c->v4.ang_low,p->view4.ang_low); ANG(c->v4.ang_high,p->view4.ang_high);
    c->v4.wait=p->view4.wait; c->v4.chg_vew=p->view4.change_view;
    POINT(c->v6.dst_pos_low,p->view6.dst_pos_low); POINT(c->v6.dst_pos_high,p->view6.dst_pos_high);
    ANG(c->v6.dst_ang_low,p->view6.dst_ang_low); ANG(c->v6.dst_ang_high,p->view6.dst_ang_high);
    c->v6.wait_pos=p->view6.wait_pos;c->v6.wait_ang=p->view6.wait_ang;
    POINT(c->v6.pos_rte,p->view6.pos_rate);POINT(c->v6.ang_rte,p->view6.ang_rate);
    c->v6.total_time=p->view6.total_time;c->v6.chg_vew=p->view6.change_view;
    if(p->view6.change_view==7) {
        map_view1(&p->view,&c->tail.v7);
        return;
    }
    VIEWPROC3_WORK *v3=&c->tail.v3;
    POINT(v3->pos_low,p->view3.pos_low);POINT(v3->pos_high,p->view3.pos_high);
    ANG(v3->ang_low,p->view3.ang_low);ANG(v3->ang_high,p->view3.ang_high);
    ANG(v3->dst_ang_low,p->view3.dst_ang_low);ANG(v3->dst_ang_high,p->view3.dst_ang_high);
    v3->ang_rte_low=p->view3.ang_rate_low;v3->ang_rte_high=p->view3.ang_rate_high;
    v3->yaw_low=p->view3.yaw_low;v3->pitch_low=p->view3.pitch_low;
    v3->speed_low=p->view3.speed_low;v3->accel_low=p->view3.accel_low;
    v3->speed_dx_low=p->view3.speed_dx_low;v3->accel_dx_low=p->view3.accel_dx_low;v3->loop_wait_low=p->view3.loop_wait_low;
    v3->yaw_high=p->view3.yaw_high;v3->pitch_high=p->view3.pitch_high;
    v3->speed_high=p->view3.speed_high;v3->accel_high=p->view3.accel_high;
    v3->speed_dx_high=p->view3.speed_dx_high;v3->accel_dx_high=p->view3.accel_dx_high;v3->loop_wait_high=p->view3.loop_wait_high;
    v3->pos_wait=p->view3.pos_wait;v3->ang_wait=p->view3.ang_wait;v3->slope_ax=p->view3.slope_ax;
}
static void map_owner(const RecvxDoorParameters *p, const RecvxDoorStaircaseState *s, Chain *c, _door_wrk *w) {
    memset(w,0,sizeof(*w));
    w->status=s->status&~0x80000000u;w->dmo_atr=(int)p->attributes;w->fde_rate=s->fade_rate;
    w->vew_mode=s->view_mode;w->vew_reg=s->wait;w->vew_tmp=s->wait_ang;
    POINT(w->vew_pos,s->position);POINT(w->vew_bak,s->backup);ANG(w->vew_ang,s->angles);
    w->vew_speed=s->speed;w->vew_yaw=s->yaw;w->vew_pitch=s->pitch;w->vew_ang_speed=s->angle_speed;
    w->vew_adj_pos=s->adjust_position;w->vew_adj_ang=s->adjust_angle;
    w->vew_adj_pos_add=s->adjust_position_add;w->vew_adj_ang_add=s->adjust_angle_add;
    const unsigned phase=p->view_number==3?2u:s->phase;
    w->vpP=phase==0?(void*)&c->v4:phase==1?(void*)&c->v6:(void*)&c->tail;
    w->vew_prcP=ViewProcTbl[phase==0?4:phase==1?6:p->view6.change_view==7?7:3].procP;
    if((s->phase==1 && s->view_mode) || (s->phase==2 && p->view6.change_view==7))
        c->v6.total_time=s->total_time;
}
static void publish_owner(const Chain *c, const _door_wrk *w, RecvxDoorStaircaseState *s) {
    s->status=w->status|0x80000000u;s->fade_rate=w->fde_rate;
    s->phase=w->vpP==(const void*)&c->v4?0u:w->vpP==(const void*)&c->v6?1u:2u;
    s->view_mode=w->vew_mode;s->wait=w->vew_reg;s->wait_ang=w->vew_tmp;s->total_time=c->v6.total_time;
    POINT(s->position,&w->vew_pos);POINT(s->backup,&w->vew_bak);ANG(s->angles,w->vew_ang);
    s->speed=w->vew_speed;s->yaw=w->vew_yaw;s->pitch=w->vew_pitch;s->angle_speed=w->vew_ang_speed;
    s->adjust_position=w->vew_adj_pos;s->adjust_angle=w->vew_adj_ang;
    s->adjust_position_add=w->vew_adj_pos_add;s->adjust_angle_add=w->vew_adj_ang_add;
}
int recvx_door_staircase_tick(const RecvxDoorParameters *p, RecvxDoorStaircaseState *state) {
    const int repeat=p && p->view_chain_count==4 && p->view5.change_view==5 &&
        p->view5_next.change_view==1;
    const int gate=p && p->view_number==4 && p->light_number==1 &&
        p->view4.change_view==5 && p->puru_number<=1 &&
        ((p->view_chain_count==3 && p->view5.change_view==1 && !p->puru_number) || repeat);
    const int passage=p && p->view_number==4 && p->view_chain_count==4 &&
        p->view4.change_view==6 && p->view6.change_view==5 && p->view5.change_view==1 &&
        p->light_number==1 && (p->door_number==1 || p->door_number==7) && p->puru_number<=1;
    const int to_view7=p && p->view_number==4 && p->view_chain_count==3 &&
        p->view4.change_view==6 && p->view6.change_view==7 &&
        p->light_number==1 && p->puru_number==1 && (p->door_number==1 || p->door_number==3);
    const int direct=p && p->view_number==4 && p->view_chain_count==2 &&
        p->view4.change_view==3 && p->door_number==5 && p->light_number==1 && !p->puru_number;
    const int ladder=p && p->view_number==3 && p->view_chain_count==1 &&
        p->light_number==1 && !p->door_number && p->puru_number<=1;
    if(!p || !state ||
        !(gate || passage || to_view7 || direct || ladder || ((p->view_number==4 && p->view_chain_count==3 && p->view4.change_view==6 && p->view6.change_view==3) ||
          (p->view_number==3 && p->view_chain_count==1)) && p->light_number==2) ||
        p->puru_number>1 ||
        ((gate || passage) && (p->view5.compare0<-2 || p->view5.compare0>2 ||
          p->view5.compare1<-2 || p->view5.compare1>2)) ||
        ((gate || passage || to_view7) && (p->view.compare_z<-2 || p->view.compare_z>2 ||
          p->view.compare_yaw<-2 || p->view.compare_yaw>2)) ||
        (repeat && (p->view5_next.compare0<-2 || p->view5_next.compare0>2 ||
          p->view5_next.compare1<-2 || p->view5_next.compare1>2)) ||
        (direct && state->phase==1) ||
        state->phase>((passage || repeat)?3u:2u) || state->view_mode<0 ||
        state->view_mode>(((gate && state->phase==(repeat?3u:2u)) ||
          (passage && state->phase==3) || (to_view7 && state->phase==2))?3:2) ||
        (!gate && !direct && p->view_number==4 && (p->view6.total_time<=p->view6.wait_pos || p->view6.total_time<=p->view6.wait_ang)) ||
        (p->puru_number && p->puru.sound_number!=0)) return -1;
    Chain c;map_chain(p,&c);
    _door_wrk w;map_owner(p,state,&c,&w);
    DirectChain direct_chain;
    if(direct) {
        direct_chain.v4=c.v4;direct_chain.v3=c.tail.v3;
        w.vpP=state->phase==0?(void*)&direct_chain.v4:(void*)&direct_chain.v3;
        w.vew_prcP=ViewProcTbl[state->phase==0?4:3].procP;
    }
    GateChain g;
    if(gate) {
        g.v4=c.v4;
        _Static_assert(sizeof(p->view5)==sizeof(g.v5), "View5 projection size");
        memcpy(&g.v5,&p->view5,sizeof(g.v5));map_view1(&p->view,&g.v1);
        w.vpP=state->phase==0?(void*)&g.v4:state->phase==1?(void*)&g.v5:(void*)&g.v1;
        w.vew_prcP=ViewProcTbl[state->phase==0?4:state->phase==1?5:1].procP;
    }
    PassageChain passage_chain;
    if(passage) {
        passage_chain.v4=c.v4;passage_chain.v6=c.v6;
        if(state->phase>1)passage_chain.v6.total_time=state->total_time;
        memcpy(&passage_chain.v5,&p->view5,sizeof(passage_chain.v5));map_view1(&p->view,&passage_chain.v1);
        w.vpP=state->phase==0?(void*)&passage_chain.v4:state->phase==1?(void*)&passage_chain.v6:
            state->phase==2?(void*)&passage_chain.v5:(void*)&passage_chain.v1;
        w.vew_prcP=ViewProcTbl[state->phase==0?4:state->phase==1?6:state->phase==2?5:1].procP;
    }
    RepeatGateChain repeated;
    if(gate && repeat) {
        repeated.v4=c.v4;
        memcpy(&repeated.v5,&p->view5,sizeof(repeated.v5));
        memcpy(&repeated.next,&p->view5_next,sizeof(repeated.next));
        map_view1(&p->view,&repeated.v1);
        w.vpP=state->phase==0?(void*)&repeated.v4:state->phase==1?(void*)&repeated.v5:
            state->phase==2?(void*)&repeated.next:(void*)&repeated.v1;
        w.vew_prcP=ViewProcTbl[state->phase==0?4:state->phase==3?1:5].procP;
    }
    w.vew_prcP(&w);
    if(w.arithmetic_failed)return -1;
    RecvxDoorStaircaseState s=*state;publish_owner(&c,&w,&s);
    if(direct)s.phase=w.vpP==(void*)&direct_chain.v4?0u:2u;
    if(gate)s.phase=w.vpP==(void*)&g.v4?0u:w.vpP==(void*)&g.v5?1u:2u;
    if(gate && repeat)s.phase=w.vpP==(void*)&repeated.v4?0u:
        w.vpP==(void*)&repeated.v5?1u:w.vpP==(void*)&repeated.next?2u:3u;
    if(passage) {
        s.phase=w.vpP==(void*)&passage_chain.v4?0u:w.vpP==(void*)&passage_chain.v6?1u:
            w.vpP==(void*)&passage_chain.v5?2u:3u;
        s.total_time=passage_chain.v6.total_time;
    }
    for(unsigned i=0;i<3;++i)if(!isfinite(s.position[i]) || !isfinite(s.backup[i]))return -1;
    if(!isfinite(s.speed) || !isfinite(s.fade_rate) || !isfinite(s.adjust_position) || !isfinite(s.adjust_angle))return -1;
    *state=s;return 0;
}
/* Leaf bridge: the original control loop owns all scheduling and gating. */
static int door_control_light_tick(const RecvxDoorParameters *p,
    const float view_position[3],RecvxDoorProcedures *state) {
    if((p->light_number!=1 && p->light_number!=2) ||
       p->light_profile_count!=p->light_number || state->light.mode<0 ||
       state->light.mode>1 || (state->light.enabled_mask&~7u))return -1;
            LIGHTPROC_WORK profiles[2]={0};
            for(unsigned profile=0;profile<p->light_profile_count;++profile) {
                const RecvxDoorLightProfile *src=&p->light_profiles[profile];
                LIGHTPROC_WORK *dst=&profiles[profile];
                if(src->light_count>3u)return -1;
                dst->amb_r=src->ambient[0];dst->amb_g=src->ambient[1];dst->amb_b=src->ambient[2];
                dst->lgt_num=(int)src->light_count;
                for(unsigned i=0;i<src->light_count;++i) {
                    LGT_WRK *l=&dst->lgt_dat[i];l->lgt_mod=src->lights[i].mode;
                    l->col_r=src->lights[i].color[0];l->col_g=src->lights[i].color[1];l->col_b=src->lights[i].color[2];
                    memcpy(&l->pos,src->lights[i].position,sizeof(l->pos));
                    l->n_rang=src->lights[i].near_range;l->f_rang=src->lights[i].far_range;
                }
            }
            _door_wrk w={0};w.status=state->status;w.lpP=profiles;
            w.lgt_mode=state->light.mode;w.light=state->light;
            memcpy(&w.vew_pos,view_position,sizeof(w.vew_pos));
            memcpy(&w.lgt_pnt_rte,state->modulation.point_rate,sizeof(w.lgt_pnt_rte));
            memcpy(&w.lgt_amb_off,state->modulation.ambient_offset,sizeof(w.lgt_amb_off));
            if(p->light_number==1)LightProc1(&w);else LightProc2(&w);
            if(w.light_failed)return -1;
            w.light.mode=w.lgt_mode;
            for(unsigned axis=0;axis<3;++axis)if(!isfinite(w.light.ambient[axis]))return -1;
            for(unsigned i=0;i<3;++i)if(w.light.enabled_mask&(1u<<i)) {
                for(unsigned axis=0;axis<3;++axis)
                    if(!isfinite(w.light.points[i].position[axis]) ||
                       !isfinite(w.light.points[i].color[axis]))return -1;
                if(!isfinite(w.light.points[i].near_squared) || !isfinite(w.light.points[i].far_squared) ||
                   w.light.points[i].near_squared<0 || w.light.points[i].far_squared<0)return -1;
            }
            state->light=w.light;return 0;
}
static int door_control_puru_tick(const RecvxDoorParameters *p,RecvxDoorProcedures *state) {
    const int doki=!!(state->status&0x20000000u);
    if(state->modulation.puru_mode>2 || (!doki &&
       (p->puru_number!=1 || p->puru.sound_number!=0)))return -1;
    PURUPROC_WORK pp={p->puru.wait_time,p->puru.loop_time,p->puru.sound_number,p->puru.vibration_number,p->puru.vibration_wait};
    _door_wrk w={0};w.ppP=doki?&DkiPru:&pp;
    w.pru_mode=(int)state->modulation.puru_mode;
    w.pru_reg=state->modulation.puru_reg;w.pru_tim=state->modulation.puru_tim;
    sound_requests=vibration_requests=0;PuruProc1(&w);
    if(w.arithmetic_failed)return -1;
    state->modulation.puru_mode=(uint32_t)w.pru_mode;
    state->modulation.puru_reg=w.pru_reg;state->modulation.puru_tim=w.pru_tim;
    state->modulation.sound_requests=sound_requests;
    state->modulation.vibration_requests=vibration_requests;
    return 0;
}
int recvx_door_motion3_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count) {
    if(!params || !state || count<3u || count>5u || state->mode<0 || state->mode>5 ||
       state->wait==INT32_MIN || state->sound_wait==INT32_MIN)return -1;
    const unsigned active=(state->status&0x2000u)?3u:1u;
    if(active+1u>=count || ((state->status&0x1000u) && count<5u))return -1;
    DOORPROC3_WORK p;
    _Static_assert(sizeof(p)==64,"DoorProc3 scalar layout");memcpy(&p,params,sizeof(p));
    if(p.nob_cmp<-2 || p.nob_cmp>2 || p.dor0_cmp<-2 || p.dor0_cmp>2 ||
       (p.type!=0 && p.type!=1) || !isfinite(p.dor0_speed) || !isfinite(p.dor0_accel) ||
       !isfinite(p.dor0_goal) || !isfinite(state->slide_speed))return -1;
    NJS_CNK_OBJECT nodes[5];memset(nodes,0,sizeof(nodes));
    for(unsigned i=0;i<count;++i) {
        memcpy(nodes[i].ang,state->angles[i],12);memcpy(nodes[i].pos,state->positions[i],12);
        for(unsigned j=0;j<3;++j)if(!isfinite(nodes[i].pos[j]))return -1;
    }
    _door_wrk w={0};w.status=state->status;w.dpP=&p;w.objP=nodes;
    w.dor_mode=state->mode;w.dor_reg=state->wait;w.dor_snd=state->sound_wait;
    w.dor_ang_speed=state->speed;w.dor_speed=state->slide_speed;
    w.dor_yaw=state->slide_yaw;w.dor_pitch=state->slide_pitch;
    DoorProc3(&w);
    if(w.arithmetic_failed)return -1;
    state->status=w.status;state->mode=w.dor_mode;state->wait=w.dor_reg;
    state->sound_wait=w.dor_snd;state->speed=w.dor_ang_speed;state->slide_speed=w.dor_speed;
    state->slide_yaw=w.dor_yaw;state->slide_pitch=w.dor_pitch;
    for(unsigned i=0;i<count;++i){memcpy(state->angles[i],nodes[i].ang,12);memcpy(state->positions[i],nodes[i].pos,12);}
    return 0;
}
int recvx_door_motion5_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count) {
    if(!params || !state || count!=3u || state->mode<0 || state->mode>5)return -1;
    DOORPROC5_WORK p;
    _Static_assert(sizeof(p)==52,"DoorProc5 scalar layout");memcpy(&p,params,sizeof(p));
    if(p.dor0_cmp<-2 || p.dor0_cmp>2 || p.dor1_cmp<-2 || p.dor1_cmp>2)return -1;
    NJS_CNK_OBJECT nodes[3]={0};
    for(unsigned i=0;i<count;++i)memcpy(nodes[i].ang,state->angles[i],12);
    _door_wrk w={0};w.status=state->status;w.dpP=&p;w.objP=nodes;
    w.dor_mode=state->mode;w.dor_reg=state->wait;w.dor_snd=state->sound_wait;
    w.dor_ang_speed=state->speed;
    DoorProc5(&w);
    if(w.arithmetic_failed)return -1;
    state->status=w.status;state->mode=w.dor_mode;state->wait=w.dor_reg;
    state->sound_wait=w.dor_snd;state->speed=w.dor_ang_speed;
    for(unsigned i=0;i<count;++i)memcpy(state->angles[i],nodes[i].ang,12);
    return 0;
}
int recvx_door_motion7_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count) {
    if(!params || !state || count<4u || count>5u || state->mode<0 || state->mode>7)return -1;
    const unsigned active=(state->status&0x2000u)?3u:1u;
    const unsigned other=active==1u?3u:1u;
    const unsigned knob=(state->status&0x400u)?2u:1u;
    if(active+knob>=count || ((state->status&0x1000u) && other+knob>=count))return -1;
    DOORPROC7_WORK p;
    _Static_assert(sizeof(p)==80, "DoorProc7 scalar layout");memcpy(&p,params,sizeof(p));
    if(p.nob_cmp<-2 || p.nob_cmp>2 || p.dor0_cmp<-2 || p.dor0_cmp>2 ||
       p.dor1_cmp<-2 || p.dor1_cmp>2)return -1;
    NJS_CNK_OBJECT nodes[5];
    for(unsigned i=0;i<5;++i)memcpy(nodes[i].ang,state->angles[i],12);
    _door_wrk w={0};w.status=state->status;w.dpP=&p;w.objP=nodes;
    w.dor_mode=state->mode;w.dor_reg=state->wait;w.dor_snd=state->sound_wait;
    w.dor_snd_exd=state->extra_sound_wait;w.dor_ang_speed=state->speed;
    DoorProc7(&w);
    if(w.arithmetic_failed)return -1;
    state->status=w.status;state->mode=w.dor_mode;state->wait=w.dor_reg;
    state->sound_wait=w.dor_snd;state->extra_sound_wait=w.dor_snd_exd;state->speed=w.dor_ang_speed;
    for(unsigned i=0;i<5;++i)memcpy(state->angles[i],nodes[i].ang,12);
    return 0;
}
int recvx_door_view_tick(const RecvxDoorViewParams *p, RecvxDoorView *state) {
    if(!p || !state || state->mode<0 || state->mode>3 ||
       p->compare_z<-2 || p->compare_z>2 || p->compare_yaw<-2 || p->compare_yaw>2 ||
       !isfinite(p->speed) || !isfinite(p->acceleration) || !isfinite(p->goal_z) || !isfinite(state->speed))return -1;
    for(unsigned i=0;i<3;++i)if(!isfinite(p->push[i]) || !isfinite(p->pull[i]) || !isfinite(state->position[i]))return -1;
    VIEWPROC1_WORK v;map_view1(p,&v);_door_wrk w={0};
    w.status=state->status;w.vew_mode=state->mode;w.vew_reg=state->wait;
    w.vew_yaw=state->yaw;w.vew_pitch=state->pitch;w.vew_speed=state->speed;
    POINT(w.vew_pos,state->position);ANG(w.vew_ang,state->angles);w.vpP=&v;
    ViewProc1(&w);
    if(w.arithmetic_failed || !isfinite(w.vew_pos.x) || !isfinite(w.vew_pos.y) ||
       !isfinite(w.vew_pos.z) || !isfinite(w.vew_speed))return -1;
    state->status=w.status;state->mode=w.vew_mode;state->wait=w.vew_reg;
    state->yaw=w.vew_yaw;state->pitch=w.vew_pitch;state->speed=w.vew_speed;
    POINT(state->position,&w.vew_pos);ANG(state->angles,w.vew_ang);return 0;
}
/* ViewProc2 owns the same accepted camera scalar work as ViewProc1. PMB
 * fields are copied explicitly; the source high-profile pointer alias is
 * replaced by a call-local selected scalar record inside the adopted body. */
int recvx_door_view2_tick(const RecvxDoorView2Params *p,RecvxDoorView *state) {
    if(!p || !state || state->mode<0 || state->mode>2 ||
       !isfinite(p->speed_low) || !isfinite(p->accel_low) ||
       !isfinite(p->speed_high) || !isfinite(p->accel_high) || !isfinite(state->speed))return -1;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(p->pos_low[i]) || !isfinite(p->tgt_low[i]) ||
           !isfinite(p->pos_high[i]) || !isfinite(p->tgt_high[i]) ||
           !isfinite(state->position[i]))return -1;
    VIEWPROC2_WORK v={0};
    _Static_assert(sizeof(v)==0x5c && offsetof(VIEWPROC2_WORK,pos_high)==0x2c &&
        offsetof(VIEWPROC2_WORK,wait)==0x58,"ViewProc2 source scalar fields");
    POINT(v.pos_low,p->pos_low);POINT(v.tgt_low,p->tgt_low);
    POINT(v.pos_high,p->pos_high);POINT(v.tgt_high,p->tgt_high);
    v.roll_low=p->roll_low;v.yaw_low=p->yaw_low;v.pitch_low=p->pitch_low;
    v.speed_low=p->speed_low;v.accel_low=p->accel_low;
    v.roll_high=p->roll_high;v.yaw_high=p->yaw_high;v.pitxh_high=p->pitch_high;
    v.speed_high=p->speed_high;v.accel_high=p->accel_high;v.wait=p->wait;
    _door_wrk w={0};w.status=state->status;w.vew_mode=state->mode;w.vew_reg=state->wait;
    w.vew_yaw=state->yaw;w.vew_pitch=state->pitch;w.vew_speed=state->speed;
    POINT(w.vew_pos,state->position);ANG(w.vew_ang,state->angles);w.vpP=&v;
    ViewProc2(&w);
    if(w.arithmetic_failed || !isfinite(w.vew_pos.x) || !isfinite(w.vew_pos.y) ||
       !isfinite(w.vew_pos.z) || !isfinite(w.vew_speed))return -1;
    state->status=w.status;state->mode=w.vew_mode;state->wait=w.vew_reg;
    state->yaw=w.vew_yaw;state->pitch=w.vew_pitch;state->speed=w.vew_speed;
    POINT(state->position,&w.vew_pos);ANG(state->angles,w.vew_ang);return 0;
}
static int door_motion4_tick(const int32_t params[20], RecvxDoorMotion *motion,
    RecvxDoorView *view, unsigned count)
{
    if(count!=5u || motion->mode<0 || motion->mode>3)return -1;
    DOORPROC4_WORK p;
    _Static_assert(sizeof(p)==48,"DoorProc4 scalar layout");
    memcpy(&p,params,sizeof(p));
    if(p.cmp<-2 || p.cmp>2 || !isfinite(p.pos_y_low) || !isfinite(p.pos_y_high) ||
       !isfinite(p.speed) || !isfinite(p.accel) || !isfinite(p.goal) ||
       !isfinite(motion->slide_speed) || !isfinite(view->speed))return -1;
    NJS_CNK_OBJECT nodes[5]={0};
    memcpy(nodes[2].pos,motion->positions[2],sizeof(nodes[2].pos));
    nodes[3].evalflags=motion->eval_flags[3];
    _door_wrk w={0};
    w.dpP=&p;w.objP=nodes;w.status=motion->status;
    w.dor_mode=motion->mode;w.dor_reg=motion->wait;w.dor_snd=motion->sound_wait;
    w.dor_yaw=motion->slide_yaw;w.dor_pitch=motion->slide_pitch;w.dor_speed=motion->slide_speed;
    w.vew_speed=view->speed;
    DoorProc4(&w);
    if(w.arithmetic_failed || !isfinite(w.vew_speed))return -1;
    for(unsigned axis=0;axis<3u;++axis)
        if(!isfinite(nodes[2].pos[axis]))return -1;
    motion->status=w.status;motion->mode=w.dor_mode;motion->wait=w.dor_reg;
    motion->sound_wait=w.dor_snd;motion->slide_yaw=w.dor_yaw;
    motion->slide_pitch=w.dor_pitch;motion->slide_speed=w.dor_speed;
    memcpy(motion->positions[2],nodes[2].pos,sizeof(nodes[2].pos));
    motion->eval_flags[3]=nodes[3].evalflags;
    view->speed=w.vew_speed; /* Original writes the view's next speed. */
    return 0;
}
static int door_motion6_tick(RecvxDoorMotion *state,unsigned count) {
    if(!state || count!=4 || state->mode<0 || state->mode>1)return -1;
    NJS_CNK_OBJECT nodes[4]={0};
    for(unsigned i=0;i<4;++i)nodes[i].evalflags=state->eval_flags[i];
    _door_wrk w={0};w.status=state->status;w.dor_mode=state->mode;w.objP=nodes;
    DoorProc6(&w);
    state->mode=w.dor_mode;
    for(unsigned i=0;i<4;++i)state->eval_flags[i]=nodes[i].evalflags;
    return 0;
}
/* Bridges adapt the admitted leaf records only. The source loop below is
 * the sole owner of completion/freeze/live-flag checks and dispatch order. */
static void door_control_fade(_door_wrk *w) {
    RecvxDoorProcedures *s=w->control_state;s->fade.status=w->status;
    if(recvx_door_fade_tick(&w->control_params->fade,&s->fade)) {w->control_failed=1;return;}
    w->status=s->fade.status;
}
static void door_control_view(_door_wrk *w) {
    RecvxDoorProcedures *s=w->control_state;
    const RecvxDoorParameters *p=w->control_params;
    if(p->view_number==1) {
        s->view.status=w->status;
        if(recvx_door_view_tick(&p->view,&s->view)) {w->control_failed=1;return;}
        w->status=s->view.status;
    } else if(p->view_number==2) {
        s->view.status=w->status;
        if(recvx_door_view2_tick(&p->view2,&s->view)) {w->control_failed=1;return;}
        w->status=s->view.status;
    } else {
        s->staircase.status=w->status|(s->staircase.status&0x80000000u);
        s->staircase.fade_rate=s->fade.rate;
        if(recvx_door_staircase_tick(p,&s->staircase)) {w->control_failed=1;return;}
        w->status=s->staircase.status&~0x80000000u;
        s->fade.rate=s->staircase.fade_rate;
        if(p->light_number==1) {
            memcpy(s->view.position,s->staircase.position,sizeof(s->view.position));
            memcpy(s->view.angles,s->staircase.angles,sizeof(s->view.angles));
        }
    }
}
static void door_control_motion(_door_wrk *w) {
    RecvxDoorProcedures *s=w->control_state;
    const RecvxDoorParameters *p=w->control_params;
    /* Staircase has no admitted model-motion projection. A real non-null
     * procedure is required here rather than silently omitting its writes. */
    if(p->light_number!=1) {w->control_failed=1;return;}
    if(p->door_number==6) {
        if(p->view_number!=2 || p->puru_number || w->control_object_count!=4) {
            w->control_failed=1;return;
        }
        s->door.status=w->status;
        if(door_motion6_tick(&s->door,w->control_object_count))w->control_failed=1;
        return;
    }
    if((p->door_number==2 && w->control_object_count!=RECVX_DOOR_MOTION_NODES) ||
       (p->door_number==1 && w->control_object_count!=3 && w->control_object_count!=5) ||
       (p->door_number==3 && (w->control_object_count<3 || w->control_object_count>5)) ||
       (p->door_number==5 && w->control_object_count!=3) ||
       (p->door_number==7 && (w->control_object_count<4 || w->control_object_count>5)) ||
       (w->control_object_count<5 && (w->status&0x3000u))) {w->control_failed=1;return;}
    s->door.status=w->status;
    int result;
    if(p->door_number==1)result=recvx_door_motion_tick(p->door,&s->door);
    else if(p->door_number==2)result=recvx_door_motion2_tick(p->door,&s->door,w->control_object_count);
    else if(p->door_number==3)result=recvx_door_motion3_tick(p->door,&s->door,w->control_object_count);
    else if(p->door_number==4 && p->view_number==1 && !p->puru_number)
        result=door_motion4_tick(p->door,&s->door,&s->view,w->control_object_count);
    else if(p->door_number==5)result=recvx_door_motion5_tick(p->door,&s->door,w->control_object_count);
    else if(p->door_number==7)result=recvx_door_motion7_tick(p->door,&s->door,w->control_object_count);
    else {w->control_failed=1;return;}
    if(result) {w->control_failed=1;return;}
    w->status=s->door.status;
}
static void door_control_light(_door_wrk *w) {
    RecvxDoorProcedures *s=w->control_state;s->status=w->status;
    memcpy(s->modulation.point_rate,&w->lgt_pnt_rte,sizeof(w->lgt_pnt_rte));
    memcpy(s->modulation.ambient_offset,&w->lgt_amb_off,sizeof(w->lgt_amb_off));
    const float *position=w->control_params->light_number==2?s->staircase.position:s->view.position;
    if(door_control_light_tick(w->control_params,position,s))w->control_failed=1;
}
static void door_control_puru(_door_wrk *w) {
    RecvxDoorProcedures *s=w->control_state;s->status=w->status;
    if(door_control_puru_tick(w->control_params,s))w->control_failed=1;
}
int recvx_door_control_pass(const RecvxDoorParameters *p,unsigned object_count,
    RecvxDoorProcedures *state) {
    if(!p || !state || object_count<2 || object_count>256 || state->time<0)return -1;
    /* Retain the active-pass scalar admission from the retired prefix. */
    if(!(state->status&0xc0u) && (state->modulation.mode<0 ||
       state->modulation.mode>1 || state->modulation.puru_mode>2))return -1;
    RecvxDoorProcedures next=*state;
    if(!(next.status&0xc0u) && !next.time && !next.modulation.mode)
        for(unsigned axis=0;axis<3;++axis)next.modulation.point_rate[axis]=1.0f;
    next.modulation.sound_requests=next.modulation.vibration_requests=0;
    _door_wrk w={0};w.status=next.status;w.time=next.time;w.spd_mde=DMO_SPD_1;
    w.dki_mode=next.modulation.mode;
    memcpy(&w.lgt_pnt_rte,next.modulation.point_rate,sizeof(w.lgt_pnt_rte));
    memcpy(&w.lgt_amb_off,next.modulation.ambient_offset,sizeof(w.lgt_amb_off));
    w.control_params=p;w.control_state=&next;w.control_object_count=object_count;
    w.fde_prcP=door_control_fade;
    w.vew_prcP=p->view_number?door_control_view:NULL;
    w.dor_prcP=p->door_number?door_control_motion:NULL;
    w.lgt_prcP=p->light_number?door_control_light:NULL;
    w.pru_prcP=((next.status&0x20000000u) || p->puru_number)?door_control_puru:NULL;
    source_bhControlDoor_pass(&w);
    if(w.control_failed)return -1;
    next.status=w.status;next.time=w.time;next.modulation.mode=w.dki_mode;
    memcpy(next.modulation.point_rate,&w.lgt_pnt_rte,sizeof(w.lgt_pnt_rte));
    memcpy(next.modulation.ambient_offset,&w.lgt_amb_off,sizeof(w.lgt_amb_off));
    next.fade.status=next.view.status=next.door.status=next.status;
    /* This is the existing native frame transaction boundary; the original
     * function itself is not claimed to roll back partial writes on failure. */
    *state=next;return 0;
}
'''
out = WORKSPACE / "source/build/generated/door_staircase_source.c"
out.parent.mkdir(parents=True, exist_ok=True)
notice = "/* AshfordFamily/recvx-decomp pin " + PIN + "\n" + (UP / "LICENSE").read_text(encoding="utf-8") + "\n*/\n"
adapted=[]
evidence=[]
for n in names + ("bhSetDoor", "bhControlDoor"):
    old=setup_body if n == "bhSetDoor" else control_body if n == "bhControlDoor" else door_body(n)
    new=old.replace("rteP->x = 0.5 + njSin(ang);", "rteP->x = (float)(0.5 + njSin(ang));").replace("int flp_d, flp_n; // flp_d needs use", "int flp_n;")
    if n == "ryExcuteFade":
        # Preserve all authored control and 32-bit unsigned products. ARGB is
        # explicitly unsigned: right shift high bits are masked away in source.
        # Local scratch prevents shared draw globals in staged/isolated calls.
        for before,after in (
            ("static void ryExcuteFade(float pri, int col, float rate)",
             "static void ryExcuteFade(DoorFadeCapture *capture, float pri, uint32_t col, float rate)"),
            ("int pal;", "uint32_t pal;"),
            ("static NJS_POINT2 pnt_dat[4]", "NJS_POINT2 pnt_dat[4]"),
            ("static NJS_COLOR col_buf[4]", "NJS_COLOR col_buf[4]"),
            ("static NJS_POINT2COL p2c", "NJS_POINT2COL p2c"),
            ("        0, 0, 640.0f, 0, 640.0f, 480.0f, 0, 480.0f",
             "        {0,0}, {640.0f,0}, {640.0f,480.0f}, {0,480.0f}"),
        ):
            if new.count(before)!=1:raise ValueError("fade draw source drift: "+before)
            new=new.replace(before,after,1)
    if n == "bhControlDoor":
        before="                    DokiProcLgt(dwP);"
        after="""                    if (dwP->dki_mode<0 || dwP->dki_mode>1 || dwP->time>INT32_MAX/1024) {
                        dwP->control_failed=1;return;
                    }
                    DokiProcLgt(dwP);"""
        if new.count(before)!=1:raise ValueError("control Doki call drift")
        new=new.replace(before,after,1)
        for field in ("fde_prcP","vew_prcP","dor_prcP","lgt_prcP","pru_prcP"):
            before="                    dwP->"+field+"(dwP);"
            if new.count(before)!=1:raise ValueError("control callback drift: "+field)
            new=new.replace(before,before+"\n                    if (dwP->control_failed) return;",1)
        before="                dwP->time++;"
        if new.count(before)!=1:raise ValueError("control time drift")
        new=new.replace(before,"                if (dwP->time==INT32_MAX) {dwP->control_failed=1;return;}\n"+before,1)
    if n == "SetSoundTiming":
        # Preserve pinned const array values/order without discarding const.
        before="int* sfP, *bsP;"
        if new.count(before)!=1:raise ValueError("SetSoundTiming const source drift")
        new=new.replace(before,"const int* sfP; int* bsP;",1)
    if n == "ControlSoundTiming":
        before="sts = dwP->status;"
        if new.count(before)!=1:raise ValueError("ControlSoundTiming status source drift")
        new=new.replace(before,"memcpy(&sts, &dwP->status, sizeof(sts));",1)
    if n == "PuruProc1":
        before="PURUPROC_WORK* ppP;"
        if new.count(before)!=1:raise ValueError("PuruProc1 const source drift")
        new=new.replace(before,"const PURUPROC_WORK* ppP;",1)
    if n == "PuruProc1":
        decrements=list(re.finditer(r"^([ \t]*)(dwP->pru_(?:reg|tim))--;", new, re.M))
        if len(decrements)!=3:raise ValueError("PuruProc1 decrement source drift")
        for match in reversed(decrements):
            indent,target=match.groups()
            guard=indent+"if (!door_motion_decrement_admit(dwP, "+target+")) return;\n"
            new=new[:match.start()]+guard+new[match.start():]
    if n in ("LightProc1","LightProc2"):
        before="LightSubAmb(dwP, (NJS_POINT3*)&lpP->amb_r, &dwP->lgt_amb_off);"
        after="{ NJS_POINT3 ambient={lpP->amb_r,lpP->amb_g,lpP->amb_b}; LightSubAmb(dwP, &ambient, &dwP->lgt_amb_off); }"
        if new.count(before)!=1:raise ValueError(n+" ambient alias source drift")
        new=new.replace(before,after,1)
    if n in ("ViewProc1", "ViewProc7"):
        if n == "ViewProc7":
            if new.count("VIEWPROC7_WORK* vpP;") != 1:raise ValueError("ViewProc7 parameter type drift")
            new=new.replace("VIEWPROC7_WORK* vpP;", "VIEWPROC1_WORK* vpP;")
        yaw="            dwP->vew_yaw = vpP->vew0_yaw * flp;"
        if new.count(yaw)!=1:raise ValueError(n+" yaw source drift")
        new=new.replace(yaw, "            if (!door_motion_sign_admit(dwP, vpP->vew0_yaw, flp)) return;\n"+yaw)
        if n == "ViewProc1":
            for before, guard in (
                ("        if (dwP->vew_reg-- <= 0)",
                 "        if (!door_motion_decrement_admit(dwP, dwP->vew_reg)) return;\n"),
                ("            if (CompareSint32(dwP->vew_yaw, vpP->vew0_cmp_dy * flp, vpP->vew0_goal_dy * flp) != 0)",
                 "            if (!door_motion_sign_admit(dwP, vpP->vew0_goal_dy, flp)) return;\n"),
                ("                dwP->vew_yaw += vpP->vew0_speed_dy * flp;",
                 "                if (!door_motion_sign_admit(dwP, vpP->vew0_speed_dy, flp) ||\n"
                 "                    !door_motion_add_admit(dwP, dwP->vew_yaw, vpP->vew0_speed_dy * flp)) return;\n"),
            ):
                if new.count(before)!=1:raise ValueError("ViewProc1 arithmetic source drift")
                new=new.replace(before,guard+before,1)
    if n == "ViewProc2":
        # Source aliases a high subrecord through a larger type. Preserve the
        # authored selection/wait/order using explicit local scalar copies.
        for before,after in (
            ("VIEWPROC2_WORK* vpP, *prmP;", "VIEWPROC2_WORK* vpP, *prmP;\n    VIEWPROC2_WORK selected_high = {0};"),
            ("vpP = (VIEWPROC2_WORK*)&prmP->pos_high;",
             "selected_high.pos_low = prmP->pos_high;\n"
             "        selected_high.tgt_low = prmP->tgt_high;\n"
             "        selected_high.roll_low = prmP->roll_high;\n"
             "        selected_high.yaw_low = prmP->yaw_high;\n"
             "        selected_high.pitch_low = prmP->pitxh_high;\n"
             "        selected_high.speed_low = prmP->speed_high;\n"
             "        selected_high.accel_low = prmP->accel_high;\n"
             "        vpP = &selected_high;"),
            ("        if (dwP->vew_reg-- <= 0)",
             "        if (!door_motion_decrement_admit(dwP, dwP->vew_reg)) return;\n"
             "        if (dwP->vew_reg-- <= 0)"),
            ("    y = vct.y;",
             "    if (!isfinite(vct.x) || !isfinite(vct.y) || !isfinite(vct.z) ||\n"
             "        !isfinite((vct.x * vct.x) + (vct.z * vct.z))) {\n"
             "        dwP->arithmetic_failed=1;return;\n"
             "    }\n    y = vct.y;"),
        ):
            if new.count(before)!=1:raise ValueError("ViewProc2 source drift: "+before)
            new=new.replace(before,after,1)
        for axis,label in ((0,"pitch"),(1,"yaw")):
            match=re.search(r"    dwP->vew_ang\["+str(axis)+r"\] = \(int\)\(([^;]+)\);",new)
            if not match:raise ValueError("ViewProc2 angle source drift")
            expr=match[1]
            replacement=("    const float "+label+"_angle = "+expr+";\n"
                "    if (!door_view_angle_admit(dwP, "+label+"_angle)) return;\n"
                "    dwP->vew_ang["+str(axis)+"] = (int)"+label+"_angle;")
            new=new[:match.start()]+replacement+new[match.end():]
    if n == "ViewProc3":
        # Preserve compound assignment's float sum then integer truncation,
        # making its conversion and reached signed arithmetic explicit.
        for axis in range(3):
            before=f"        dwP->vew_ang[{axis}] += vpP->ang_rte_low * (vpP->dst_ang_low[{axis}] - dwP->vew_ang[{axis}]);"
            after=(f"        if ((int64_t)vpP->dst_ang_low[{axis}] - dwP->vew_ang[{axis}] < INT32_MIN ||\n"
                f"            (int64_t)vpP->dst_ang_low[{axis}] - dwP->vew_ang[{axis}] > INT32_MAX) {{dwP->arithmetic_failed=1;return;}}\n"
                f"        const float angle{axis} = (float)dwP->vew_ang[{axis}] + vpP->ang_rte_low * (vpP->dst_ang_low[{axis}] - dwP->vew_ang[{axis}]);\n"
                f"        if (!door_view_angle_admit(dwP,angle{axis})) return;\n"
                f"        dwP->vew_ang[{axis}] = (int)angle{axis};")
            if new.count(before)!=1:raise ValueError("ViewProc3 float conversion drift")
            new=new.replace(before,after,1)
        additions=list(re.finditer(r"^([ \t]*)(dwP->vew_ang_speed|dwP->vew_pitch) \+= ([^;\n]+);",new,re.M))
        if len(additions)!=2:raise ValueError("ViewProc3 signed addition drift")
        for match in reversed(additions):
            indent,target,delta=match.groups()
            new=new[:match.start()]+indent+"if (!door_motion_add_admit(dwP, "+target+", "+delta+")) return;\n"+new[match.start():]
    if n in ("ViewProc3","ViewProc4"):
        decrements=list(re.finditer(r"^([ \t]*)(?:if \()?((?:dwP->vew_reg|dwP->vew_tmp))--",new,re.M))
        if len(decrements)!=(3 if n=="ViewProc3" else 1):raise ValueError(n+" decrement drift")
        for match in reversed(decrements):
            indent,target=match.groups()
            new=new[:match.start()]+indent+"if (!door_motion_decrement_admit(dwP, "+target+")) return;\n"+new[match.start():]
    if n == "DoorProc2":
        for before,after in (
            ("NJS_CNK_OBJECT* basP, *objP;", "NJS_CNK_OBJECT* modelP, *objP;"),
            ("basP = objP = &dwP->objP[3];", "modelP = objP = &dwP->objP[3];"),
            ("objP->model = basP->model;", "objP->model = modelP->model;"),
            ("        dwP->dor_flt = basP->pos[0] / njSin(basP[6].ang[2]);",
             "        if (njSin(basP[6].ang[2])==0.0f) { dwP->arithmetic_failed=1;return; }\n"
             "        dwP->dor_flt = basP->pos[0] / njSin(basP[6].ang[2]);"),
            ("        if (dwP->dor_reg-- <= 0)",
             "        if (!door_motion_decrement_admit(dwP, dwP->dor_reg)) return;\n"
             "        if (dwP->dor_reg-- <= 0)"),
            ("    for (j = 0; j < 7; j++, basP++)",
             "    if (!isfinite(dwP->dor_speed) || !isfinite(dwP->dor_flt) || dwP->dor_flt==0.0f) {\n"
             "        dwP->arithmetic_failed=1;return;\n    }\n"
             "    for (j = 0; j < 7; j++, basP++)"),
            ("        VectorMove((NJS_POINT3*)basP->pos, dwP->dor_yaw, dwP->dor_pitch, dwP->dor_speed);",
             "        { NJS_POINT3 position; memcpy(&position,basP->pos,sizeof(position));\n"
             "          VectorMove(&position, dwP->dor_yaw, dwP->dor_pitch, dwP->dor_speed);\n"
             "          memcpy(basP->pos,&position,sizeof(position)); }"),
            ("        ang_z = (int)(10430.381f * asinf(basP->pos[0] / dwP->dor_flt));",
             "        const float ratio = basP->pos[0] / dwP->dor_flt;\n"
             "        if (!isfinite(ratio) || ratio < -1.0f || ratio > 1.0f) {\n"
             "            dwP->arithmetic_failed=1;return;\n        }\n"
             "        const float angle_z = 10430.381f * asinf(ratio);\n"
             "        if (!door_view_angle_admit(dwP,angle_z)) return;\n"
             "        ang_z = (int)angle_z;"),
        ):
            if new.count(before)!=1:raise ValueError("DoorProc2 source drift: "+before)
            new=new.replace(before,after,1)
    if n == "VectorMove":
        # door.c uses lcmat only here. Each call initializes all sixteen lanes;
        # keep scratch local and copy the two twelve-byte point views legally.
        for before, after in (
            ("{\n    njUnitMatrix(lcmat);", "{\n    NJS_MATRIX lcmat[1];\n    njUnitMatrix(lcmat);"),
            ("*(NJS_POINT3*)&lcmat[0][12] = *posP;", "memcpy(&lcmat[0][12], posP, sizeof(*posP));"),
            ("*posP = *(NJS_POINT3*)&lcmat[0][12];", "memcpy(posP, &lcmat[0][12], sizeof(*posP));"),
        ):
            if new.count(before) != 1: raise ValueError("Door VectorMove source drift")
            new = new.replace(before, after, 1)
    if n == "DoorProc4":
        for before, after in (
            ("DOORPROC4_WORK* dpP, *prmP;", "DOORPROC4_WORK* prmP;\n    float position_y; int yaw, pitch;"),
            ("dpP = prmP = dwP->dpP;", "prmP = dwP->dpP;"),
            ("dpP = (DOORPROC4_WORK*)&prmP->pos_y_high;",
             "position_y = prmP->pos_y_high; yaw = prmP->yaw_high; pitch = prmP->pitch_high;"),
            ("switch (dwP->dor_mode)", "else\n    {\n        position_y = prmP->pos_y_low; yaw = prmP->yaw_low; pitch = prmP->pitch_low;\n    }\n    \n    switch (dwP->dor_mode)"),
            ("dpP->yaw_low", "yaw"), ("dpP->pitch_low", "pitch"), ("dpP->pos_y_low", "position_y"),
            ("VectorMove((NJS_POINT3*)&objP[2].pos, dwP->dor_yaw, dwP->dor_pitch, dwP->dor_speed);",
             "NJS_POINT3 position;\n            memcpy(&position, objP[2].pos, sizeof(position));\n"
             "            VectorMove(&position, dwP->dor_yaw, dwP->dor_pitch, dwP->dor_speed);\n"
             "            memcpy(objP[2].pos, &position, sizeof(position));"),
        ):
            if new.count(before)!=1:raise ValueError("DoorProc4 source drift: "+before)
            new=new.replace(before,after,1)
        decrements=list(re.finditer(r"^([ \t]*)if \(dwP->dor_reg--",new,re.M))
        if len(decrements)!=2:raise ValueError("DoorProc4 decrement source drift")
        for match in reversed(decrements):
            indent=match[1]
            guard=indent+"if (!door_motion_decrement_admit(dwP, dwP->dor_reg)) return;\n"
            new=new[:match.start()]+guard+new[match.start():]
    if n == "DoorProc5":
        additions=list(re.finditer(r"^([ \t]*)(objP\[1\]\.ang\[0\]|dwP->dor_ang_speed) \+= ([^;\n]+);",new,re.M))
        if len(additions)!=6:raise ValueError("DoorProc5 addition source drift")
        for match in reversed(additions):
            indent,target,delta=match.groups()
            guard=indent+"if (!door_motion_add_admit(dwP, "+target+", "+delta+")) return;\n"
            new=new[:match.start()]+guard+new[match.start():]
        decrements=list(re.finditer(r"^([ \t]*)if \((dwP->dor_(?:reg|snd))--",new,re.M))
        if len(decrements)!=3:raise ValueError("DoorProc5 decrement source drift")
        for match in reversed(decrements):
            indent,target=match.groups()
            guard=indent+"if (!door_motion_decrement_admit(dwP, "+target+")) return;\n"
            new=new[:match.start()]+guard+new[match.start():]
    if n in ("DoorProc1", "DoorProc3", "DoorProc7"):
        # Adjacent source adapters did not protect signed arithmetic. Check
        # sign products only on reached paths, preserving accepted +1 * MIN.
        if n != "DoorProc1":
            products = list(re.finditer(r"^([ \t]*)([^\n]*dpP->[^\n]* \* flp_[nd][^\n]*)$", new, re.M))
            expected = 5 if n == "DoorProc3" else 13
            if len(products) != expected: raise ValueError(n + " signed product source drift")
            for match in reversed(products):
                indent, statement = match.groups()
                operands = re.findall(r"(dpP->[A-Za-z0-9_]+) \* (flp_[nd])", statement)
                guard = "".join(indent + "if (!door_motion_sign_admit(dwP, " + value + ", " + sign + ")) return;\n"
                    for value, sign in operands)
                new = new[:match.start()] + guard + new[match.start():]
        # Retain every original statement, adding only guards immediately
        # before signed operations; preserve the prior DoorProc1 facade domain.
        additions = list(re.finditer(r"^([ \t]*)(oaP\[1\]\.ang\[2\]|oaP\[nob\]\.ang\[0\]|oaP->ang\[1\]|dwP->dor_ang_speed) \+= ([^;\n]+);", new, re.M))
        if len(additions) != (2 if n == "DoorProc3" else 8): raise ValueError(n + " signed addition source drift")
        for match in reversed(additions):
            indent, target, delta = match.groups()
            guard = indent + "if (!door_motion_add_admit(dwP, " + target + ", " + delta + ")) return;\n"
            new = new[:match.start()] + guard + new[match.start():]
        decrements = list(re.finditer(r"^([ \t]*)if \((dwP->dor_(?:reg|snd|snd_exd))--", new, re.M))
        if len(decrements) != (4 if n == "DoorProc3" else 6): raise ValueError(n + " signed decrement source drift")
        for match in reversed(decrements):
            indent, target = match.groups()
            guard = indent + "if (!door_motion_decrement_admit(dwP, " + target + ")) return;\n"
            new = new[:match.start()] + guard + new[match.start():]
        mirrors = list(re.finditer(r"^([ \t]*)(obP(?:\[[^]]+\])?\.?(?:->)?ang\[[^]]+\] = -(oaP(?:\[[^]]+\])?\.?(?:->)?ang\[[^]]+\]);)", new, re.M))
        if len(mirrors) != (1 if n == "DoorProc3" else 2): raise ValueError(n + " mirror source drift")
        for match in reversed(mirrors):
            indent, statement, value = match.groups()
            guard = indent + "if (!door_motion_decrement_admit(dwP, " + value + ")) return;\n"
            new = new[:match.start()] + guard + new[match.start():]
    if n in comparators:
        before, after = "static int " + n + "(", "int " + comparators[n] + "("
        if new.count(before) != 1: raise ValueError("Door compare source signature drift")
        new = new.replace(before, after, 1)
        # Original illegal-domain fallthrough stays untouched. All production
        # adapters reject it; do not fabricate a default comparison result.
        adapted.append("#pragma warning(push)\n#pragma warning(disable:4700 4701 4702 4715)\n" + new + "\n#pragma warning(pop)")
    else:
        adapted.append(new)
    spans=[]
    for tag,a,b,c,d in difflib.SequenceMatcher(None,old,new,autojunk=False).get_opcodes():
        if tag!="equal":spans.append(dict(source_start=a,source_end=b,generated_start=c,generated_end=d,source=old[a:b],generated=new[c:d]))
    inverse=new
    for span in reversed(spans):
        a,b=span["generated_start"],span["generated_end"]
        assert inverse[a:b]==span["generated"]
        inverse=inverse[:a]+span["source"]+inverse[b:]
    assert inverse==old
    evidence.append(dict(function=n,complete=True,source_sha256=hashlib.sha256(old.encode()).hexdigest(),generated_sha256=hashlib.sha256(new.encode()).hexdigest(),adaptation_spans=spans,inverse_matches_source=True,caller="bhControlDoor -> accepted MPAC procedure",owner="accepted door motion scalar and same model nodes"))
    if n == "ryExcuteFade":
        evidence[-1].update({"generated_symbol":"ryExcuteFade",
            "caller":"frame_prepare -> recvx_door_fade_draw_prepare, common ordinary/gate/staircase/isolated skip frame",
            "owner":"RecvxDoorFrame.fade_draw, call-local points/colors/capture; no mutable Ninja global or device submission",
            "domain":"existing finite rate [0,1.03125]; original unsigned 32-bit lane product/wrap and alpha-zero no-draw",
            "portability":"explicit capture parameter/uint32 ARGB and pal, local scratch and braced point initialization",
            "device_seam":"source blend8/6 and four colors/points/priority/attribute captured once; existing D3D11 consumer",
            "retirement":"derived request is frame-local; pending/previous/GPU/room/session owner unchanged",
            "remaining":"general polygon/OT/device/global blend side effects, viewport/target alpha and visual parity"})
    if n == "bhControlDoor":
        evidence[-1].update({"complete":False,"generated_symbol":"source_bhControlDoor_pass",
            "source_sha256":hashlib.sha256(control_full.encode()).hexdigest(),
            "extracted_source_sha256":hashlib.sha256(control_body.encode()).hexdigest(),
            "source_slice_sha256":hashlib.sha256(control_slice.encode()).hexdigest(),
            "source_slice_start":control_start,"source_slice_end":control_end,
            "source_fragments":[{key:value for key,value in fragment.items() if key!="generated_body"}
                for fragment in sound_fragments],
            "inverse_scope":"procedural loop and source immediate/closing fragments with explicit scalar facades; not complete bhControlDoor",
            "caller":"frame_prepare/resource_tick -> control pass; Monitor ordered sound deliver; isolated skip closing selector",
            "owner":"one accepted RecvxDoorProcedures transaction; same status/BgmSet; call-local callback/audio capture never escapes",
            "domain":"source DMO_SPD_1=0 only; existing concrete profile/node admission; reached arithmetic guards",
            "failure":"latch immediately after each fallible bridge stops suffix; original writes remain on private native transaction",
            "replaces":"resource Doki/FVD and generated Light/Puru/time scheduling; door_sound_list and skip closing priority",
            "remaining":"draw/matrix/device gaps, return suffix and real audio completion; other speeds, full parity"})
    if n == "bhSetDoor":
        evidence[-1].update({"complete":False,"generated_symbol":"source_bhSetDoor_state",
            "source_sha256":hashlib.sha256(setup_full.encode()).hexdigest(),
            "extracted_source_sha256":hashlib.sha256(setup_body.encode()).hexdigest(),
            "source_suffix_sha256":hashlib.sha256(setup_full[setup_start:].encode()).hexdigest(),
            "source_suffix_start":setup_start,"partial_source_body_unchanged":new==old,
            "source_ranges":[
                {"name":"clip-selection","start":clip_start,"end":clip_end,
                 "sha256":hashlib.sha256(clip_slice.encode()).hexdigest()},
                {"name":"state-sound-suffix","start":setup_start,"end":len(setup_full),
                 "sha256":hashlib.sha256(setup_full[setup_start:].encode()).hexdigest()}],
            "clip_table_sha256":hashlib.sha256(clip_table.encode()).hexdigest(),
            "inverse_scope":"source clip table and ordered clip-selection/state-sound ranges plus explicit scalar facade; not complete bhSetDoor",
            "caller":"Monitor fresh admitted MRY MPAC -> initial decoded PMB view -> pending procedures initialization",
            "owner":"same RecvxDoorProcedures clip/status/sound_timing; call-local projection; no per-frame clip reselection",
            "remaining":"PH/PT raw pointer selection, aspect/backcolor/texture/device and callback table spans, full bhControlDoor and runtime parity"})
    if n in ("SetSoundTiming","ControlSoundTiming"):
        evidence[-1].update({"caller":"bhSetDoor source suffix / accepted-frame ordered sound batch",
            "owner":"RecvxDoorProcedures.sound_timing original eleven masks/sentinel",
            "device_seam":"SendSoundCommand captures only; one fallible whole-batch sink before publication",
            "retirement":"same pending/previous/frame/generation/reset owner as procedures"})
    if n in ("LightProc1","LightProc2","LightSubAmb","LightSubPnt"):
        evidence[-1].update({"caller":"accepted frame -> source_bhControlDoor_pass -> Light callback",
            "owner":"RecvxDoorProcedures.light original lgt_mode and captured Ninja ambient/enabled point values",
            "device_seam":"call-local setters capture values; existing D3D11 presenter consumes one accepted view",
            "source_differences":"case0 ambient only; live status-selected 0x7c profile; persistent enabled slots",
            "retirement":"same pending/previous/frame/restore/GPU/room/session/reset owner as procedures",
            "portability":"explicit ambient triple; owner parameter used by typed capture macro; typed xyz vector-add seam"})
    if n == "ViewProc2":
        evidence[-1].update({"caller":"MRY type39/81 admitted View2/Door6 -> source_bhControlDoor_pass -> View callback; shared initial/return/isolated skip frame",
            "owner":"same RecvxDoorProcedures.view; call-local low/high parameter projection and matrix scratch",
            "domain":"mode0..2; finite scalar inputs/results; reached wait decrement and atan2 result-before-int admission",
            "portability":"explicit high scalar selection replaces oversized source pointer alias; original wait/status/order, movement, acceleration, target subtraction and atan2 expressions retained",
            "retirement":"no retained pointers or allocations; same pending/previous/frame/room/session owner",
            "remaining":"runtime natural-route camera/audio/visual parity; other PMB profile combinations"})
    if n == "ViewProc7":
        evidence[-1].update({"caller":"MRY[101]/[149] case1 View4 -> View6 -> View7 -> ViewProc1",
            "owner":"same RecvxDoorProcedures.staircase camera pose/registers and source-selected terminal mode",
            "portability":"layout-verified shared View1 scalar type and reached yaw sign guard",
            "remaining":"natural-route camera, model and audio acceptance"})
    if n == "DoorProc2":
        evidence[-1].update({"caller":"actual MRY entry112 View1/Door2/Light1; same source control pass and isolated skip",
            "owner":"same accepted 51-node motion/pose/model-index owner; original dor_flt persists as linkage_radius",
            "domain":"seven groups of seven nodes; mode0..3; reached wait decrement, nonzero sine/radius and finite asin domain before conversion",
            "portability":"model pointer assignment projects resource-local geometry index; alias-safe point copy; original compare-before-move/fallthrough and 42 rod writes retained",
            "consumer":"prepared frame model_source index selects geometry with each original node transform",
            "retirement":"same frame/pending/previous/resource generation/skip/GPU/audio/room/session owner",
            "remaining":"runtime initial/return/skip and GPU visual/audio parity; broader profiles"})
    if n == "DoorProc6":
        evidence[-1].update({"caller":"MRY type39/81 View2/Door6 -> same source loop after View; four-node frame and isolated skip",
            "owner":"resource accepted eval_flags -> frame transaction -> call-local NJS_CNK_OBJECT -> frame flags; commit only after device acceptance",
            "domain":"four nodes, mode0..1; no parameter payload, PMB offset may alias Light1",
            "source_body_unchanged":new==old,
            "consumer":"prepared frame evalflag8 hides model only; child traversal and source transforms preserved",
            "retirement":"same resource/pending/previous/restore/skip/GPU/room/session lifetime; no separate flags state machine",
            "remaining":"natural-route initial/return/skip visual verification and full source draw/device contract"})
    if n == "PuruProc1":
        evidence[-1].update({"caller":"source_bhControlDoor_pass -> selected Puru callback only",
            "owner":"same RecvxDoorProcedures.modulation Puru registers, no separate staircase Puru owner",
            "arithmetic_admission":"three reached source decrement guards; failed call-local work not published",
            "migration_delta":"existing adopted body const/reached arithmetic repair, not a new body"})
    if n == "DoorProc1":
        evidence[-1].update({"caller":"PMB admission, ordinary/double door accepted frame, isolated skip continuation",
            "owner":"same accepted RecvxDoorMotion angular/scalar state; call-local five-node and _door_wrk projection",
            "domain":"existing mode[0,7], twenty non-MIN signed params and compare[-2,2]; guards at 8 additions, 6 decrements and paired negation",
            "retirement":"no persistent allocation; existing Monitor pending/resource generation and GPU/audio acceptance before commit",
            "replaces":"native/src/versions/ps2/runtime/door_motion.c::recvx_door_motion_tick handwritten switch and add helper",
            "portability":"all original statements/order retained with checked arithmetic admission before undefined signed operations; failed local projection is not published"})
    if n == "DoorProc4":
        evidence[-1].update({"caller":"MRY[153] type82 both directions and MRY[113] type42 -> View1/Door4/Light1",
            "owner":"door motion mode/counters and node2 position, node3 visibility, shared View1 speed and ordered audio"})
    if n == "DoorProc5":
        evidence[-1].update({"caller":"MRY entry122/type51 View4->View3, frame/resource/control pass and isolated skip",
            "owner":"same accepted RecvxDoorMotion status/mode/wait/sound/speed and model node1 X angle",
            "domain":"three-node authored profile, mode0..5, compare[-2,2], six reached additions and three decrements guarded",
            "source_authored_differences":"fallthrough, compare-before-add, sound timing, unused first angle and terminal status preserved",
            "retirement":"call-local projection; existing resource/frame/GPU/audio/Monitor retirement unchanged",
            "remaining":"user natural-route and visual/audio transition validation; new complete body pending historical dedup"})
    if n in ("DoorProc3", "DoorProc7"):
        evidence[-1].update({"arithmetic_admission":"shared with DoorProc1: reached signed add/decrement/sign/mirror sites guard before writes; failure on local projection is not published",
            "source_authored_differences":"DoorProc3 sliding/paired position and DoorProc7 X-axis knob selection retained",
            "migration_delta":"existing adopted body safety repair, not a new body"})
    if n == "FadeProc1":
        evidence[-1].update({"caller":"PMB admission, ordinary/double door and staircase frame, isolated skip continuation",
            "owner":"same accepted RecvxDoorFade status/color/mode/wait/rate; call-local _door_wrk projection",
            "domain":"existing mode[0,6], compare[-2,2], finite and active-wait decrement admission; finite result before atomic publication",
            "retirement":"no persistent allocation; existing Monitor door frame/resource GPU/audio acceptance and retirement",
            "replaces":"native/src/versions/ps2/runtime/door_motion.c::recvx_door_fade_tick handwritten switch",
            "source_body_unchanged":new==old})
    if n == "VectorMove":
        evidence[-1].update({"caller":"original ViewProc1/ViewProc3 and DoorProc3 active/paired node",
            "owner":"call-local fully initialized matrix; accepted door view/motion position",
            "domain":"existing adapter admission and result-publication checks unchanged",
            "portability":"local scratch and two alias-safe twelve-byte point copies; private explicit-matrix backend",
            "numerics":"existing PS2 table-index sincos service replaces continuous sin/cos helper; no bit-parity claim"})
    if n in comparators:
        evidence[-1].update({"generated_symbol":comparators[n],
            "caller":"accepted door fade/view/motion and original View/Door procedures",
            "owner":"shared stateless comparison of accepted door scalar operands",
            "domain":"adapter rejects cmp_typ outside [-2,2] before writes; source undefined illegal paths unchanged",
            "replacements":[["static int " + n + "(", "int " + comparators[n] + "("]]})
out.write_text(notice + prefix + types + "\n" + dki_puru + "\n" + owner + "\n".join(adapted)
    + "\n" + "\n".join(fragment["generated_body"] for fragment in sound_fragments) + "\n" + adapter, encoding="utf-8", newline="\n")
out.with_suffix(".json").write_text(json.dumps({"source":"door.c", "sha256":hashlib.sha256(text.encode()).hexdigest(),
    "functions":evidence, "bodies":{n:hashlib.sha256(door_body(n).encode()).hexdigest() for n in names},
    "patches":[{"function":"DoorProc3","from":"int flp_d, flp_n; // flp_d needs use","to":"int flp_n;","reason":"remove only the original unused local for MSVC /WX"},{"function":"DokiProcLgt","from":"rteP->x = 0.5 + njSin(ang);","to":"rteP->x = (float)(0.5 + njSin(ang));","reason":"explicit source double-to-float conversion for MSVC /WX"}], "ownership":"source-speed1 control loop over one accepted door frame transaction; original leaf scalars/light capture, host renderer consumes derived views"},indent=2)+"\n",encoding="utf-8")
