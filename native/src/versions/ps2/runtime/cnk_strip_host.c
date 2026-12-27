/* Scalar services for pinned CPU CNK transparent-strip control.
 * The generated C retains source control order. These services translate the
 * named EE/VU assembly operations using float arithmetic. Hardware reciprocal,
 * VU arithmetic/rounding and EE FCR state remain explicit portability limits.
 * Packet FTOI4 handles finite inputs with signed32 saturation. */
#include "versions/ps2/runtime/cnk_strip_host.h"
#include <float.h>
#include <math.h>
#include <setjmp.h>
#include <stddef.h>
#include <string.h>

typedef struct { float x,y,z; } NJS_VECTOR;
typedef struct { float x,y,z,w; } NJS_POINT4;
typedef struct VU1_STRIP_BUF {
    float fU,fV,fPad0,fPad1,fIr,fIg,fIb,fA;
    float fVx,fVy,fVz,fFog,fSx,fSy,fIz,fNz;
} VU1_STRIP_BUF;
typedef struct VU1_PRIM_BUF {
    float fS,fT,fQ; uint32_t ulKick;
    float fR,fG,fB,fA,fX,fY,fZ,fF;
} VU1_PRIM_BUF;
_Static_assert(sizeof(VU1_STRIP_BUF)==64 && sizeof(VU1_PRIM_BUF)==48 &&
    offsetof(VU1_STRIP_BUF,fVx)==32 && offsetof(VU1_PRIM_BUF,fR)==16 &&
    offsetof(VU1_PRIM_BUF,fX)==32,"Pinned scalar strip and primitive layout");
typedef struct CnkNode {
    float clip[4], viewfog[4], uv[4], rgba[4], weight[3];
} CnkNode;
typedef struct CnkContext {
    jmp_buf escape;
    const char *reason;
    RecvxCnkStripParameters parameters;
    RecvxCnkStripEmit emit;
    void *emit_context;
    RecvxCnkStripResult *result;
    VU1_STRIP_BUF strips[RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS];
    VU1_PRIM_BUF primitives[RECVX_CNK_PACKET_MAX_CORNERS];
    float history[3][4];
    uint32_t clipflags, volume_plane, active_triangle;
    int vu1_single; /* Textured MSCAL700, direct GIF rather than CPU Ps2AddOT. */
    CnkNode nodes[2][RECVX_CNK_CLIP_MAX_CORNERS];
    RecvxCnkStripPacket packet;
} CnkContext;

