/* Isolated services for original transparent and opaque 3D draw callers. Host-only
 * projections never overlay PS2 work, assets or saved data. */
#include "versions/ps2/runtime/effect_runtime.h"
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

typedef struct { float x,y,z; } NJS_POINT3;
typedef struct { float x,y; } NJS_POINT2;
typedef struct { float x,y,z,iz,fog; } NJS_SCRVECTOR;
typedef NJS_POINT3 NJS_VECTOR;
typedef struct { float x,y,z,u,v; uint32_t col; } NJS_TEXTURE_VTX;
_Static_assert(sizeof(float)==4 && sizeof(uint32_t)==4 &&
    sizeof(NJS_SCRVECTOR)==20 && sizeof(NJS_TEXTURE_VTX)==24,
    "Source primitive scalar/packet widths");
typedef struct {
    uint32_t flg,stflg,gidx;
    uint16_t id,type;
    int tex_id,ani_ct,bl_src,bl_dst,pn;
    float px,py,pz,sx,sy,sz,lox,loy,loz,mtx[16];
    int ax,ay,az;
    NJS_TEXTURE_VTX tv[4],*tvp;
    void *txp[1]; /* External list is unrepresented, and refused when reached. */
} O_WRK;
typedef struct { uint32_t gm_flg,sp_flg; int ef_tlist; } TrsSystem;
typedef struct TrsDrawContext {
    jmp_buf escape;
    const char *reason;
    RecvxEffectInstance *instance;
    RecvxEffect3DDraw *output;
    RecvxEffectGidxService texture_service;
    RecvxEffectStoredGidxService stored_service;
    RecvxEffectDrawProjectionService projection_service;
    RecvxEffectParentService parent_service;
    void *service_context;
    O_WRK op;
    TrsSystem system;
    float matrices[3][16];
    RecvxEffect3DProjectionBorrow projection;
    uint64_t generation;
    double inverse[12];
    unsigned depth;
    int corner; /* Current source corner, or -1 outside a corner loop. */
    int transparent; /* Select the original caller and its retained queue. */
    int matrix_valid[3],view_valid,inverse_valid;
    int filter,blend[2],list_selected,number_ready,texture_accepted;
    uint32_t gidx,stream,slot;
} TrsDrawContext;

__declspec(noreturn) static void trs_refuse(TrsDrawContext *ctx,const char *reason)
{
    ctx->reason=reason;
    longjmp(ctx->escape,1);
}
static void trs_finite(TrsDrawContext *ctx,const float *values,unsigned count,const char *reason)
{
    for(unsigned i=0;i<count;++i)if(!isfinite(values[i]))trs_refuse(ctx,reason);
}
static float *trs_current(TrsDrawContext *ctx)
{
    if(!ctx->matrix_valid[ctx->depth])trs_refuse(ctx,"matrix-current-owner");
    return ctx->matrices[ctx->depth];
}
static void trs_identity(float matrix[16])
{
    memset(matrix,0,16*sizeof(float));
    matrix[0]=matrix[5]=matrix[10]=matrix[15]=1.0f;
}
static void trs_push(TrsDrawContext *ctx)
{
    if(ctx->depth>=2u)trs_refuse(ctx,"matrix-stack-capacity");
    memcpy(ctx->matrices[ctx->depth+1u],ctx->matrices[ctx->depth],16*sizeof(float));
    ctx->matrix_valid[ctx->depth+1u]=ctx->matrix_valid[ctx->depth];
    ++ctx->depth;
}
static void trs_pop(TrsDrawContext *ctx)
{
    if(!ctx->depth)trs_refuse(ctx,"matrix-stack-underflow");
    --ctx->depth;
}
static void trs_unit(TrsDrawContext *ctx,void *matrix)
{
    if(matrix)trs_refuse(ctx,"matrix-unit-destination");
    trs_identity(ctx->matrices[ctx->depth]);ctx->matrix_valid[ctx->depth]=1;
}
/* ps2_NaMath::_Make_SinTable and njSinCos quadrant/index contract.
 * Evaluate the two actually used entries; do not build another global table. */
static void trs_sincos(int angle,float *s,float *c)
{
    const unsigned bits=(unsigned)angle,index=bits&16383u;
    const float low=sinf(0.0000958738f*(float)index);
    const float high=sinf(0.0000958738f*(float)(16383u-index));
    *s=(bits&0x4000u)?high:low;*c=(bits&0x4000u)?-low:high;
    if(bits&0x8000u){*s=-*s;*c=-*c;}
}
/* Post-multiply one source rotation: columns, including their source order,
 * match ps2_NaMatrix's VU xyz operations. Translation stays untouched. */
