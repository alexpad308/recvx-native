"""Reuse pinned Ninja capsule/box bodies at the knife compatibility boundary.

No upstream files are modified. Generated code uses explicit host-only types
and host libm; hardware float equivalence remains unverified.
"""
from project_paths import WORKSPACE
from source_inputs import source_pin
import re
from make_pad_source import ROOT, UP, PIN, source, function

NAMES = (
    "njIsParalellL2L", "njDistanceP2P", "njDistanceP2L", "njDistanceL2L",
    "njCollisionCheckSC", "njCollisionCheckCC", "njCheckPlane4AndLine",
    "njCollisionCheckBC",
)
TYPES = r'''
typedef struct { float x,y,z; } NJS_POINT3;
typedef struct { float px,py,pz,vx,vy,vz; } NJS_LINE;
typedef struct { NJS_POINT3 c1,c2; float r; } NJS_CAPSULE;
typedef struct { NJS_POINT3 c; float r; } NJS_SPHERE;
typedef struct { NJS_POINT3 v[8]; } NJS_BOX;
static float njInvertSqrt(float x) { return 1.0f/sqrtf(x); }
static float njSqrt(float x) { return sqrtf(x); }
'''


def bodies():
    pin = source_pin()
    if pin != PIN:
        raise ValueError("Review knife capsule/box source pin")
    text = source("src/ps2/veronica/prog/ps2_NaColi.c")
    text = re.sub(r"^Float\s+", "float ", text, flags=re.M)
    text = re.sub(r"^(?:Int|Bool)\s+", "int ", text, flags=re.M)
    extracted = [function(text, name) for name in NAMES]
    declarations = "\n".join("static " + body[:body.index("{")].strip() + ";" for body in extracted)
    return declarations + "\n" + "\n".join("static " + body for body in extracted)


def main():
    wrapper = r'''
int recvx_player_knife_box_capsule(const RecvxRoomCollisionRecord *wall,
    float room_height, const float tip[3], const float grip[3], int *overlap) {
    if(!wall || !tip || !grip || !overlap || !isfinite(room_height) || room_height<=0.0f)
        return RECVX_ROOM_BAD_ARGUMENT;
    float extent[3];
    for(unsigned a=0;a<3;++a) {
        if(!isfinite(tip[a]) || !isfinite(grip[a]) || !isfinite(wall->position[a]) ||
           !isfinite(wall->extent[a]))return RECVX_ROOM_BAD_ARGUMENT;
        extent[a]=wall->extent[a];
    }
    if(!(wall->flags&1u) || wall->type==1u){*overlap=0;return RECVX_ROOM_OK;}
    if(wall->type!=0u)return RECVX_ROOM_REQUIRED;
    if(extent[1]==0.0f)extent[1]=room_height;
    for(unsigned a=0;a<3;++a) {
        if(extent[a]<=0.0f)return RECVX_ROOM_REQUIRED;
        if(!isfinite(wall->position[a]+extent[a]))return RECVX_ROOM_BAD_ARGUMENT;
    }
    float dx=tip[0]-grip[0],dy=tip[1]-grip[1],dz=tip[2]-grip[2];
    float length2=dx*dx+dy*dy+dz*dz;
    if(!isfinite(length2) || length2<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    const float x=wall->position[0],y=wall->position[1],z=wall->position[2];
    const float w=extent[0],h=extent[1],d=extent[2];
    NJS_BOX box={{{x,y+h,z+d},{x,y+h,z},{x+w,y+h,z},{x+w,y+h,z+d},
                  {x,y,z+d},{x,y,z},{x+w,y,z},{x+w,y,z+d}}};
    NJS_CAPSULE capsule={{grip[0],grip[1],grip[2]},{tip[0],tip[1],tip[2]},0.01f};
    const int result=njCollisionCheckBC(&box,&capsule);
    *overlap=result;return RECVX_ROOM_OK;
}
'''
    text = '#include "versions/ps2/runtime/player_knife_wall.h"\n#include <math.h>\n' + TYPES + bodies() + wrapper
    (WORKSPACE/"source/build/generated/knife_box_source.c").write_text(text,encoding="utf-8",newline="\n")


if __name__ == "__main__":
    main()