__declspec(noreturn) static void cnk_refuse(CnkContext *ctx,const char *reason)
{
    ctx->reason=reason;longjmp(ctx->escape,1);
}
static void cnk_finite(CnkContext *ctx,const float *values,unsigned count,const char *reason)
{
    for(unsigned i=0;i<count;++i)if(!isfinite(values[i]))cnk_refuse(ctx,reason);
}
static inline float cnk_reciprocal_z(float z)
{
    return fabsf(z)<FLT_MIN ? copysignf(FLT_MAX,z) : 1.0f/z;
}
static inline float cnk_projection_product(float a,float b)
{
    const float product=a*b;
    if(isinf(product) && isfinite(a) && isfinite(b))return copysignf(FLT_MAX,product);
    return product;
}
static uint32_t cnk_clip_flags(const float clip[4])
{
    const float w=fabsf(clip[3]);
    return (clip[0]>w?1u:0u)|(clip[0]<-w?2u:0u)|
        (clip[1]>w?4u:0u)|(clip[1]<-w?8u:0u)|
        (clip[2]>w?16u:0u)|(clip[2]<-w?32u:0u);
}
static void cnk_transform_clip(CnkContext *ctx,const float view[3],float clip[4])
{
    const float *m=ctx->parameters.clip_matrix;
    for(unsigned row=0;row<4u;++row)
        clip[row]=((m[row]*view[0]+m[4u+row]*view[1])+m[8u+row]*view[2])+m[12u+row];
    cnk_finite(ctx,clip,4,"cnk.clip-matrix.numeric");
}
static void cnk_init(CnkContext *ctx,unsigned mode)
{
    (void)mode; /* Color has already been derived by the concrete caller. */
    memset(ctx->history,0,sizeof(ctx->history));
    for(unsigned i=0;i<3u;++i)ctx->history[i][3]=1.0f;
    ctx->clipflags=ctx->volume_plane=0;
}
static void cnk_color_history(CnkContext *ctx,const VU1_STRIP_BUF *strip,int all)
{
    memcpy(ctx->history[0],ctx->history[1],sizeof(ctx->history[0]));
    memcpy(ctx->history[1],ctx->history[2],sizeof(ctx->history[1]));
    cnk_transform_clip(ctx,&strip->fVx,ctx->history[2]);
    if(all) {
        const uint32_t a=cnk_clip_flags(ctx->history[0]);
        const uint32_t b=cnk_clip_flags(ctx->history[1]);
        const uint32_t c=cnk_clip_flags(ctx->history[2]);
        /* Each VCLIP shifts the existing 24-bit history, newest flags low.
         * Preserve all six literal FCOR immediates from the pinned VSM. Their
         * upper bits must not be repaired into a three-point plane AND. */
        ctx->clipflags=((ctx->clipflags<<6)|a)&0xffffffu;
        ctx->clipflags=((ctx->clipflags<<6)|b)&0xffffffu;
        ctx->clipflags=((ctx->clipflags<<6)|c)&0xffffffu;
        static const uint32_t masks[6]={0x0df7dfu,0x0efbefu,0x007df7u,
            0x00befbu,0x00df7du,0x00efbeu};
        ctx->volume_plane=1u;
        for(unsigned i=0;i<6u;++i) {
            if((ctx->clipflags|masks[i])==0xffffffu) {
                ctx->volume_plane=0u;break;
            }
        }
    } else ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(ctx->history[2]))&0xffffffu;
}
static void cnk_prepare(CnkContext *ctx,const VU1_STRIP_BUF *strip,VU1_PRIM_BUF *primitive,int all)
{
    cnk_color_history(ctx,strip,all);
    cnk_finite(ctx,&strip->fU,2,"cnk.corner.uv");
    primitive->fS=cnk_projection_product(strip->fU,strip->fIz);
    primitive->fT=cnk_projection_product(strip->fV,strip->fIz);
    primitive->fQ=strip->fIz;primitive->ulKick=0;
    primitive->fX=strip->fSx+ctx->parameters.offset[0];
    primitive->fY=strip->fSy+ctx->parameters.offset[1];
    primitive->fZ=strip->fVz;primitive->fF=strip->fFog;
    cnk_finite(ctx,&primitive->fS,3,"cnk.packet.stq");
    cnk_finite(ctx,&primitive->fX,4,"cnk.packet.xyzf");
}
static void cnk_store_color(CnkContext *ctx,const VU1_STRIP_BUF *strip,VU1_PRIM_BUF *primitive)
{
    cnk_finite(ctx,&strip->fIr,4,"cnk.post-color.numeric");
    memcpy(&primitive->fR,&strip->fIr,4*sizeof(float));
}
/* Single's C color table consumes the same already-derived post-color
 * domain as Double's scalar VU color service. It does not adopt raw lighting. */