static void trs_axis_rotate(TrsDrawContext *ctx,unsigned axis,int angle)
{
    float *matrix=trs_current(ctx),s,c;trs_sincos(angle,&s,&c);
    const unsigned a=axis==0u?1u:0u,b=axis==2u?1u:2u;
    const float signed_s=axis==1u?-s:s;
    for(unsigned row=0;row<3u;++row) {
        const float x=matrix[a*4u+row],y=matrix[b*4u+row];
        matrix[a*4u+row]=x*c+y*signed_s;
        matrix[b*4u+row]=-x*signed_s+y*c;
    }
    trs_finite(ctx,matrix,16,"matrix-rotation-numeric");
}
static void trs_translate_ex(TrsDrawContext *ctx,const NJS_POINT3 *point)
{
    if(point!=(const NJS_POINT3 *)&ctx->op.px)trs_refuse(ctx,"translation-borrow");
    const float v[3]={point->x,point->y,point->z};
    trs_finite(ctx,v,3,"translation-numeric");
    float *matrix=trs_current(ctx);
    for(unsigned row=0;row<3u;++row)
        matrix[12u+row]=matrix[row]*v[0]+matrix[4u+row]*v[1]+
            matrix[8u+row]*v[2]+matrix[12u+row];
    trs_finite(ctx,matrix,16,"matrix-translation-numeric");
}
static void trs_rotate_ex(TrsDrawContext *ctx,const int *angles,int order)
{
    if(angles!=&ctx->op.ax || order)trs_refuse(ctx,"rotation-order-owner");
    trs_axis_rotate(ctx,2,ctx->op.az);
    trs_axis_rotate(ctx,1,ctx->op.ay);
    trs_axis_rotate(ctx,0,ctx->op.ax);
}
static void trs_get(TrsDrawContext *ctx,float *matrix)
{
    if(matrix!=ctx->op.mtx)trs_refuse(ctx,"matrix-writeback-owner");
    memcpy(matrix,trs_current(ctx),16*sizeof(float));
    /* Source njGetMatrix publishes the unscaled WORLD matrix before camera,
     * billboard, primitive services or any subsequent refusal. */
    memcpy(ctx->instance->matrix,matrix,sizeof(ctx->instance->matrix));
}
static void trs_load_view(TrsDrawContext *ctx)
{
    if(ctx->view_valid)return;
    if(!ctx->projection_service ||
        !ctx->projection_service(ctx->service_context,&ctx->projection))
        trs_refuse(ctx,"camera-view-owner");
    if(ctx->projection.generation!=ctx->generation)
        trs_refuse(ctx,"camera-generation-owner");
    if(!ctx->projection.view_serial)
        trs_refuse(ctx,"camera-view-serial-owner");
    /* Fog values are copied with C, but only a reached primitive samples them.
     * Hidden entries and earlier source refusals never demand a fog table. */
    trs_finite(ctx,ctx->projection.view,16,"camera-view-numeric");
    if(ctx->projection.view[3]!=0.0f || ctx->projection.view[7]!=0.0f || ctx->projection.view[11]!=0.0f || ctx->projection.view[15]!=1.0f)
        trs_refuse(ctx,"camera-affine-owner");
    ctx->view_valid=1;
}
static void trs_load_inverse(TrsDrawContext *ctx)
{
    if(ctx->inverse_valid)return;
    trs_load_view(ctx);
    const double a=ctx->projection.view[0],b=ctx->projection.view[4],c=ctx->projection.view[8];
    const double d=ctx->projection.view[1],e=ctx->projection.view[5],f=ctx->projection.view[9];
    const double g=ctx->projection.view[2],h=ctx->projection.view[6],i=ctx->projection.view[10];
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if(!isfinite(determinant) || fabs(determinant)<1.0e-12)trs_refuse(ctx,"camera-inverse-owner");
    /* General affine inverse; transposing a nearly orthogonal basis would
     * change the source billboard and introduce a second camera transform. */
    const double inverse[9]={e*i-f*h,c*h-b*i,b*f-c*e,
        f*g-d*i,a*i-c*g,c*d-a*f,d*h-e*g,b*g-a*h,a*e-b*d};
    for(unsigned row=0;row<3u;++row) {
        for(unsigned col=0;col<3u;++col)ctx->inverse[row*4u+col]=inverse[row*3u+col]/determinant;
        ctx->inverse[row*4u+3u]=-(ctx->inverse[row*4u]*ctx->projection.view[12]+
            ctx->inverse[row*4u+1u]*ctx->projection.view[13]+ctx->inverse[row*4u+2u]*ctx->projection.view[14]);
    }
    ctx->inverse_valid=1;
}
static void trs_multi(TrsDrawContext *ctx,void *destination,const float *source)
{
    if(destination || source!=ctx->op.mtx)trs_refuse(ctx,"matrix-multiply-owner");
    if(!ctx->matrix_valid[ctx->depth]) {
        /* bhDrawEffect seeds cam.mtx. Its actual borrow is demanded only at
         * this source read; hidden entries never require a camera. */
        trs_load_view(ctx);
        memcpy(ctx->matrices[ctx->depth],ctx->projection.view,sizeof(ctx->projection.view));
        ctx->matrix_valid[ctx->depth]=1;
    }
    float *matrix=trs_current(ctx),result[16];
    for(unsigned col=0;col<4u;++col)for(unsigned row=0;row<4u;++row)
        result[col*4u+row]=matrix[row]*source[col*4u]+matrix[4u+row]*source[col*4u+1u]+
            matrix[8u+row]*source[col*4u+2u]+matrix[12u+row]*source[col*4u+3u];
    trs_finite(ctx,result,16,"matrix-multiply-numeric");memcpy(matrix,result,sizeof(result));
}
static void trs_unit_rot(TrsDrawContext *ctx,void *destination)
{
    if(destination)trs_refuse(ctx,"billboard-matrix-owner");
    float *matrix=trs_current(ctx);
    for(unsigned col=0;col<3u;++col)for(unsigned row=0;row<3u;++row)
        matrix[col*4u+row]=col==row?1.0f:0.0f;
}
static void trs_rotate_axis(TrsDrawContext *ctx,void *matrix,int angle,unsigned axis)
{
    if(matrix)trs_refuse(ctx,"rotation-matrix-owner");
    trs_axis_rotate(ctx,axis,angle);
}
static void trs_scale(TrsDrawContext *ctx,const NJS_POINT3 *point)
{
    if(point!=(const NJS_POINT3 *)&ctx->op.sx)trs_refuse(ctx,"scale-borrow");
    const float scale[3]={point->x,point->y,point->z};trs_finite(ctx,scale,3,"scale-numeric");
    float *matrix=trs_current(ctx);
    for(unsigned col=0;col<3u;++col)for(unsigned row=0;row<3u;++row)matrix[col*4u+row]*=scale[col];
    trs_finite(ctx,matrix,16,"matrix-scale-numeric");
}
static uint32_t trs_model_flags(TrsDrawContext *ctx,const O_WRK *op)
{
    if(op!=&ctx->op)trs_refuse(ctx,"mirror-model-flags-owner");
    return ctx->instance->model_flags;
}
static uint32_t trs_player_status(TrsDrawContext *ctx)
{
    trs_refuse(ctx,"player9-status-owner");
}
static uint32_t trs_player_model(TrsDrawContext *ctx)
{
    trs_refuse(ctx,"player9-model-owner");
}
static float trs_mirror_axis(TrsDrawContext *ctx,int axis)
{
    trs_load_view(ctx);
    if(axis<0 || axis>1 || !ctx->projection.mirror_plane_valid)
        trs_refuse(ctx,"mirror-plane-owner");
    const float value=ctx->projection.mirror_plane.normal[axis];
    if(!isfinite(value))trs_refuse(ctx,"mirror-plane-numeric");
    return value;
}
static void trs_parent_matrix(TrsDrawContext *ctx,O_WRK *op)
{
    if(op!=&ctx->op || !ctx->parent_service ||
       ctx->parent_service(ctx->service_context,ctx->generation,ctx->instance,1,NULL,op->mtx))
        trs_refuse(ctx,"parent-matrix-owner");
    trs_finite(ctx,op->mtx,16,"parent-matrix-numeric");
    memcpy(ctx->instance->matrix,op->mtx,sizeof(op->mtx));
}
static void trs_parent_translate(TrsDrawContext *ctx,float *matrix,float x,float y,float z)
{
    if(matrix!=ctx->op.mtx)trs_refuse(ctx,"parent-translation-owner");
    const float values[3]={x,y,z};trs_finite(ctx,values,3,"parent-offset-numeric");
    for(unsigned row=0;row<3u;++row)
        matrix[12u+row]=matrix[row]*x+matrix[4u+row]*y+matrix[8u+row]*z+matrix[12u+row];
    trs_finite(ctx,matrix,16,"parent-translation-numeric");
    memcpy(ctx->instance->matrix,matrix,sizeof(ctx->op.mtx));
}
static void trs_parent_rotate(TrsDrawContext *ctx,float *matrix,int x,int y,int z)
{
    if(matrix!=ctx->op.mtx)trs_refuse(ctx,"parent-rotation-owner");
    /* njRotateXYZ applies Z/Y/X. Borrow the existing checked scalar rotation
     * service without altering the source push/pop stack's current matrix. */
    float saved[16];memcpy(saved,ctx->matrices[ctx->depth],sizeof(saved));
    const int valid=ctx->matrix_valid[ctx->depth];
    memcpy(ctx->matrices[ctx->depth],matrix,sizeof(saved));ctx->matrix_valid[ctx->depth]=1;
    trs_axis_rotate(ctx,2,z);trs_axis_rotate(ctx,1,y);trs_axis_rotate(ctx,0,x);
    memcpy(matrix,ctx->matrices[ctx->depth],sizeof(saved));
    memcpy(ctx->matrices[ctx->depth],saved,sizeof(saved));ctx->matrix_valid[ctx->depth]=valid;
    trs_finite(ctx,matrix,16,"parent-rotation-numeric");
    memcpy(ctx->instance->matrix,matrix,sizeof(saved));
}
static void trs_calc_point(TrsDrawContext *ctx,void *matrix,const NJS_POINT3 *point,NJS_POINT3 *result)
{
    if(matrix || !point || !result)trs_refuse(ctx,"backface-projection-owner");
    const float *m=trs_current(ctx);float input[3],output[3];
    memcpy(input,point,sizeof(input));trs_finite(ctx,input,3,"backface-point-numeric");
    for(unsigned row=0;row<3u;++row)
        output[row]=((m[row]*input[0]+m[4u+row]*input[1])+m[8u+row]*input[2])+m[12u+row];
    trs_finite(ctx,output,3,"backface-transform-numeric");memcpy(result,output,sizeof(output));
}
static void trs_project_screen(TrsDrawContext *ctx,void *matrix,const NJS_POINT3 *point,NJS_POINT2 *result)
{
    /* njProjectScreen composes NaViewScreenMatrix with the current matrix,
     * writes XY only, and leaves the earlier njCalcPoint Z intact. */
    if(matrix || !point || !result)trs_refuse(ctx,"backface-screen-owner");
    NJS_POINT3 transformed;trs_calc_point(ctx,NULL,point,&transformed);trs_load_view(ctx);
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    const float parameters[5]={p->camera_distance,p->aspect[0],p->aspect[1],p->offset[0],p->offset[1]};
    trs_finite(ctx,parameters,5,"backface-screen-parameters");
    if(transformed.z==0.0f || p->camera_distance<=0.0f || p->aspect[0]<=0.0f || p->aspect[1]<=0.0f)
        trs_refuse(ctx,"backface-screen-domain");
    const float q=p->camera_distance/transformed.z;
    const float projected[2]={transformed.x*p->aspect[0]*q+p->offset[0],
        transformed.y*p->aspect[1]*q+p->offset[1]};
    trs_finite(ctx,projected,2,"backface-screen-numeric");memcpy(result,projected,sizeof(projected));
}
static void trs_plane(TrsDrawContext *ctx,const NJS_POINT3 *a,const NJS_POINT3 *b,
    const NJS_POINT3 *c,NJS_VECTOR *result)
{
    if(!a || !b || !c || !result)trs_refuse(ctx,"backface-plane-owner");
    /* Pinned ps2_NaColi::njGetPlaneNormal2, same subtraction/cross order. */
    const NJS_VECTOR normal={
        ((b->y-a->y)*(c->z-b->z))-((b->z-a->z)*(c->y-b->y)),
        ((b->z-a->z)*(c->x-b->x))-((b->x-a->x)*(c->z-b->z)),
        ((b->x-a->x)*(c->y-b->y))-((b->y-a->y)*(c->x-b->x))};
    trs_finite(ctx,(const float *)&normal,3,"backface-plane-numeric");*result=normal;
}
static void trs_unit_vector(TrsDrawContext *ctx,NJS_VECTOR *vector)
{
    if(!vector)trs_refuse(ctx,"backface-normal-owner");
    const float squared=(vector->x*vector->x+vector->y*vector->y)+vector->z*vector->z;
    if(!isfinite(squared) || squared<0.0f)trs_refuse(ctx,"backface-normal-numeric");
    /* VU reciprocal-sqrt zero produces a finite saturated Q; zero stays zero. */
    if(squared==0.0f)return;
    const float q=1.0f/sqrtf(squared);
    vector->x*=q;vector->y*=q;vector->z*=q;
    trs_finite(ctx,(const float *)vector,3,"backface-normal-result");
}
static void trs_filter(TrsDrawContext *ctx,int filter)
{
    if(filter<0 || filter>1)trs_refuse(ctx,"filter-owner");
    ctx->filter=filter;
}
static void trs_texture(TrsDrawContext *ctx,const void *list)
{
    if((ctx->op.stflg&0x20u) || list!=&ctx->system.ef_tlist)trs_refuse(ctx,"external-texture-list-owner");
    ctx->list_selected=1;
}
static int trs_texture_number(TrsDrawContext *ctx,const O_WRK *op)
{
    if(op!=&ctx->op || !ctx->list_selected || !ctx->texture_service ||
        !ctx->texture_service(ctx->service_context,op->tex_id,op->ani_ct,op->stflg,
            &ctx->gidx,&ctx->stream,&ctx->slot) || ctx->slot>UINT16_MAX)
        trs_refuse(ctx,"accepted-texture-owner");
    ctx->number_ready=1;
    return (int)ctx->slot;
}
static void trs_texture_num(TrsDrawContext *ctx,int number)
{
    if(!ctx->number_ready || number<0 || (uint32_t)number!=ctx->slot)trs_refuse(ctx,"texture-number-owner");
    ctx->texture_accepted=1;
}
static void trs_texture_gidx(TrsDrawContext *ctx,uint32_t gidx)
{
    ctx->gidx=gidx;ctx->stream=ctx->instance->room_texture_stream;
    ctx->slot=ctx->instance->texture_gidx_slot;
    if(!ctx->stored_service || gidx!=ctx->instance->texture_global_index ||
        ctx->instance->texture_gidx_slot>UINT16_MAX ||
        !ctx->stored_service(ctx->service_context,gidx,ctx->instance->room_texture_stream,
            ctx->instance->texture_gidx_slot))trs_refuse(ctx,"stored-gidx-owner");
    ctx->texture_accepted=1;
}
static void trs_blend(TrsDrawContext *ctx,int which,int value)
{
    if(which<0 || which>1 || (which==0?(value!=8 && value!=11):(value!=3 && value!=6 && value!=10)))
        trs_refuse(ctx,"blend-owner");
    ctx->blend[which]=value;
}
/* Portability seam for source RGBA words in float packet storage. */
static void trs_packet_store_u32(float *destination,uint32_t value)
{
    memcpy(destination,&value,sizeof(value));
}
/* Scalar adapter for njMulMatrixCN(S,M) -> njCalcPointCN -> VU perspective.
 * S scales matrix rows before point evaluation, including translation. Keep
 * this association rather than scaling an already transformed view point.
 * VU reciprocal saturation/rounding outside finite nonzero Z is unproven. */
