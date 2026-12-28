/* Capture the original 2D packets once. The crane and monitor use the custom
 * queue, while the thermometer runs in the final screen layer. */
#include "versions/ps2/runtime/crane_draw_host.h"
#include "versions/ps2/runtime/actor_graph.h"
#include "opening_types.h"
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

typedef union CraneColor {
    uint32_t color;
    struct { unsigned char b,g,r,a; } argb;
    struct { uint16_t u,v; } tex;
} CraneColor;
typedef struct { float x,y; } NJS_POINT2;
typedef struct { NJS_POINT2 *p; CraneColor *col; CraneColor *tex; int num; } NJS_POINT2COL;
typedef struct { float px,py,x0,y0,x1,y1; CraneColor uv[4]; } NJS_PRIM;
typedef struct CraneDrawContext {
    jmp_buf escape;
    const char *reason;
    const RecvxCraneDrawHost *host;
    uint64_t generation,view_serial,draw_serial,epoch;
    void *host_context;
    RecvxCraneDrawPacket packet;
    RecvxThermometerDraw *thermometer;
    unsigned queue,slot,depth,next_subdraw,subdraw_count;
    int perspective;
    float matrices[2][16];
    struct {
        unsigned sp_flg;
        int ef_tlist,ef_tn[442];
        int ond_tnm, ond_ud, ond_cx, ond_n[3];
    } system;
    int blend[2],filter,list_selected,texture_ready;
    uint64_t token;
} CraneDrawContext;
_Static_assert(sizeof(CraneColor)==4 && sizeof(NJS_PRIM)==40,"Original crane scalar widths");
__declspec(noreturn) static void crane_refuse(CraneDrawContext *ctx,const char *reason)
{ ctx->reason=reason;longjmp(ctx->escape,1); }
static void crane_store_u32(float *at,uint32_t value) { memcpy(at,&value,4); }
static uint32_t crane_load_u32(const float *at) { uint32_t value;memcpy(&value,at,4);return value; }
static void crane_itof12(float *values)
{
    for(unsigned i=0;i<4u;++i) {
        int32_t value;memcpy(&value,&values[i],4);values[i]=(float)value/4096.0f;
    }
}
static void crane_push(CraneDrawContext *ctx)
{
    if(ctx->depth)crane_refuse(ctx,"matrix-stack-capacity");
    memcpy(ctx->matrices[1],ctx->matrices[0],sizeof(ctx->matrices[0]));ctx->depth=1;
}
static void crane_pop(CraneDrawContext *ctx)
{ if(ctx->depth!=1u)crane_refuse(ctx,"matrix-stack-underflow");ctx->depth=0; }
static void crane_blend(CraneDrawContext *ctx,int which,int value)
{ if(which<0 || which>1)crane_refuse(ctx,"blend-selector");ctx->blend[which]=value; }
static void crane_filter(CraneDrawContext *ctx,int value)
{ if(value<0 || value>1)crane_refuse(ctx,"filter-selector");ctx->filter=value; }
static void crane_list(CraneDrawContext *ctx,const int *list)
{ if(list!=&ctx->system.ef_tlist)crane_refuse(ctx,"texture-list-owner");ctx->list_selected=1; }
static void crane_texture(CraneDrawContext *ctx,int number)
{
    if(ctx->thermometer) {
        if(!ctx->list_selected || number!=ctx->system.ond_tnm)
            crane_refuse(ctx,"thermometer-texture-number");
        ctx->texture_ready=1;
        return;
    }
    if(!ctx->list_selected || (number!=44 && number!=440 && (number<441 || number>444)) || !ctx->host->texture ||
       ctx->host->texture(ctx->host_context,(unsigned)number,&ctx->packet.texture_stream,
           &ctx->packet.texture_slot,&ctx->token) || !ctx->token)
        crane_refuse(ctx,"custom-texture-owner-lease");
    ctx->texture_ready=1;
}
static void crane_emit(CraneDrawContext *ctx,uint64_t primitive,float packet[][4],int count)
{
    const int textured=(primitive&UINT64_C(0x8000000000000))!=0;
    if((count!=3 && count!=4) || ctx->next_subdraw>=ctx->subdraw_count || !ctx->texture_ready ||
       ctx->blend[0]!=8 || ctx->blend[1]!=6 ||
       primitive!=(textured?UINT64_C(0x2e800000000000):UINT64_C(0x26800000000000)))
        crane_refuse(ctx,"primitive-material-count");
    ctx->packet.generation=ctx->generation;ctx->packet.view_serial=ctx->view_serial;
    ctx->packet.draw_serial=ctx->draw_serial;ctx->packet.slot_epoch=ctx->epoch;
    ctx->packet.primitive=primitive;ctx->packet.count=(unsigned)count;
    ctx->packet.subdraw_count=ctx->subdraw_count;
    ctx->packet.subdraw=ctx->next_subdraw;ctx->packet.filter=(unsigned)ctx->filter;
    ctx->packet.blend_source=(unsigned)ctx->blend[0];ctx->packet.blend_destination=(unsigned)ctx->blend[1];
    for(unsigned i=0;i<(unsigned)count;++i) {
        RecvxCraneDrawVertex *vertex=&ctx->packet.vertices[i];
        memcpy(vertex->stq,packet[i*3u],sizeof(vertex->stq));
        memcpy(vertex->xyz,packet[i*3u+2u],sizeof(vertex->xyz));
        for(unsigned channel=0;channel<4u;++channel) {
            vertex->rgba[channel]=crane_load_u32(&packet[i*3u+1u][channel]);
            if(vertex->rgba[channel]>(channel==3u?128u:(textured?127u:255u)))
                crane_refuse(ctx,"packet-color-domain");
        }
        for(unsigned component=0;component<3u;++component)
            if(!isfinite(vertex->stq[component]) || !isfinite(vertex->xyz[component]))
                crane_refuse(ctx,"packet-numeric");
    }
    if(ctx->thermometer) {
        if(count!=4 || !textured || ctx->next_subdraw>=6u)
            crane_refuse(ctx,"thermometer-primitive");
        memcpy(ctx->thermometer->quads[ctx->next_subdraw],ctx->packet.vertices,
            sizeof(ctx->packet.vertices));
    } else if(!ctx->host->emit || ctx->host->emit(ctx->host_context,ctx->token,ctx->queue,ctx->slot,&ctx->packet))
        crane_refuse(ctx,"packet-host-emit");
    ++ctx->next_subdraw;
}
#ifdef sys
#undef sys
#endif
#define crane_sys (&ctx->system)
#define sys crane_sys
#define njPushMatrixEx() crane_push(ctx)
#define njPopMatrixEx() crane_pop(ctx)
#define njColorBlendingMode(which,value) crane_blend(ctx,which,value)
#define njTextureFilterMode(value) crane_filter(ctx,value)
#define njSetTexture(list) crane_list(ctx,list)
#define njSetTextureNum(number) crane_texture(ctx,number)
#define Ps2AddPrim2D(primitive,packet,count) crane_emit(ctx,primitive,packet,count)
#define njDrawPolygon2D(p,n,pri,attr) source_njDrawPolygon2D(ctx,p,n,pri,attr)
#define bhDrawPARAM2D(prm,p2c,pri) source_bhDrawPARAM2D(ctx,prm,p2c,pri)
#define njDrawPolygon2DM(p,n,pri,attr) source_njDrawPolygon2DM(ctx,p,n,pri,attr)
#define bhDrawScopeNumber(x,y,n) source_bhDrawScopeNumber(ctx,x,y,n)
#include "crane_draw_source.inc"
#undef sys