static void cnk_single_color(CnkContext *ctx,VU1_STRIP_BUF *strip,VU1_PRIM_BUF *primitive)
{
    cnk_store_color(ctx,strip,primitive);
}
static void (*const cnk_post_color_table[11])(CnkContext *,VU1_STRIP_BUF *,VU1_PRIM_BUF *)={
    cnk_single_color,cnk_single_color,cnk_single_color,cnk_single_color,
    cnk_single_color,cnk_single_color,cnk_single_color,cnk_single_color,
    cnk_single_color,cnk_single_color,cnk_single_color
};
static int cnk_normal_positive(CnkContext *ctx,float value)
{
    cnk_finite(ctx,&value,1,"cnk.single.normal-z");return 0.0f<value;
}
static void cnk_clip_view(CnkContext *ctx,const NJS_POINT4 *point,int all)
{
    const uint32_t previous=ctx->clipflags;
    VU1_STRIP_BUF strip={0};strip.fVx=point->x;strip.fVy=point->y;strip.fVz=point->z;
    cnk_color_history(ctx,&strip,all);
    if(!all) {
        /* VU0_CLIP_VIEW_VOLUME pushes all three history registers, unlike
         * VU0_CALC_COLOR's single newest push. Preserve the shared VI18. */
        ctx->clipflags=((previous<<6)|cnk_clip_flags(ctx->history[0]))&0xffffffu;
        ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(ctx->history[1]))&0xffffffu;
        ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(ctx->history[2]))&0xffffffu;
    }
}
static void cnk_set_nodes(CnkContext *ctx,const VU1_STRIP_BUF *strip,const VU1_PRIM_BUF *primitive)
{
    const ptrdiff_t corner=strip-ctx->strips;
    if(corner<2 || corner>=(ptrdiff_t)RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS)cnk_refuse(ctx,"cnk.scissor.corner-owner");
    ctx->active_triangle=(uint32_t)corner-2u;
    for(unsigned i=0;i<3u;++i) {
        CnkNode *node=&ctx->nodes[0][i];memset(node,0,sizeof(*node));
        memcpy(node->clip,ctx->history[i],sizeof(node->clip));
        memcpy(node->viewfog,&strip[(int)i-2].fVx,sizeof(node->viewfog));
        memcpy(node->uv,&strip[(int)i-2].fU,sizeof(node->uv));
        memcpy(node->rgba,&primitive[(int)i-2].fR,sizeof(node->rgba));
        node->weight[i]=1.0f;
    }
    ctx->nodes[0][3]=ctx->nodes[0][0];
}
/* Assembly _ClipInter translations retain previous->current traversal,
 * previous-inside storage, abs(Q), all four vector interpolations and the
 * original max(view.z,1). A closing copy is stored after every plane. */
static int cnk_clip_inter(CnkContext *ctx,int mask1,int mask2,int axis,float sign,
    int work0,int work1,int count)
{
    const unsigned input=work0==80?0u:1u,output=work1==80?0u:1u;
    if((work0!=80 && work0!=128)||(work1!=80 && work1!=128)||input==output ||
       axis<0 || axis>2 || count<0 || count>=(int)RECVX_CNK_CLIP_MAX_CORNERS)
        cnk_refuse(ctx,"cnk.scissor.work-owner");
    unsigned written=0;
    for(int i=0;i<count;++i) {
        const CnkNode *a=&ctx->nodes[input][i],*b=&ctx->nodes[input][i+1];
        ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(a->clip))&0xffffffu;
        ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(b->clip))&0xffffffu;
        const uint32_t flags=ctx->clipflags;
        const int out_a=(flags&(uint32_t)mask1)!=0,out_b=(flags&(uint32_t)mask2)!=0;
        if(!out_a) {
            if(written>=RECVX_CNK_CLIP_MAX_CORNERS-1u)cnk_refuse(ctx,"cnk.scissor.capacity");
            ctx->nodes[output][written++]=*a;
        }
        if(out_a!=out_b) {
            const float da=a->clip[axis]-a->clip[3]*sign;
            const float db=b->clip[axis]-b->clip[3]*sign;
            const float ratio=fabsf(da/(db-da));
            if(!isfinite(ratio))cnk_refuse(ctx,"cnk.scissor.intersection-numeric");
            if(written>=RECVX_CNK_CLIP_MAX_CORNERS-1u)cnk_refuse(ctx,"cnk.scissor.capacity");
            CnkNode *node=&ctx->nodes[output][written++];
            for(unsigned j=0;j<4u;++j) {
                node->clip[j]=a->clip[j]+(b->clip[j]-a->clip[j])*ratio;
                node->viewfog[j]=a->viewfog[j]+(b->viewfog[j]-a->viewfog[j])*ratio;
                node->uv[j]=a->uv[j]+(b->uv[j]-a->uv[j])*ratio;
                node->rgba[j]=a->rgba[j]+(b->rgba[j]-a->rgba[j])*ratio;
            }
            if(!ctx->vu1_single && node->viewfog[2]<1.0f)node->viewfog[2]=1.0f;
            for(unsigned j=0;j<3u;++j)node->weight[j]=a->weight[j]+(b->weight[j]-a->weight[j])*ratio;
        }
    }
    if(written)ctx->nodes[output][written]=ctx->nodes[output][0];
    return (int)written;
}