static void trs_transform_corner(TrsDrawContext *ctx,const NJS_POINT3 *point,float scaled[3])
{
    ++ctx->corner;
    const float *matrix=trs_current(ctx);
    trs_load_view(ctx);
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    const float parameters[3]={p->camera_distance,p->aspect[0],p->aspect[1]};
    trs_finite(ctx,parameters,3,"source-projection-parameters");
    trs_finite(ctx,p->offset,2,"source-projection-offset-numeric");
    if(parameters[0]<=0.0f || parameters[1]<=0.0f || parameters[2]<=0.0f)
        trs_refuse(ctx,"source-projection-parameters");
    float input[3];
    memcpy(input,point,sizeof(input));
    trs_finite(ctx,input,3,"primitive-vertex-xyz-numeric");
    for(unsigned row=0;row<3u;++row) {
        const float factor=row<2u?p->aspect[row]:1.0f;
        const float a=matrix[row]*factor,b=matrix[4u+row]*factor;
        const float c=matrix[8u+row]*factor,d=matrix[12u+row]*factor;
        scaled[row]=((a*input[0]+b*input[1])+c*input[2])+d;
    }
    trs_finite(ctx,scaled,3,"primitive-transform-numeric");
}

static float trs_sample_fog(TrsDrawContext *ctx,float z)
{
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    float fog;
    if(!p->sample_fog || p->sample_fog(p,z,&fog)!=0)
        trs_refuse(ctx,"published-fog-owner");
    return fog;
}