static int thermometer_execute(CraneDrawContext *ctx)
{
    if(setjmp(ctx->escape))return -1;
    source_bhDrawThermometer(ctx);
    if(ctx->next_subdraw!=ctx->subdraw_count)crane_refuse(ctx,"thermometer-completion");
    ctx->thermometer->count=ctx->next_subdraw;
    return 0;
}

int recvx_thermometer_draw_source(const RecvxActorSourceState *state,int texture_number,
    RecvxThermometerDraw *draw)
{
    if(!state || !draw || !state->room_generation || texture_number<0 ||
       state->system.ond_tnm!=texture_number || state->system.ond_cx<0 ||
       state->system.ond_cx>3 || state->system.ond_ud<-1 || state->system.ond_ud>1)
        return -1;
    CraneDrawContext capture={0};
    capture.thermometer=draw;
    capture.system.ond_tnm=state->system.ond_tnm;
    capture.system.ond_cx=state->system.ond_cx;
    capture.system.ond_ud=state->system.ond_ud;
    for(unsigned digit=0;digit<3u;++digit) {
        const int value=state->system.ond_n[digit];
        if(value<0 || value>9)return -1;
        capture.system.ond_n[digit]=value;
    }
    capture.subdraw_count=4u+(capture.system.ond_cx==3?1u:0u)+(capture.system.ond_ud!=0?1u:0u);
    return thermometer_execute(&capture);
}