static int cnk_key(float value,int ice_texture,uint32_t *key,const char **reason)
{
    /* The per-corner clamp precedes sum/mean. Its float rounding can put
     * the mean slightly above 65534; Ps2AddOT still converts then clamps the
     * bucket. Preserve that reached conversion instead of adding a new gate. */
    if(!key || !isfinite(value) || value<0.0f || (double)value>2147483647.0) {
        if(reason)*reason="cnk.ot.key-domain";return -1;
    }
    /* Explicit round-to-nearest-even adapter for EE cvt.w.s. Do not borrow
     * host FENV or silently assert that the original FCR used this mode. */
    const float low=floorf(value),fraction=value-low;
    uint32_t integer=(uint32_t)low;
    if(fraction>0.5f || (fraction==0.5f && (integer&1u)))++integer;
    integer >>= ice_texture ? 12u : 4u;
    *key = integer > 4095u ? 4095u : integer;
    return 0;
}
int recvx_cnk_packet_key_view_z(float mean_z,int ice_texture,uint32_t *key,const char **reason)
{
    if(!key || !isfinite(mean_z) || fabsf(mean_z)>=2147483648.0f) {
        if(reason)*reason="cnk.ot.view-z-domain";
        return -1;
    }
    /* Ps2AddOT converts to a signed word, then shifts it unsigned. Values
     * rounding to a negative word land in the final bucket. */
    if(mean_z < -0.5f) { *key=4095u;return 0; }
    return cnk_key(fmaxf(mean_z,0.0f),ice_texture,key,reason);
}
int recvx_cnk_packet_key_3d(const float ab[2],const RecvxCnkPacketVertex *vertices,
    unsigned count,int ice_texture,uint32_t *key,const char **reason)
{
    if(reason)*reason=NULL;
    if(!ab || !vertices || !count || !isfinite(ab[0]) || !isfinite(ab[1])) {
        if(reason)*reason="cnk.ot.key-owner";return -1;
    }
    float sum=0.0f;
    for(unsigned i=0;i<count;++i) {
        float z=cnk_projection_product(-ab[1],vertices[i].stq[2])-ab[0];
        if(!isfinite(z)) {if(reason)*reason="cnk.ot.key-numeric";return -1;}
        if(z<0.0f)z=0.0f;if(z>65534.0f)z=65534.0f;
        sum=sum+z;
    }
    return cnk_key(sum*(1.0f/(float)count),ice_texture,key,reason);
}
int recvx_cnk_packet_key_2d(const float ab[2],float last_z,int ice_texture,uint32_t *key,const char **reason)
{
    if(reason)*reason=NULL;
    if(!ab || !isfinite(ab[0]) || !isfinite(ab[1]) || !isfinite(last_z) || last_z==0.0f) {
        if(reason)*reason="cnk.ot.2d-key-owner";return -1;
    }
    float z=ab[0]+ab[1]/last_z;
    if(!isfinite(z)) {if(reason)*reason="cnk.ot.2d-key-numeric";return -1;}
    if(z<0.0f)z=0.0f;if(z>65534.0f)z=65534.0f;
    return cnk_key(z,ice_texture,key,reason);
}
/* Ps2AddPrim3DEx and MSCAL700 both pack with VU FTOI4. A finite
 * projected corner may exceed signed32 near the camera plane, even when its
 * triangle is kicked. VU saturates by sign; the C cast is only legal inside
 * signed32. Keep every corner for the original clip history and OT key.
 * Nonfinite producer input remains a failure, not a hardware-NaN emulation. */