static void trs_rot_trans_pers(TrsDrawContext *ctx,const NJS_POINT3 *point,NJS_SCRVECTOR *screen)
{
    float scaled[3];
    trs_transform_corner(ctx,point,scaled);
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    screen->z=scaled[2];
    if(screen->z==0.0f) {
        (void)trs_sample_fog(ctx,screen->z);
        trs_refuse(ctx,"source-vu-reciprocal-domain");
    }
    screen->iz=1.0f/screen->z;
    const float distance_q=p->camera_distance*screen->iz;
    screen->x=scaled[0]*distance_q+p->offset[0];
    screen->y=scaled[1]*distance_q+p->offset[1];
    /* Source samples fog even for a finite negative Z before normal return.
     * Do not demand UV, inverse C or later corners here. */
    screen->fog=trs_sample_fog(ctx,screen->z);
    const float values[5]={screen->x,screen->y,screen->z,screen->iz,screen->fog};
    trs_finite(ctx,values,5,"source-vu-perspective-numeric");
    if(screen->iz==0.0f)
        trs_refuse(ctx,"source-vu-reciprocal-domain");
}
static void trs_validate_viewport(TrsDrawContext *ctx)
{
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    /* Only the common ordinary or explicitly identified full descriptor is
     * represented. The source GS clip itself remains centered at2048; the
     * full raster center1984 is separate and crops its NDC[-1,1.5] range. */
    const int full=p->full_draw_serial!=0;
    if(p->screen_height!=480.0f || p->offset[1]!=2048.0f ||
       (full?(p->screen_width!=512.0f || p->offset[0]!=1984.0f):
             (p->screen_width!=640.0f || p->offset[0]!=2048.0f)))
        trs_refuse(ctx,"source-gs-viewport-owner");
    trs_finite(ctx,p->presentation.scale,2,"presentation-scale-numeric");
    trs_finite(ctx,p->presentation.shift,2,"presentation-shift-numeric");
    if(p->presentation.scale[0]<=0.0f || p->presentation.scale[1]<=0.0f)
        trs_refuse(ctx,"presentation-clip-owner");
}
static unsigned trs_clip_screen(TrsDrawContext *ctx,const float *screen)
{
    trs_validate_viewport(ctx);
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    const int full=p->full_draw_serial!=0;
    float xy[2];memcpy(xy,screen,sizeof(xy));
    float sx=xy[0],sy=xy[1];
    /* Preserve original arithmetic on an identity 4:3 view. For native wide,
     * framing/jitter, trivially reject against the actual display. This
     * declared presentation adaptation is not literal fixed-GS clip parity. */
    if(p->presentation.scale[0]!=1.0f || p->presentation.shift[0]!=0.0f)
        sx=p->offset[0]+(sx-p->offset[0])*p->presentation.scale[0]+
            (full?256.0f:320.0f)*p->presentation.shift[0];
    if(p->presentation.scale[1]!=1.0f || p->presentation.shift[1]!=0.0f)
        sy=2048.0f+(sy-2048.0f)*p->presentation.scale[1]-240.0f*p->presentation.shift[1];
    const float x=(sx-2048.0f)*0.75f,y=(sy-2048.0f)*1.0f;
    if(!isfinite(x) || !isfinite(y))trs_refuse(ctx,"presentation-clip-numeric");
    return (x>240.0f?1u:0u)|(x<-240.0f?2u:0u)|
        (y>240.0f?4u:0u)|(y<-240.0f?8u:0u);
}
static void trs_emit_3d(TrsDrawContext *ctx,uint64_t primitive,float (*packet)[4],int count)
{
    if(primitive!=UINT64_C(0x3E000000000000) || count!=4 || !packet)
        trs_refuse(ctx,"source-packet-owner");
    ctx->corner=-1;
    trs_load_inverse(ctx);
    const RecvxEffect3DProjectionBorrow *p=&ctx->projection;
    RecvxEffect3DDraw *draw=ctx->output;
    draw->source_primitive=primitive;
    trs_finite(ctx,p->view_projection,16,"camera-projection-numeric");
    for(unsigned corner=0;corner<4u;++corner) {
        ctx->corner=(int)corner;
        const float *stq=packet[corner*3u],*xyzf=packet[corner*3u+2u];
        trs_finite(ctx,stq,4,"source-packet-stq-numeric");
        trs_finite(ctx,xyzf,4,"source-packet-xyzf-numeric");
        if(stq[2]<=0.0f || stq[3]!=0.0f || xyzf[2]<=0.0f)
            trs_refuse(ctx,"source-packet-domain");
        if(xyzf[3]<0.0f || xyzf[3]>255.0f)trs_refuse(ctx,"source-packet-fog-domain");
        draw->source_packet_q[corner]=stq[2];
        memcpy(draw->source_rgba[corner],packet[corner*3u+1u],sizeof(draw->source_rgba[corner]));
        for(unsigned channel=0;channel<4u;++channel)
            if(draw->source_rgba[corner][channel]>128u)trs_refuse(ctx,"source-packet-rgba-domain");
        /* Consume source STQ/XYZF. Recover the camera-space point from the
         * emitted GS coordinates, then use the same C inverse and effective
         * VP as other world geometry. Raw aspect/framing apply exactly once.
         * Float inverse/reciprocal and GS fixed-point raster parity stay open. */
        const float distance_q=p->camera_distance*stq[2];
        if(!isfinite(distance_q) || distance_q==0.0f)trs_refuse(ctx,"source-packet-reciprocal-domain");
        const float view[3]={((xyzf[0]-p->offset[0])/distance_q)/p->aspect[0],
            ((xyzf[1]-p->offset[1])/distance_q)/p->aspect[1],xyzf[2]};
        trs_finite(ctx,view,3,"source-packet-unproject-numeric");
        for(unsigned row=0;row<3u;++row) {
            const double world=ctx->inverse[row*4u]*view[0]+ctx->inverse[row*4u+1u]*view[1]+
                ctx->inverse[row*4u+2u]*view[2]+ctx->inverse[row*4u+3u];
            draw->local_position[corner][row]=(float)world;
        }
        trs_finite(ctx,draw->local_position[corner],3,"primitive-world-numeric");
        draw->uv[corner][0]=stq[0]/stq[2];draw->uv[corner][1]=stq[1]/stq[2];
        trs_finite(ctx,draw->uv[corner],2,"source-packet-uv-numeric");
        draw->corner_fog[corner]=xyzf[3];
    }
    draw->source_generation=p->generation;
    draw->source_view_serial=p->view_serial;
    memcpy(draw->source_view_projection,p->view_projection,sizeof(draw->source_view_projection));
    draw->source_fog_enabled=(uint8_t)(p->fog_enabled!=0);draw->source_fog_color=p->fog_color;
    draw->id=ctx->op.id;draw->type=ctx->op.type;draw->color=UINT32_MAX;
    draw->scale[0]=draw->scale[1]=draw->scale[2]=1.0f;
    draw->world_space=1;draw->vertex_colors=1;
    draw->source_trs=(uint8_t)(ctx->transparent!=0);draw->bg_opaque=(uint8_t)(ctx->transparent==0);
    draw->source_filter=(uint8_t)ctx->filter;draw->blend_source=(uint8_t)ctx->blend[0];
    draw->blend_destination=(uint8_t)ctx->blend[1];draw->texture_stream=ctx->stream;
    draw->texture_slot=(uint16_t)ctx->slot;draw->draw_enabled=1;
}
static void source_njDrawTextureSub3D(TrsDrawContext *ctx,NJS_TEXTURE_VTX *polygon,int count,int flag);
static void trs_primitive(TrsDrawContext *ctx,NJS_TEXTURE_VTX *vertices,int count,int trans)
{
    if(vertices!=ctx->op.tv || count!=4 || trans!=1)trs_refuse(ctx,"inline-quad-owner");
    if(!ctx->texture_accepted || ctx->filter<0 ||
       !((ctx->blend[0]==8 && (ctx->blend[1]==3 || ctx->blend[1]==6 || ctx->blend[1]==10)) ||
         (ctx->transparent && ctx->blend[0]==11 && ctx->blend[1]==3)))
        trs_refuse(ctx,"primitive-material-owner");
    /* A flat billboard can coincide exactly with the eye plane. Every
     * Ps2AddPrim3D Z clip is then -2048.0625 (< -2047), so neither strip
     * triangle can kick. Avoid an IEEE reciprocal only in this proven case.
     * Keep all four transform/fog checks and the original caller cleanup. */
    const float *m=trs_current(ctx);
    if((ctx->op.flg&0x100000u) && m[2]==0.0f && m[6]==0.0f && m[14]==0.0f &&
       vertices[0].z==0.0f && vertices[1].z==0.0f && vertices[2].z==0.0f && vertices[3].z==0.0f) {
        for(int i=0;i<count;++i) {
            float scaled[3];
            trs_transform_corner(ctx,(const NJS_POINT3*)&vertices[i].x,scaled);
            const float fog=trs_sample_fog(ctx,scaled[2]);
            if(!isfinite(fog) || fog<0.0f || fog>255.0f)
                trs_refuse(ctx,"source-packet-fog-domain");
            trs_validate_viewport(ctx);
            if(!isfinite(vertices[i].u) || !isfinite(vertices[i].v))
                trs_refuse(ctx,"source-packet-uv-numeric");
        }
        ctx->corner=-1;
        return;
    }
    /* The source producer owns normal negative-Z and common-plane drops.
     * It returns to the original caller's pop/blend cleanup without emitting. */
    source_njDrawTextureSub3D(ctx,vertices,count,trans);
    ctx->corner=-1;
}
static void trs_primitive_1p(TrsDrawContext *ctx,const NJS_TEXTURE_VTX *vertices,int count,int trans)
{
    (void)vertices;(void)count;(void)trans;trs_refuse(ctx,"primitive-1p-owner");
}