static int crane_execute(CraneDrawContext *ctx,O_WRK *op)
{
    if(setjmp(ctx->escape))return -1;
    if(op->id==138u)source_bhDraw138(ctx,op);
    else if(op->id==137u)source_bhDraw137(ctx,op);
    else source_bhDraw134(ctx,op);
    if(ctx->depth || ctx->next_subdraw!=ctx->subdraw_count)crane_refuse(ctx,"source-completion");
    return 0;
}
int recvx_crane_draw_source(RecvxActorSourceState *state,unsigned slot,unsigned queue,
    uint64_t epoch,uint64_t view_serial,uint64_t draw_serial,const RecvxCraneDrawHost *host,void *context)
{
    CraneDrawContext capture;memset(&capture,0,sizeof(capture));
    if(!state || slot>=512u || queue>=512u || !epoch || state->effect_epoch[slot]!=epoch ||
       !state->room_generation || !view_serial || !draw_serial || !host ||
       (state->effects[slot].id!=134u && state->effects[slot].id!=137u && state->effects[slot].id!=138u))return -1;
    capture.host=host;capture.host_context=context;capture.slot=slot;capture.queue=queue;
    capture.generation=state->room_generation;capture.view_serial=view_serial;capture.draw_serial=draw_serial;capture.epoch=epoch;
    capture.packet.generation=state->room_generation;capture.packet.slot_epoch=epoch;
    capture.packet.view_serial=view_serial;capture.packet.draw_serial=draw_serial;
    capture.system.sp_flg=state->system.sp_flg;
    capture.system.ef_tn[44]=44;capture.system.ef_tn[440]=440;
    const O_WRK *work=&state->effects[slot];
    capture.packet.effect_id=work->id;
    capture.subdraw_count=10u;
    if(work->id==137u) {
        const CAM_WORK *camera=state->ufo_borrow.monitor_camera;
        if(!camera || camera->pers<1820 || camera->pers>14563 ||
           !isfinite(work->xn) || !isfinite(work->yn) || work->xn<1.0f || work->xn>43.0f ||
           work->yn<186.0f || work->yn>266.0f) {
            fprintf(stderr,"Native boundary failure: boundary=effect.monitor137.input caller=bhDraw137 "
                "generation=%llu slot=%u epoch=%llu view=%llu draw=%llu mode=%u pers=%d x=%.5f y=%.5f\n",
                (unsigned long long)state->room_generation,slot,(unsigned long long)epoch,
                (unsigned long long)view_serial,(unsigned long long)draw_serial,
                (unsigned)work->mode0,camera?(int)camera->pers:-1,(double)work->xn,(double)work->yn);
            return -1;
        }
        capture.perspective=camera->pers;
        capture.subdraw_count=32u+(work->xn<22.0f?1u:0u)+(work->yn<226.0f?1u:0u);
    }
    if(work->id==138u) {
        if(work->mode0>11u || !isfinite(work->gpx) || !isfinite(work->gpy) || !isfinite(work->gpz))return -1;
        for(unsigned i=0;i<4u;++i)if((uint8_t)work->hide[i]>3u)return -1;
        for(unsigned i=0;i<3u;++i)if((uint8_t)work->jno[i]>8u)return -1;
        capture.system.ef_tn[441]=441;
        capture.subdraw_count=19u+2u*(work->gpz>0.0f)+(work->gpx>0.0f)+
            (work->gpy>0.0f)+(work->mode0==1u);
    }
    /* Copy only the reached source work fields; the state owner remains authoritative. */
    capture.packet.slot_epoch=epoch;
    capture.matrices[0][0]=capture.matrices[0][5]=capture.matrices[0][10]=capture.matrices[0][15]=1.0f;
    if(!crane_execute(&capture,&state->effects[slot]))return 0;
    fprintf(stderr,"Native boundary failure: boundary=effect.custom2d.draw caller=bhDraw%u "
        "generation=%llu slot=%u epoch=%llu view_serial=%llu draw_serial=%llu subdraw=%u "
        "reason=%s prefix=retained replay=refused\n",(unsigned)state->effects[slot].id,(unsigned long long)state->room_generation,slot,
        (unsigned long long)epoch,(unsigned long long)view_serial,(unsigned long long)draw_serial,
        capture.next_subdraw,capture.reason?capture.reason:"unknown");
    return -1;
}