static uint32_t cnk_ftoi4(CnkContext *ctx,float value)
{
    if(!isfinite(value))cnk_refuse(ctx,"cnk.packet.ftoi4-domain");
    const float scaled=value*16.0f;
    if(scaled>=2147483648.0f)return UINT32_C(0x7fffffff);
    if(scaled<=-2147483648.0f)return UINT32_C(0x80000000);
    return (uint32_t)(int32_t)scaled; /* VU truncates toward zero. */
}
static void cnk_packet_emit(CnkContext *ctx,uint64_t primitive,const VU1_PRIM_BUF *input,
    unsigned count,const CnkNode *nodes)
{
    if(!count || count>RECVX_CNK_PACKET_MAX_CORNERS)cnk_refuse(ctx,"cnk.packet.count");
    RecvxCnkStripPacket *packet=&ctx->packet;
    /* Only emitted corners are readable; avoid clearing 200 corners for each tiny water strip. */
    memset(packet->vertices,0,count*sizeof(packet->vertices[0]));
    packet->primitive=primitive;packet->count=count;
    packet->topology=nodes?1u:0u;packet->parent_triangle=nodes?ctx->active_triangle:UINT32_MAX;
    packet->deferred=(uint8_t)(!ctx->vu1_single && (primitive&UINT64_C(0x20000000000000))!=0);
    /* Ps2AddOT advances16, writes48 header bytes and copies(3*num+1)qwords. */
    packet->source_bytes=(ctx->vu1_single?16u:80u)+48u*count;
    /* Ps2AddPrim3DEx resets the shared VI18 clip register before packing. */
    if(!ctx->vu1_single)ctx->clipflags=0;
    for(unsigned i=0;i<count;++i) {
        RecvxCnkPacketVertex *out=&packet->vertices[i];
        memcpy(out->stq,&input[i].fS,sizeof(out->stq));
        memcpy(out->rgba,&input[i].fR,sizeof(out->rgba));
        memcpy(out->xyzf,&input[i].fX,sizeof(out->xyzf));out->kick=input[i].ulKick;
        /* Literal VADDA.z followed by VMADDx.z: the original source adds
         * source Z to the bias before adding its scaled Z product. */
        const float gsclip[4]={input[i].fX-2048.0f,input[i].fY-2048.0f,
            (input[i].fZ-2048.0625f)+input[i].fZ*0.062501907f,2047.0f};
        if(!ctx->vu1_single) {
            ctx->clipflags=((ctx->clipflags<<6)|cnk_clip_flags(gsclip))&0xffffffu;
            if(ctx->clipflags&0x3ffffu)out->kick|=0x8000u;
        }
        float z=ctx->vu1_single && nodes?input[i].fZ:
            cnk_projection_product(-ctx->parameters.depth_coefficients[1],out->stq[2])-ctx->parameters.depth_coefficients[0];
        if(!isfinite(z))cnk_refuse(ctx,"cnk.packet.depth-numeric");
        if(z<0.0f)z=0.0f;if(z>65534.0f)z=65534.0f;
        for(unsigned channel=0;channel<4u;++channel) {
            if(!isfinite(out->rgba[channel]) || out->rgba[channel]<0.0f || out->rgba[channel]>255.0f)
                cnk_refuse(ctx,"cnk.packet.post-color-domain");
            out->integer_rgba[channel]=(uint32_t)out->rgba[channel];
        }
        const float xyzf[4]={input[i].fX,input[i].fY,z,input[i].fF};
        for(unsigned lane=0;lane<4u;++lane)
            out->packed_xyzf[lane]=cnk_ftoi4(ctx,xyzf[lane]);
        const uint32_t fog_kick=(out->packed_xyzf[3]|out->kick)&0xffffu;
        /* VMTIR/VIOR -> VMFIR sign-extends the accepted 16-bit VI word. */
        out->packed_xyzf[3]=(fog_kick&0x8000u)?(fog_kick|0xffff0000u):fog_kick;
        if(nodes) {
            memcpy(out->view,nodes[i].viewfog,sizeof(out->view));
            for(unsigned j=0;j<3u;++j) {
                out->source_corner[j]=ctx->active_triangle+j;out->source_weight[j]=nodes[i].weight[j];
            }
        } else {
            memcpy(out->view,&ctx->strips[i].fVx,sizeof(out->view));
            out->source_corner[0]=i;out->source_weight[0]=1.0f;
        }
    }
    const char *reason=NULL;
    packet->key=0; /* Direct VU1 XGKICK has no CPU OT bucket. */
    if(!ctx->vu1_single && recvx_cnk_packet_key_3d(ctx->parameters.depth_coefficients,packet->vertices,count,
        ctx->parameters.ice_texture!=0,&packet->key,&reason))
        cnk_refuse(ctx,reason);
    if(ctx->emit(ctx->emit_context,packet))cnk_refuse(ctx,"cnk.packet.consumer-refused");
    ++ctx->result->packets_emitted;
    if(nodes)++ctx->result->fans_emitted;else ++ctx->result->original_emitted;
}
static void cnk_scissor_emit(CnkContext *ctx,int count,uint64_t primitive)
{
    if(count<=0 || count>=(int)RECVX_CNK_CLIP_MAX_CORNERS)cnk_refuse(ctx,"cnk.scissor.emit-count");
    VU1_PRIM_BUF fan[RECVX_CNK_CLIP_MAX_CORNERS];memset(fan,0,sizeof(fan));
    for(int i=0;i<count;++i) {
        const CnkNode *node=&ctx->nodes[0][i];VU1_PRIM_BUF *out=&fan[i];
        cnk_finite(ctx,node->viewfog,4,"cnk.scissor.xyzf-numeric");
        const float q=cnk_reciprocal_z(node->viewfog[2]);
        const float distance_q=cnk_projection_product(ctx->parameters.projection,q);
        out->fS=cnk_projection_product(node->uv[0],q);
        out->fT=cnk_projection_product(node->uv[1],q);
        out->fQ=q;
        out->fX=cnk_projection_product(node->viewfog[0]*ctx->parameters.aspect[0],distance_q)+ctx->parameters.offset[0];
        out->fY=cnk_projection_product(node->viewfog[1]*ctx->parameters.aspect[1],distance_q)+ctx->parameters.offset[1];
        out->fZ=node->viewfog[2];out->fF=node->viewfog[3];
        if(ctx->vu1_single) {
            /* SingleMain mem894/895: +near*65536/(far-near) + Q*b.
             * Unlike the CPU producer, VU1 SCISSOR clamps depth to [1,65534]. */
            out->fZ=-ctx->parameters.depth_coefficients[0]+cnk_projection_product(q,ctx->parameters.depth_coefficients[1]);
            out->fZ=fmaxf(1.0f,fminf(65534.0f,out->fZ));
        }
        memcpy(&out->fR,node->rgba,sizeof(node->rgba));
        cnk_finite(ctx,&out->fS,3,"cnk.scissor.stq-numeric");
        cnk_finite(ctx,&out->fX,4,"cnk.scissor.xyzf-numeric");
    }
    if(ctx->vu1_single)
        primitive=(primitive&~(UINT64_C(7)<<47))|(UINT64_C(5)<<47); /* CsUv ulType2 preserves IIP. */
    else primitive=(primitive&~UINT64_C(0x2000000000000))|UINT64_C(0x6800000000000);
    cnk_packet_emit(ctx,primitive,fan,(unsigned)count,ctx->nodes[0]);
}