#define sys (&ctx->system)
#define njPushMatrixEx() trs_push(ctx)
#define njPopMatrixEx() trs_pop(ctx)
#define njUnitMatrix(m) trs_unit(ctx,m)
#define njTranslateEx(p) trs_translate_ex(ctx,p)
#define njRotateEx(a,o) trs_rotate_ex(ctx,a,o)
#define njGetMatrix(m) trs_get(ctx,m)
#define njTranslate(m,x,y,z) trs_parent_translate(ctx,m,x,y,z)
#define njRotateXYZ(m,x,y,z) trs_parent_rotate(ctx,m,x,y,z)
#define njMultiMatrix(d,s) trs_multi(ctx,d,s)
#define njUnitRotPortion(m) trs_unit_rot(ctx,m)
#define njRotateZ(m,a) trs_rotate_axis(ctx,m,a,2)
#define njRotateY(m,a) trs_rotate_axis(ctx,m,a,1)
#define njRotateX(m,a) trs_rotate_axis(ctx,m,a,0)
#define njScaleEx(p) trs_scale(ctx,p)
#define njCalcPoint(m,p,r) trs_calc_point(ctx,m,p,r)
#define njProjectScreen(m,p,r) trs_project_screen(ctx,m,p,r)
#define njGetPlaneNormal2(a,b,c,r) trs_plane(ctx,a,b,c,r)
#define njUnitVector(v) trs_unit_vector(ctx,v)
#define njTextureFilterMode(f) trs_filter(ctx,f)
#define njSetTexture(l) trs_texture(ctx,l)
#define njSetTextureNum(n) trs_texture_num(ctx,n)
#define njSetTextureNumG(g) trs_texture_gidx(ctx,g)
#define njColorBlendingMode(w,v) trs_blend(ctx,w,v)
#define njDrawTexture3DEx(v,n,t) trs_primitive(ctx,v,n,t)
#define njDrawTexture3DEx1P(v,n,t) trs_primitive_1p(ctx,v,n,t)
#define njRotTransPers(p,s) trs_rot_trans_pers(ctx,p,s)
#define _Clip_Screen(p) trs_clip_screen(ctx,p)
#define Ps2AddPrim3D(p,b,n) trs_emit_3d(ctx,p,b,n)
#include "effect_trs_draw.inc"
#undef njRotTransPers
#undef _Clip_Screen
#undef Ps2AddPrim3D
#undef njPushMatrixEx
#undef njPopMatrixEx
#undef njUnitMatrix
#undef njTranslateEx
#undef njRotateEx
#undef njGetMatrix
#undef njTranslate
#undef njRotateXYZ
#undef njMultiMatrix
#undef njUnitRotPortion
#undef njRotateZ
#undef njRotateY
#undef njRotateX
#undef njScaleEx
#undef njCalcPoint
#undef njProjectScreen
#undef njGetPlaneNormal2
#undef njUnitVector
#undef njTextureFilterMode
#undef njSetTexture
#undef njSetTextureNum
#undef njSetTextureNumG
#undef njColorBlendingMode
#undef njDrawTexture3DEx
#undef njDrawTexture3DEx1P
#undef sys