#define Ps2_DRAW_TMP (ctx->primitives)
#define fVu1OffsetX (ctx->parameters.offset[0])
#define fVu1OffsetY (ctx->parameters.offset[1])
#define _Check_DisplayAreaPoint(v) source_Check_DisplayAreaPoint(v)
#define _Get_ClipVolumePlane() ((int)ctx->volume_plane)
#define _Set_NodeArray(s,p) cnk_set_nodes(ctx,s,p)
#define _ClipInter(a,b,c,d,e,f,g) cnk_clip_inter(ctx,a,b,c,d,e,f,g)
#define _Check_ScissorPlane() source_Check_ScissorPlane(ctx)
#define DrawScissorPolygonOpaque2(c,p) cnk_scissor_emit(ctx,c,p)
#define InitNodeArraySet2() cnk_init(ctx,0)
#define pColorCalcFuncTbl cnk_post_color_table
#define _Check_ClipViewAll(v) cnk_clip_view(ctx,v,1)
#define _Clip_ViewVolume2(v) cnk_clip_view(ctx,v,0)
#define _Get_ClipViewVolume2() (ctx->clipflags)
#define Ps2AddPrim3DEx(p,b,n) cnk_packet_emit(ctx,p,b,n,NULL)
#include "cnk_strip_source.c"
#undef Ps2_DRAW_TMP
#undef fVu1OffsetX
#undef fVu1OffsetY
#undef _Check_DisplayAreaPoint
#undef _Get_ClipVolumePlane
#undef _Set_NodeArray
#undef _ClipInter
#undef _Check_ScissorPlane
#undef DrawScissorPolygonOpaque2
#undef InitNodeArraySet2
#undef pColorCalcFuncTbl
#undef _Check_ClipViewAll
#undef _Clip_ViewVolume2
#undef _Get_ClipViewVolume2
#undef Ps2AddPrim3DEx

/* Pinned ps2_vu1.vsm SingleMain/SINGLE_LOOP (MSCAL700), post-color seam.
 * Keep its display history, all-positive normal rejection, reached six-plane
 * SCISSOR fan kicks and final original-strip kick. This is a scalar adaptation,
 * not a CPU TransSingle substitution or a VU pipeline/lighting emulator. */
static void cnk_vu1_single(CnkContext *ctx,unsigned count)
{
    uint32_t display=6u;
    cnk_init(ctx,0);
    const float display_w=2047.0f/ctx->parameters.aspect[1];
    cnk_finite(ctx,&display_w,1,"cnk.vu1.display-domain");
    for(unsigned i=0;i<count;++i) {
        VU1_STRIP_BUF *s=&ctx->strips[i];VU1_PRIM_BUF *p=&ctx->primitives[i];
        /* SINGLE_LOOP CLIPw uses offset screen XY and 2047/aspectH. Its
         * low four flags are consumed before three view-volume CLIPs. */
        const float screen[4]={s->fSx+ctx->parameters.offset[0],s->fSy+ctx->parameters.offset[1],s->fVz,display_w};
        cnk_finite(ctx,screen,4,"cnk.vu1.display-numeric");
        const uint32_t screen_flags=cnk_clip_flags(screen);
        ctx->clipflags=((ctx->clipflags<<6)|screen_flags)&0xffffffu;
        cnk_prepare(ctx,s,p,1);cnk_store_color(ctx,s,p);
        const uint32_t invalid=(screen_flags&15u) || s->fVz<1.0f || s->fVz>65535.0f;
        display=(display|invalid)&7u;
        const int normal=cnk_normal_positive(ctx,s->fNz);
        if(i>=2u) {
            if(normal && cnk_normal_positive(ctx,s[-1].fNz) && cnk_normal_positive(ctx,s[-2].fNz))
                p->ulKick=0x8000u;
            else if(display && (cnk_clip_flags(ctx->history[0])+cnk_clip_flags(ctx->history[1])+cnk_clip_flags(ctx->history[2]))) {
                if(ctx->volume_plane) {
                    cnk_set_nodes(ctx,s,p);
                    /* SCISSOR loads RGBA already packed by FTOI0, then ITOF0. */
                    for(unsigned n=0;n<3u;++n)for(unsigned c=0;c<4u;++c) {
                        const float color=ctx->nodes[0][n].rgba[c];
                        if(!isfinite(color) || color<0.0f || color>255.0f)cnk_refuse(ctx,"cnk.packet.post-color-domain");
                        ctx->nodes[0][n].rgba[c]=truncf(color);
                    }
                    ctx->nodes[0][3]=ctx->nodes[0][0];
                    const int clipped=source_Check_ScissorPlane(ctx);
                    if(clipped)cnk_scissor_emit(ctx,clipped,ctx->parameters.primitive);
                }
                p->ulKick=0x8000u;
            }
        }
        display<<=1;
    }
    cnk_packet_emit(ctx,ctx->parameters.primitive,ctx->primitives,count,NULL);
}