static int trs_execute(TrsDrawContext *ctx)
{
    /* Only this unmodified pointer is local to the setjmp function. All
     * modified state belongs to the caller's context and survives refusal. */
    if(setjmp(ctx->escape))return -2;
    O_WRK *token=&ctx->op;
    if(ctx->transparent)source_bhDrawTrsEffect3D(ctx,&token,1);
    else source_bhDrawOpqEffect3D(ctx,&token,1);
    if(ctx->depth)trs_refuse(ctx,"matrix-stack-retirement");
    return 0;
}
static int source_3d_draw(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t game_flags,uint32_t special_flags,RecvxEffect3DDraw *draw,
    RecvxEffectGidxService texture_service,RecvxEffectStoredGidxService stored_service,
    RecvxEffectDrawProjectionService projection_service,RecvxEffectParentService parent_service,void *service_context,int transparent)
{
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY || !draw)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];memset(draw,0,sizeof(*draw));
    TrsDrawContext context={0};
    context.transparent=transparent;
    context.corner=-1;
    context.gidx=context.stream=context.slot=UINT32_MAX;
    context.instance=instance;context.output=draw;context.texture_service=texture_service;
    context.parent_service=parent_service;context.stored_service=stored_service;context.projection_service=projection_service;context.service_context=service_context;
    context.filter=context.blend[0]=context.blend[1]=-1;
    const unsigned count=transparent?pool->trs3d_count:pool->bg_opaque_count;
    const uint64_t generation=transparent?pool->trs3d_generation:pool->bg_opaque_generation;
    context.generation=generation;
    const uint16_t *slots=transparent?pool->trs3d_slots:pool->bg_opaque_slots;
    if(!generation || count>RECVX_EFFECT_INSTANCE_CAPACITY)
        context.reason="queue-generation-owner";
    unsigned at=0;for(;at<count && at<RECVX_EFFECT_INSTANCE_CAPACITY;++at)
        if(slots[at]==slot)break;
    if(!context.reason && at==count)context.reason="retained-queue-slot";
    const int hidden=(instance->flags&0x1000000u) || (instance->status_flags&0x1000000u) || instance->texture_id<0;
    const int family=transparent?
        (instance->id==8u || instance->id==10u || instance->id==119u || instance->id==146u || instance->id==155u || instance->id==163u || instance->id==176u || instance->id==178u || instance->id==180u || instance->id==182u || instance->id==188u ||
         instance->id==201u || instance->id==210u || instance->id==211u || instance->id==212u || instance->id==213u ||
         instance->id==218u || instance->id==223u || instance->id==232u ||
         instance->id==233u || instance->id==234u || instance->id==235u):(instance->id>=93u && instance->id<=99u);
    const int kokuen=transparent && instance->native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE &&
        instance->id==2u && instance->type==1u && instance->model_version==0u &&
        instance->texture_id==2 && instance->texture_animation==1 &&
        instance->blend_source==11u && instance->blend_destination==3u;
    if(!context.reason && !hidden && !kokuen &&
       (instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE || !family))
        context.reason="authoritative-work-owner";
    O_WRK *op=&context.op;
    op->flg=instance->flags;op->stflg=instance->status_flags;op->gidx=instance->texture_global_index;
    op->id=instance->id;op->type=instance->type;op->tex_id=instance->texture_id;op->ani_ct=instance->texture_animation;
    op->bl_src=instance->blend_source;op->bl_dst=instance->blend_destination;
    op->pn=instance->polygon_count<=INT32_MAX?(int)instance->polygon_count:-1;
    op->px=instance->position[0];op->py=instance->position[1];op->pz=instance->position[2];
    op->sx=instance->scale[0];op->sy=instance->scale[1];op->sz=instance->scale[2];
    op->lox=instance->link_offset[0];op->loy=instance->link_offset[1];op->loz=instance->link_offset[2];
    op->ax=instance->angle[0];op->ay=instance->angle[1];op->az=instance->angle[2];
    memcpy(op->mtx,instance->matrix,sizeof(op->mtx));op->tvp=op->tv;
    for(unsigned i=0;i<4u;++i) {
        op->tv[i].x=instance->quad_position[i][0];op->tv[i].y=instance->quad_position[i][1];
        op->tv[i].z=instance->quad_position[i][2];op->tv[i].u=instance->quad_uv[i][0];
        op->tv[i].v=instance->quad_uv[i][1];op->tv[i].col=instance->quad_color[i];
    }
    context.system.gm_flg=game_flags;context.system.sp_flg=special_flags;
    if(!context.reason && trs_execute(&context)) {
        /* Source has no rollback: njGetMatrix already published its prefix. */
        draw->draw_enabled=0;
    }
    if(op->stflg!=instance->status_flags)instance->status_flags=op->stflg;
    if(!context.reason)return 0;
    fprintf(stderr,"Effect boundary=effect.%s.draw.source caller=%s "
        "slot=%u generation=%llu id=%u owner=%u flags=0x%x status=0x%x queue=%u "
        "texture=%d animation=%d stream=%u list_slot=%u reason=%s "
        "variant=%u native_frame=%u corner=%d gidx=%u texture_accepted=%d "
        "projection_generation=%llu fog_enabled=%u fog_valid=%u "
        "partial_writes=retained replay=refused\n",transparent?"trs":"bg",
        transparent?"bhDrawTrsEffect3D":"bhDrawOpqEffect3D",slot,(unsigned long long)generation,
        (unsigned)instance->id,(unsigned)instance->native_owner,instance->flags,instance->status_flags,
        count,instance->texture_id,instance->texture_animation,
        context.stream,context.slot,context.reason,
        (unsigned)instance->type,(unsigned)instance->animation_index,context.corner,context.gidx,context.texture_accepted,
        (unsigned long long)context.projection.generation,(unsigned)context.projection.fog_enabled,
        (unsigned)context.projection.fog_valid);
    return -2;
}

int recvx_effect_source_trs_draw(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t game_flags,uint32_t special_flags,RecvxEffect3DDraw *draw,
    RecvxEffectGidxService texture_service,RecvxEffectStoredGidxService stored_service,
    RecvxEffectDrawProjectionService projection_service,RecvxEffectParentService parent_service,void *service_context)
{
    return source_3d_draw(pool,slot,game_flags,special_flags,draw,
        texture_service,stored_service,projection_service,parent_service,service_context,1);
}
int recvx_effect_source_bg_draw(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t game_flags,uint32_t special_flags,RecvxEffect3DDraw *draw,
    RecvxEffectGidxService texture_service,RecvxEffectStoredGidxService stored_service,
    RecvxEffectDrawProjectionService projection_service,RecvxEffectParentService parent_service,void *service_context)
{
    return source_3d_draw(pool,slot,game_flags,special_flags,draw,
        texture_service,stored_service,projection_service,parent_service,service_context,0);
}