static int cnk_run(CnkContext *ctx,const RecvxCnkStripCorner *corners,unsigned count)
{
    if(setjmp(ctx->escape))return -1;
    cnk_finite(ctx,ctx->parameters.clip_matrix,16,"cnk.clip-matrix.numeric");
    /* CsUvh/CsUvn preflight _CVV with a low-six-bit common mask; the
     * untextured njCnkCs caller invokes TransDouble directly. */
    const int textured=(ctx->parameters.primitive&UINT64_C(0x8000000000000))!=0;
    ctx->vu1_single=textured && ctx->parameters.single_sided;
    uint32_t common=textured?0x3fu:0u;
    for(unsigned i=0;i<count;++i) {
        VU1_STRIP_BUF *out=&ctx->strips[i];const RecvxCnkStripCorner *in=&corners[i];
        cnk_finite(ctx,in->view,3,"cnk.corner.view");
        memcpy(&out->fVx,in->view,sizeof(in->view));out->fFog=in->fog;
        memcpy(&out->fIr,in->rgba,sizeof(in->rgba));out->fU=in->uv[0];out->fV=in->uv[1];
        out->fNz=in->normal_z;
        out->fIz=cnk_reciprocal_z(out->fVz);
        const float factor=cnk_projection_product(ctx->parameters.projection,out->fIz);
        out->fSx=cnk_projection_product(ctx->parameters.aspect[0],cnk_projection_product(out->fVx,factor));
        out->fSy=cnk_projection_product(ctx->parameters.aspect[1],cnk_projection_product(out->fVy,factor));
        if(textured) {
            float clip[4];cnk_transform_clip(ctx,in->view,clip);common&=cnk_clip_flags(clip);
        }
    }
    if(common) {ctx->result->common_plane_drop=1;return 0;}
    cnk_finite(ctx,&ctx->parameters.projection,1,"cnk.projection.numeric");
    cnk_finite(ctx,ctx->parameters.aspect,2,"cnk.aspect.numeric");
    cnk_finite(ctx,ctx->parameters.offset,2,"cnk.offset.numeric");
    if(ctx->parameters.projection<=0.0f || ctx->parameters.aspect[0]<=0.0f || ctx->parameters.aspect[1]<=0.0f)
        cnk_refuse(ctx,"cnk.projection.domain");
    if(ctx->vu1_single)cnk_vu1_single(ctx,count);
    else if(ctx->parameters.single_sided)
        source_vu1DrawTriangleStripTransSingle(ctx,ctx->parameters.primitive,ctx->strips,(unsigned short)count,0);
    else source_vu1DrawTriangleStripTransDouble(ctx,ctx->parameters.primitive,ctx->strips,(unsigned short)count,0);
    return 0;
}
int recvx_cnk_strip_source(const RecvxCnkStripParameters *parameters,
    const RecvxCnkStripCorner *corners,unsigned count,RecvxCnkStripEmit emit,void *context,
    RecvxCnkStripResult *result,const char **reason)
{
    if(reason)*reason=NULL;
    if(result)memset(result,0,sizeof(*result));
    if(!parameters || !corners || count<3u || count>RECVX_CNK_PACKET_MAX_CORNERS || !emit || !result) {
        if(reason)*reason="cnk.strip.owner-or-count";return -1;
    }
    /* This facade covers the ordinary CNK strip, including source IIP/TME/ABE
     * variations. ExI/1P/context2/line/water require their separate callers. */
    const uint64_t variable=UINT64_C(0x20000000000000)|UINT64_C(0x8000000000000)|UINT64_C(0x4000000000000);
    if(parameters->single_sided>1u ||
       (parameters->primitive&~variable)!=UINT64_C(0x12000000000000)) {
        if(reason)*reason="cnk.strip.primitive-owner";return -1;
    }
    /* Physical packet backing is200, but the distinct textured source
     * caller must retain its60-corner partition rather than widen with it. */
    if((parameters->primitive&UINT64_C(0x8000000000000)) &&
       count>RECVX_CNK_TEXTURED_STRIP_MAX_CORNERS) {
        if(reason)*reason="cnk.strip.textured-count";return -1;
    }
    CnkContext local;
    local.reason=NULL;
    memset(local.strips,0,count*sizeof(local.strips[0]));
    memset(local.primitives,0,count*sizeof(local.primitives[0]));
    local.parameters=*parameters;local.emit=emit;local.emit_context=context;local.result=result;
    const int status=cnk_run(&local,corners,count);
    if(reason)*reason=local.reason;return status;
}
