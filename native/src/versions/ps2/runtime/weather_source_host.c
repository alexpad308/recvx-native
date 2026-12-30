#include "versions/ps2/runtime/effect_runtime.h"
#include "versions/ps2/runtime/room_resource.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <limits.h>
#include "versions/ps2/runtime/weather_source_host.h"

/* The source ER_WORK payload belongs to an extra work slot in the SAME
 * 512-slot pool. Host storage is separate only because PS2 exp0 is 32-bit.
 * The original callback writes the flag word to release that pool slot. */
typedef struct { uint32_t flags; ER_WORK particles[77]; } WeatherExtra;
_Static_assert(sizeof(ER_WORK)==16, "source ER_WORK layout");
_Static_assert(offsetof(WeatherExtra,particles)==4, "source exp0 payload offset");
enum { WEATHER_DRAWS=4173, WEATHER_PAYLOADS=512 };
typedef union {
    EFF5SNOWRECT header;
    NJS_POINT3 points[100];
} WeatherSnowPayload;
typedef struct {
    WeatherSnowPayload payload[RECVX_EFFECT_INSTANCE_CAPACITY];
    uint16_t header[RECVX_EFFECT_INSTANCE_CAPACITY]; /* Reservation index + 1. */
    uint16_t member[RECVX_EFFECT_INSTANCE_CAPACITY]; /* Emitter index + 1. */
} WeatherSnowWork;
typedef struct {
    uint16_t emitter,work,type;
    float aspect;
} WeatherSnowDraw;
typedef struct {
    WeatherSnowDraw items[RECVX_EFFECT_INSTANCE_CAPACITY/12u];
    unsigned count;
} WeatherSnowQueue;

struct RecvxWeatherState {
    uint64_t generation;
    uint64_t materialization_revision; /* Native validity; never restored. */
    RecvxWeatherSourceSystem system;
    WeatherExtra extra[WEATHER_PAYLOADS];
    uint16_t extra_slot[WEATHER_PAYLOADS];
    WeatherSnowWork snow;
    WeatherSnowQueue snow_queue;
    RecvxEffect3DDraw draws[WEATHER_DRAWS];
    unsigned count;
};
RecvxWeatherSourceSystem *recvx_weather_sys;
RecvxWeatherSourceCamera recvx_weather_cam;
static RecvxWeatherSourceSystem smoke_system;
static RecvxWeatherState *active;
static RecvxEffectInstancePool *active_pool;
static const RecvxRoomCollisionView *active_collision;
static uint32_t *active_random;
static unsigned current_slot;
static int failure;
/* Ordinary source2D draw is isolated from weather's existing world services.
 * These are call-local borrows, cleared before returning to the caller. */
static O_WRK *source_2d_draw_op;
static const RecvxEffectInstance *source_2d_draw_instance;
static RecvxEffect2DDraw *source_2d_draw_output;
static RecvxEffectStoredGidxService source_2d_stored_service;
static void *source_2d_stored_context;
static int source_2d_draw_blend[2],source_2d_draw_filter,source_2d_texture_accepted;
static int source_2d_polygon_started;
static const char *source_2d_draw_reason;
static float translation[3];
static int rotation[3];
static struct {
    const float *view;
    const int *texture_list;
    RecvxEffect3DDraw *output;
    unsigned count,capacity,texture,type;
} snow_draw;

static jmp_buf thunder_escape;
static int thunder_entered;
static uint32_t *thunder_owner;
static RecvxEffectBackgroundSoundService thunder_sound;
static void *thunder_sound_context;
static void thunder_reject(void)
{
    failure=1;
    if(thunder_entered)longjmp(thunder_escape,1);
}
int recvx_weather_thunder_sound(unsigned slot,int number)
{
    if(!thunder_entered || !thunder_sound || thunder_sound(thunder_sound_context,slot,number)) {
        thunder_reject();return -1;
    }
    return 0;
}
int recvx_weather_thunder_random(void)
{
    if(!thunder_entered || !active_random) {thunder_reject();return 0;}
    return recvx_weather_rand();
}
int recvx_weather_thunder_add(int value,int increment)
{
    const int64_t next=(int64_t)value+increment;
    if(next<INT_MIN || next>INT_MAX) {thunder_reject();return value;}
    return (int)next;
}
void recvx_weather_thunder_write(float value)
{
    if(!thunder_entered || !thunder_owner || !isfinite(value) || value<0.0f || value>=4294967296.0f) {
        thunder_reject();return;
    }
    *thunder_owner=(uint32_t)value;
}
static void thunder_control_entered(O_WRK *object)
{
    thunder_entered=1;
    if(!setjmp(thunder_escape))bhEff105(object);
    thunder_entered=0;
}

RecvxWeatherState *recvx_weather_create(void) { return calloc(1,sizeof(RecvxWeatherState)); }
void recvx_weather_destroy(RecvxWeatherState *state) { free(state); }
int recvx_weather_rand(void) {
    if (!active_random) { failure=1; return 0; }
    *active_random=*active_random*1103515245u+12345u;
    return (int)(*active_random&0x7fffffffu);
}
static void source_sincos(int angle,float *s,float *c) {
    const unsigned bits=(unsigned)angle,index=bits&16383u;
    const float low=sinf(0.0000958738f*(float)index);
    const float high=sinf(0.0000958738f*(float)(16383u-index));
    *s=(bits&0x4000u)?high:low; *c=(bits&0x4000u)?-low:high;
    if(bits&0x8000u){*s=-*s;*c=-*c;}
}
float njSin(int angle) {float s,c;source_sincos(angle,&s,&c);return s;}
float njCos(int angle) {float s,c;source_sincos(angle,&s,&c);return c;}
float njFraction(float value) {return value-floorf(value);}

static void project(const RecvxEffectInstance *instance,O_WRK *op) {
    memset(op,0,sizeof(*op));
    op->flg=instance->flags;op->stflg=instance->status_flags;op->mdflg=instance->model_flags;
    op->id=instance->id;op->type=instance->type;
    op->mode0=instance->mode;op->mode1=instance->mode1;
    op->ct0=instance->counters[0];op->ct1=instance->counters[1];
    op->px=instance->position[0];op->py=instance->position[1];op->pz=instance->position[2];
    op->sx=instance->scale[0];op->sy=instance->scale[1];op->sz=instance->scale[2];
    op->sxb=instance->base_scale[0];op->syb=instance->base_scale[1];
    op->xn=instance->source_velocity[0];op->yn=instance->source_velocity[1];op->zn=instance->source_velocity[2];
    op->ax=instance->angle[0];op->ay=instance->angle[1];
    op->az=instance->angle[2];op->spd=instance->source_speed;
    op->lkono=(int)instance->link_node;
    if(instance->id==8u || instance->id==10u || instance->id==119u || instance->id==155u || instance->id==163u ||
       instance->id==176u || instance->id==178u || instance->id==180u || instance->id==188u)
        op->exp0=(unsigned char *)instance->animated_uv;
    op->bank=instance->texture_bank;
    op->ani_ct=instance->texture_animation;op->gidx=instance->texture_global_index;
    op->tex_id=instance->texture_id;op->bl_src=instance->blend_source;op->bl_dst=instance->blend_destination;
    op->pn=instance->polygon_count<=(uint32_t)INT32_MAX?(int)instance->polygon_count:-1;
    op->tvp=op->tv;
    for(unsigned i=0;i<4;++i) {
        op->tv[i].x=instance->quad_position[i][0];op->tv[i].y=instance->quad_position[i][1];op->tv[i].z=instance->quad_position[i][2];
        op->tv[i].u=instance->quad_uv[i][0];op->tv[i].v=instance->quad_uv[i][1];op->tv[i].col=instance->quad_color[i];
    }
}
static void publish(RecvxEffectInstance *instance,const O_WRK *op) {
    instance->flags=op->flg;instance->type=op->type;
    instance->mode=op->mode0;instance->mode1=op->mode1;
    instance->angle[2]=op->az;instance->source_speed=op->spd;
    instance->counters[0]=op->ct0;instance->counters[1]=op->ct1;
    instance->position[0]=op->px;instance->position[1]=op->py;instance->position[2]=op->pz;
    instance->scale[0]=op->sx;instance->scale[1]=op->sy;instance->scale[2]=op->sz;
    instance->base_scale[0]=op->sxb;instance->base_scale[1]=op->syb;
    instance->source_velocity[0]=op->xn;instance->source_velocity[1]=op->yn;instance->source_velocity[2]=op->zn;
    if(instance->id==8u || instance->id==10u || instance->id==119u || instance->id==155u || instance->id==163u ||
       instance->id==176u || instance->id==178u || instance->id==180u || instance->id==188u)
        instance->animated_uv=op->exp0;
    instance->texture_bank=op->bank;
    instance->texture_animation=op->ani_ct;instance->texture_global_index=op->gidx;
    instance->texture_id=op->tex_id;instance->blend_source=(uint8_t)op->bl_src;instance->blend_destination=(uint8_t)op->bl_dst;
    instance->animation_index=(uint8_t)op->ct0;
    for(unsigned i=0;i<4;++i) {
        instance->quad_position[i][0]=op->tv[i].x;instance->quad_position[i][1]=op->tv[i].y;instance->quad_position[i][2]=op->tv[i].z;
        instance->quad_uv[i][0]=op->tv[i].u;instance->quad_uv[i][1]=op->tv[i].v;instance->quad_color[i]=op->tv[i].col;
    }
}
static void release_extra_slots(RecvxWeatherState *state,RecvxEffectInstancePool *pool) {
    for(unsigned i=0;i<WEATHER_PAYLOADS;++i)if(!state->extra[i].flags && state->extra_slot[i]) {
        pool->instances[state->extra_slot[i]-1u].flags=0;state->extra_slot[i]=0;
    }
}
_Static_assert(sizeof(EF_WORK)==0x28, "Pinned pointer-free effect request size");
short recvx_weather_request_angle(int value)
{
    const uint32_t bits=(uint32_t)value&65535u;
    return (short)(bits<=32767u?(int)bits:(int)bits-65536);
}
EF_WORK *recvx_weather_effect_request(void)
{
    /* Weather has a room-bound state; ordinary smoke uses the active source
     * queue generation. The actor service checks reciprocal pool ownership. */
    const uint64_t generation=active && sys==&active->system ? active->generation :
        active_pool && sys==&smoke_system ? active_pool->trs3d_generation : 0;
    EF_WORK *request=active_pool && generation ?
        recvx_actor_effect_request_borrow(active_pool,generation):NULL;
    if(!request) {
        fprintf(stderr,"Native boundary failure: boundary=weather.effect.request-owner "
            "generation=%llu pool_generation=%llu partial_writes=retained replay=refused\n",
            (unsigned long long)generation,
            (unsigned long long)(active_pool?active_pool->actor_slot_generation:0));
        failure=1;
    }
    return request;
}
int bhSetEffectTb(EF_WORK *ef,void *offset,void *link,int link_number) {
    if(offset || link || link_number || !active_pool) {failure=1;return -2;}
    RecvxEffectSpawn spawn={0};
    spawn.flags=ef->flg;spawn.id=ef->id;spawn.type=ef->type;
    spawn.floor=(int16_t)ef->flr_no;spawn.model_version=(uint16_t)ef->mdlver;
    spawn.position[0]=ef->px;spawn.position[1]=ef->py;spawn.position[2]=ef->pz;
    spawn.scale[0]=ef->sx;spawn.scale[1]=ef->sy;spawn.scale[2]=ef->sz;
    spawn.angle_x=(int16_t)ef->ax;spawn.angle_y=(int16_t)ef->ay;
    const int result=recvx_effect_set_table(active_pool,&spawn);
    if(result==-2)failure=1;
    return result;
}
void *bhSetExtraEffectWork(void) {
    if(!active || !active_pool) {failure=1;return NULL;}
    unsigned payload=0;
    for(;payload<WEATHER_PAYLOADS;++payload)if(!active->extra[payload].flags)break;
    if(payload==WEATHER_PAYLOADS){failure=1;return NULL;}
    const int slot=recvx_effect_set_extra_work(active_pool);
    if(slot<0) {if(slot!=-1)failure=1;return NULL;}
    memset(&active->extra[payload],0,sizeof(active->extra[payload]));
    active->extra[payload].flags=2;active->extra_slot[payload]=(uint16_t)(slot+1);
    active_pool->instances[current_slot].weather_extra=(uint16_t)(slot+1);
    return &active->extra[payload];
}
static WeatherSnowPayload *snow_claim(void)
{
    if(!active || !active_pool) {failure=1;return NULL;}
    const int slot=recvx_effect_set_extra_work(active_pool);
    if(slot<0) {if(slot!=-1)failure=1;return NULL;}
    WeatherSnowPayload *work=&active->snow.payload[slot];
    memset(work,0,sizeof(*work));
    active->snow.member[slot]=(uint16_t)(current_slot+1u);
    return work;
}

EFF5SNOWRECT *recvx_weather_snow_header(void)
{
    if(!active || active->snow.header[current_slot]) {failure=1;return NULL;}
    WeatherSnowPayload *work=snow_claim();
    if(!work)return NULL;
    work->header.flg=2;
    const uint16_t token=(uint16_t)(work-active->snow.payload+1);
    active->snow.header[current_slot]=token;
    active_pool->instances[current_slot].weather_extra=token;
    return &work->header;
}

NJS_POINT3 *recvx_weather_snow_points(void)
{
    WeatherSnowPayload *work=snow_claim();
    return work?work->points:NULL;
}

void recvx_weather_snow_release(const void *work)
{
    if(!active || !active_pool || !work) {failure=1;return;}
    const uintptr_t offset=(uintptr_t)work-(uintptr_t)active->snow.payload;
    if(offset>=sizeof(active->snow.payload) || offset%sizeof(WeatherSnowPayload)) {failure=1;return;}
    const unsigned slot=(unsigned)(offset/sizeof(WeatherSnowPayload));
    if(active->snow.member[slot]!=current_slot+1u || active_pool->instances[slot].flags!=2u) {
        failure=1;return;
    }
    active->snow.member[slot]=0;
    active_pool->instances[slot].flags=0;
    if(active->snow.header[current_slot]==slot+1u) {
        active->snow.header[current_slot]=0;
        if(active_pool->instances[current_slot].weather_extra==slot+1u)
            active_pool->instances[current_slot].weather_extra=0;
    }
}

static void snow_retire_inactive(RecvxWeatherState *state,RecvxEffectInstancePool *pool)
{
    for(unsigned slot=0;slot<RECVX_EFFECT_INSTANCE_CAPACITY && !failure;++slot) {
        const unsigned token=state->snow.header[slot];
        const RecvxEffectInstance *instance=&pool->instances[slot];
        if(token && (!(instance->flags&1u) || instance->id!=219u || instance->weather_extra!=token)) {
            current_slot=slot;
            DeleteEff5SnowRect(&state->snow.payload[token-1u].header);
        }
    }
}

ATR_WORK *bhCheckFloorEffect(int floor,float x,float z) {
    static ATR_WORK result;
    if(!active_collision){failure=1;return NULL;}
    for(unsigned i=0;i<active_collision->counts[2];++i) {
        const RecvxRoomCollisionRecord *r=&active_collision->records[2][i];
        if((r->flags&1u) && r->type==3u && r->floor==floor &&
           r->position[0]<=x && r->position[0]+r->extent[0]>=x &&
           r->position[2]<=z && r->position[2]+r->extent[2]>=z) {
            result.type=r->type;result.prm0=r->parameters[0];return &result;
        }
    }
    return NULL;
}
/* These adapters collect world-space draw intent. The PC camera supplies
 * the view projection; it is deliberately not applied a second time here. */
void njPushMatrixEx(void) {memset(translation,0,sizeof(translation));memset(rotation,0,sizeof(rotation));}
void njPopMatrixEx(void) {}
void njColorBlendingMode(int which,int value) {
    if(source_2d_draw_op) {
        if(which<0 || which>1 || value!=(which?6:8)) {
            failure=1;source_2d_draw_reason="blend-owner";return;
        }
        source_2d_draw_blend[which]=value;return;
    }
    if(which<0 || which>1 || (value!=8 && value!=10))failure=1;
}
void njSetMatrix(void *unused,const float *matrix) {(void)matrix;if(unused)failure=1;njPushMatrixEx();}
void njUnitMatrix(void *unused) {if(unused)failure=1;njPushMatrixEx();}
void njTranslateEx(NJS_VECTOR *v) {translation[0]=v->x;translation[1]=v->y;translation[2]=v->z;}
void njRotateEx(int *angle,int order) {if(order)failure=1;memcpy(rotation,angle,sizeof(rotation));}
void njRotateXYZ(void *unused,int x,int y,int z) {if(unused)failure=1;rotation[0]=x;rotation[1]=y;rotation[2]=z;}
void njCalcVector(void *unused,NJS_POINT3 *input,NJS_POINT3 *output) {
    if(unused)failure=1;
    float sx,cx,sy,cy,sz,cz;source_sincos(rotation[0],&sx,&cx);source_sincos(rotation[1],&sy,&cy);source_sincos(rotation[2],&sz,&cz);
    /* Source matrix calls Z,Y,X, hence vectors encounter X,Y,Z. */
    const float x=input->x,y=input->y*cx-input->z*sx,z=input->y*sx+input->z*cx;
    const float xx=x*cy+z*sy,zz=-x*sy+z*cy;
    output->x=xx*cz-y*sz;output->y=xx*sz+y*cz;output->z=zz;
}
void njUnitRotPortion(void *unused) {if(unused)failure=1;memset(rotation,0,sizeof(rotation));}
static RecvxEffect3DDraw *next_draw(void) {
    if(!active || active->count>=WEATHER_DRAWS){failure=1;return NULL;}
    RecvxEffect3DDraw *d=&active->draws[active->count++];memset(d,0,sizeof(*d));
    d->draw_enabled=1;d->blend_source=8;d->blend_destination=10;
    d->color=UINT32_MAX;d->texture_stream=UINT32_MAX;
    d->scale[0]=d->scale[1]=d->scale[2]=1;
    memcpy(d->position,translation,sizeof(translation));return d;
}
void njDrawLine3D(NJS_POINT3COL *line,int count,int flags) {
    if(count!=1 || flags!=0x40 || line->num!=1){failure=1;return;}
    RecvxEffect3DDraw *d=next_draw();if(!d)return;
    d->id=100;d->line=1;d->world_space=1;d->vertex_colors=1;
    for(unsigned i=0;i<2;++i) {
        NJS_POINT3 point;njCalcVector(NULL,&line->p[i],&point);
        d->local_position[i][0]=point.x;d->local_position[i][1]=point.y;d->local_position[i][2]=point.z;
        d->corner_color[i]=line->col[i];
    }
}
void njDrawTexture3DEx(NJS_TEXTURE_VTX *v,int count,int flags) {
    if(count!=4 || flags!=1){failure=1;return;}
    RecvxEffect3DDraw *d=next_draw();if(!d)return;d->id=107;d->vertex_colors=1;
    for(unsigned i=0;i<4;++i) {
        d->local_position[i][0]=v[i].x;d->local_position[i][1]=v[i].y;d->local_position[i][2]=v[i].z;
        d->uv[i][0]=v[i].u;d->uv[i][1]=v[i].v;d->corner_color[i]=v[i].col;
    }
}
void recvx_weather_snow_texture(const int *list,unsigned logical)
{
    if(list!=snow_draw.texture_list || logical!=409u)failure=1;
    else snow_draw.texture=logical;
}

void recvx_weather_snow_view_vector(NJS_VECTOR *v)
{
    const float *view=snow_draw.view;
    const float x=v->x,y=v->y,z=v->z;
    v->x=x*view[0]+y*view[4]+z*view[8];
    v->y=x*view[1]+y*view[5]+z*view[9];
    v->z=x*view[2]+y*view[6]+z*view[10];
}

int recvx_weather_snow_turn(const NJS_POINT3 *p,float aspect)
{
    const float value=(p->z+(p->x+p->y))/aspect;
    if(!isfinite(value) || value>=2147483648.0f || value<-2147483648.0f) {failure=1;return 0;}
    return ((int)value%4)*16384;
}

void recvx_weather_snow_quad(const NJS_TEXTURE_VTX *v,const NJS_POINT3 *center,int roll,int turn)
{
    if(failure || snow_draw.texture!=409u) {failure=1;return;}
    const unsigned index=snow_draw.count++;
    if(!snow_draw.output)return;
    if(index>=snow_draw.capacity) {failure=1;return;}
    RecvxEffect3DDraw *d=&snow_draw.output[index];
    memset(d,0,sizeof(*d));
    d->id=219u;d->type=(uint16_t)snow_draw.type;d->draw_enabled=1;
    d->world_space=1;d->vertex_colors=1;
    d->blend_source=8;d->blend_destination=6;
    d->texture_slot=(uint16_t)snow_draw.texture;d->texture_stream=UINT32_MAX;
    d->color=UINT32_MAX;
    d->scale[0]=d->scale[1]=d->scale[2]=1.0f;
    d->position[0]=center->x;d->position[1]=center->y;d->position[2]=center->z;
    float sr,cr,st,ct;
    source_sincos(roll,&sr,&cr);source_sincos(turn,&st,&ct);
    const float *view=snow_draw.view;
    for(unsigned i=0;i<4u;++i) {
        const float tx=v[i].x*ct+v[i].z*st,tz=-v[i].x*st+v[i].z*ct;
        const float x=tx*cr-v[i].y*sr,y=tx*sr+v[i].y*cr;
        for(unsigned axis=0;axis<3u;++axis)
            d->local_position[i][axis]=x*view[axis*4u]+y*view[axis*4u+1u]+tz*view[axis*4u+2u];
        d->uv[i][0]=v[i].u;d->uv[i][1]=v[i].v;d->corner_color[i]=v[i].col;
    }
}

void njSetTexture(void *list) {if(list!=&sys->ef_tlist)failure=1;}
void njSetTextureNum(int num) {if(num!=sys->ef_tn[32])failure=1;}
void njTextureFilterMode(int filter) {
    if(source_2d_draw_op) {
        if(filter<0 || filter>1) {failure=1;source_2d_draw_reason="filter-owner";return;}
        source_2d_draw_filter=filter;return;
    }
    if(filter)failure=1;
}

/* Source packet stores bit words in float lanes. memcpy preserves their bits
 * without strict-aliasing violations or assuming a PS2 pointer width. */
void recvx_weather_packet_word(float *lane,uint32_t word) {memcpy(lane,&word,sizeof(word));}
static uint32_t source_packet_word(const float *lane) {
    uint32_t word;memcpy(&word,lane,sizeof(word));return word;
}
int recvx_weather_2d_mirror_admit(const O_WRK *op) {
    /* Keep basic source skip gates before the missing mirror-field owner. */
    if(!op || op!=source_2d_draw_op)return 0;
    if((op->flg&0x1000000u) || (op->stflg&0x1000000u) || op->tex_id<0)return 1;
    /* The original body itself consumes op->mdflg40 after this provenance gate. */
    return 1;
}
void Ps2GlobalIndexTexLoad(uint32_t gidx) {
    const RecvxEffectInstance *instance=source_2d_draw_instance;
    if(!source_2d_draw_op || !instance || !source_2d_stored_service ||
       !source_2d_stored_service(source_2d_stored_context,gidx,
            instance->room_texture_stream,instance->texture_gidx_slot)) {
        failure=1;source_2d_draw_reason="stored-gidx-generation-list";return;
    }
    source_2d_texture_accepted=1;
}
int recvx_weather_2d_polygon_admit(const NJS_TEXTURE_VTX *polygon,int count,int flag) {
    if(!source_2d_draw_op || polygon!=source_2d_draw_op->tv || count!=4 ||
       flag!=1 || !source_2d_texture_accepted) {
        source_2d_draw_reason="inline-quad-count-or-texture";return 0;
    }
    /* Value checks belong to the reached primitive consumer, after the
     * source loop has retained every preceding polygon Z write. */
    source_2d_polygon_started=1;return 1;
}
void Ps2AddPrim2D(uint64_t primitive,float packet[][4],int count) {
    /* This checked consumer receives the full source packet, after source Z
     * writes. OT/GS device execution remains a separate renderer boundary. */
    if(!source_2d_draw_op || !source_2d_draw_instance || !source_2d_draw_output ||
       !source_2d_texture_accepted || primitive!=UINT64_C(0x2E000000000000) || count!=4 ||
       source_2d_draw_filter<0 || source_2d_draw_filter>1 ||
       source_2d_draw_blend[0]!=8 || source_2d_draw_blend[1]!=6) {
        failure=1;source_2d_draw_reason="primitive-material-owner";return;
    }
    for(unsigned i=0;i<4u;++i) {
        const NJS_TEXTURE_VTX *v=&source_2d_draw_op->tv[i];
        if(!isfinite(v->x) || !isfinite(v->y) || !isfinite(v->z) ||
           !isfinite(v->u) || !isfinite(v->v)) {
            failure=1;source_2d_draw_reason="polygon-finite";return;
        }
        const float *rgba=packet[i*3u+1u];
        const unsigned shifts[4]={16u,8u,0u,24u};
        for(unsigned channel=0;channel<4u;++channel)
            if(source_packet_word(&rgba[channel])!=(((v->col>>shifts[channel])&255u)+1u)/2u) {
                failure=1;source_2d_draw_reason="packet-color-contract";return;
            }
        if(!isfinite(packet[i*3u+2u][0]) || !isfinite(packet[i*3u+2u][1]) ||
           !isfinite(packet[i*3u+2u][2])) {
            failure=1;source_2d_draw_reason="packet-coordinate-finite";return;
        }
    }
    RecvxEffect2DDraw *draw=source_2d_draw_output;
    draw->source_primitive=primitive;
    draw->source_packet_last_z=packet[3u*3u+2u][2];
    for(unsigned i=0;i<4u;++i) {
        const NJS_TEXTURE_VTX *v=&source_2d_draw_op->tv[i];
        draw->position[i][0]=packet[i*3u+2u][0]-1728.0f;
        draw->position[i][1]=packet[i*3u+2u][1]-1808.0f;
        draw->position[i][2]=v->z; /* Source Z; no invented normalized GS depth. */
        draw->uv[i][0]=packet[i*3u][0];draw->uv[i][1]=packet[i*3u][1];
        draw->corner_color[i]=v->col;
    }
    draw->texture_stream=source_2d_draw_instance->room_texture_stream;
    draw->texture_slot=source_2d_draw_instance->texture_gidx_slot;
    draw->blend_source=(uint8_t)source_2d_draw_blend[0];
    draw->blend_destination=(uint8_t)source_2d_draw_blend[1];
    draw->source_filter=(uint8_t)source_2d_draw_filter;draw->draw_enabled=1;
}

int recvx_weather_smoke_frame_valid(unsigned type,int frame);

int recvx_weather_uv_admit(const O_WRK *op,const UV_WORK *table,size_t count) {
    return op && op->exp0==(const unsigned char *)table && op->ct0>=0 &&
        (size_t)op->ct0<count;
}
int recvx_weather_random_available(void) { return active_random!=NULL; }
int recvx_weather_cadence_admit(float value) {
    const double cadence=trunc((double)value);
    /* The source immediately decrements the converted value. */
    return isfinite(cadence) && cadence>=-2147483647.0 && cadence<=2147483647.0;
}
int recvx_weather_source_failed(void) { return failure; }
void recvx_weather_source_reject(void) { failure=1; }

/* bhGetGidx is a checked host service, not a second adopted source body.
 * The Monitor borrow resolves an actual live TEXMEMLIST entry. On refusal,
 * return the old value and stop the caller after its assignment/prefix. */
static RecvxEffectGidxService source_gidx;
static void *source_gidx_context;
static uint32_t source_2d_stream,source_2d_slot;
static RecvxEffectInstancePool *source_2d_pool;
unsigned int bhGetGidx(O_WRK *op) {
    uint32_t gidx=op->gidx,stream=UINT32_MAX,slot=0;
    if(!source_gidx || !source_gidx(source_gidx_context,op->tex_id,op->ani_ct,
            op->stflg,&gidx,&stream,&slot)) {
        failure=1;return op->gidx;
    }
    source_2d_stream=stream;source_2d_slot=slot;return gidx;
}
int recvx_weather_2d_queue_admit(const O_WRK *op) {
    if(!op || !source_2d_pool || sys!=&smoke_system ||
       sys->ef_trs2dn<0 || sys->ef_trs2dn>=512 ||
       source_2d_pool->trs2d_count>=RECVX_EFFECT_INSTANCE_CAPACITY)return 0;
    for(unsigned i=0;i<4;++i) {
        const NJS_TEXTURE_VTX *v=&op->tv[i];
        if(!isfinite(v->x) || !isfinite(v->y) || !isfinite(v->z) ||
           !isfinite(v->u) || !isfinite(v->v))return 0;
    }
    return 1;
}
/* Only the current call borrows an O_WRK pointer. The retained queue owns
 * stable pool indices and resolves live work again at source draw time. */
static RecvxEffectInstancePool *source_bg_pool;
int recvx_weather_bg_queue_admit(const O_WRK *op) {
    return op && source_bg_pool && sys==&smoke_system &&
        sys->ef_opqn>=0 && sys->ef_opqn<512 &&
        source_bg_pool->bg_opaque_count<RECVX_EFFECT_INSTANCE_CAPACITY;
}
static int bg_source_required(const RecvxEffectInstancePool *pool,unsigned slot,
    const RecvxEffectInstance *instance,const char *reason) {
    fprintf(stderr,"Effect boundary=effect.bg.source caller=bhControlEffect/bhEffBG "
        "slot=%u generation=%llu mode=%u mode1=%u queue=%u reason=%s "
        "partial_writes=retained replay=refused\n",slot,
        (unsigned long long)pool->bg_opaque_generation,(unsigned)instance->mode,
        (unsigned)instance->mode1,pool->bg_opaque_count,reason);
    return -2;
}
int recvx_effect_source_bg(RecvxEffectInstancePool *pool,unsigned slot) {
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if(instance->id<93u || instance->id>99u)return -2;
    if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return bg_source_required(pool,slot,instance,"authoritative-work-owner");
    /* Original bhControlEffect resolves flag0x80 links before dispatch.
     * Reject here before mode0 could overwrite that missing dependency. */
    if(instance->flags&0x80u)
        return bg_source_required(pool,slot,instance,"linked-prepass-owner");
    if(!pool->bg_opaque_generation || pool->bg_opaque_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return bg_source_required(pool,slot,instance,"queue-generation-owner");
    if(recvx_weather_sys || source_bg_pool)
        return bg_source_required(pool,slot,instance,"source-borrow-owner");
    O_WRK op;project(instance,&op);
    recvx_weather_sys=&smoke_system;source_bg_pool=pool;
    smoke_system.ef_opqn=0;smoke_system.ef_opq[0]=NULL;failure=0;
    bhEffBG(&op);
    publish(instance,&op); /* Reached queue refusal retains the mode0 prefix. */
    instance->color=instance->quad_color[0];
    if(smoke_system.ef_opqn) {
        if(smoke_system.ef_opqn!=1 || smoke_system.ef_opq[0]!=&op ||
           pool->bg_opaque_count>=RECVX_EFFECT_INSTANCE_CAPACITY)failure=1;
        else pool->bg_opaque_slots[pool->bg_opaque_count++]=(uint16_t)slot;
    }
    /* No projected stack pointer or copied work survives this call. Other
     * mode values are source no-ops, without a fabricated invalid-mode error. */
    smoke_system.ef_opqn=0;smoke_system.ef_opq[0]=NULL;
    source_bg_pool=NULL;recvx_weather_sys=NULL;
    return failure?bg_source_required(pool,slot,instance,"queue-capacity-or-token"):0;
}

static int two_d_source_required(const RecvxEffectInstancePool *pool,unsigned slot,
    const RecvxEffectInstance *instance,const char *reason) {
    fprintf(stderr,"Effect boundary=effect.2d.source caller=bhControlEffect/%s "
        "id=%u slot=%u generation=%llu mode=%u mode1=%u queue=%u texture=%d animation=%d gidx=%u reason=%s "
        "partial_writes=retained replay=refused\n",instance->id==26u?"bhEff026":"bhEff2D",
        (unsigned)instance->id,slot,
        (unsigned long long)pool->trs2d_generation,(unsigned)instance->mode,
        (unsigned)instance->mode1,pool->trs2d_count,instance->texture_id,
        instance->texture_animation,instance->texture_global_index,reason);
    return -2;
}
int recvx_weather_gas_spawn(void) {
    if(!source_2d_pool || !active_random){failure=1;return -2;}
    RecvxEffectSpawn spawn={0};spawn.flags=1;spawn.id=26;
    spawn.scale[0]=spawn.scale[1]=spawn.scale[2]=1;
    const int result=recvx_effect_set_table(source_2d_pool,&spawn);
    if(result==-2)failure=1;
    return result;
}
int recvx_effect_source_gas(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t *random_state,RecvxEffectGidxService service,void *context) {
    if(active_random || !random_state)return -2;
    active_random=random_state;
    const int result=recvx_effect_source_2d(pool,slot,service,context);
    active_random=NULL;return result;
}
int recvx_effect_source_2d(RecvxEffectInstancePool *pool,unsigned slot,
    RecvxEffectGidxService service,void *context) {
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY || (pool->instances[slot].id!=20u && pool->instances[slot].id!=26u))return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return two_d_source_required(pool,slot,instance,"authoritative-work-owner");
    /* bhControlEffect resolves links before the controller overwrites fields. */
    if(instance->flags&0x80u)
        return two_d_source_required(pool,slot,instance,"linked-prepass-owner");
    if(!pool->trs2d_generation || pool->trs2d_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return two_d_source_required(pool,slot,instance,"queue-generation-owner");
    if(recvx_weather_sys || source_2d_pool || source_bg_pool)
        return two_d_source_required(pool,slot,instance,"source-borrow-owner");
    O_WRK op;project(instance,&op);
    recvx_weather_sys=&smoke_system;source_2d_pool=pool;
    smoke_system.ef_trs2dn=0;smoke_system.ef_trs2d[0]=NULL;failure=0;
    source_gidx=service;source_gidx_context=context;source_2d_stream=instance->room_texture_stream;
    source_2d_slot=instance->texture_gidx_slot;
    if(op.id==26u)bhEff026(&op);else bhEff2D(&op);
    publish(instance,&op); /* Failure retains original writes, never replay. */
    instance->room_texture_stream=source_2d_stream;
    instance->texture_gidx_slot=source_2d_slot;
    instance->color=instance->quad_color[0];
    if(smoke_system.ef_trs2dn) {
        if(smoke_system.ef_trs2dn!=1 || smoke_system.ef_trs2d[0]!=&op ||
           pool->trs2d_count>=RECVX_EFFECT_INSTANCE_CAPACITY)failure=1;
        else pool->trs2d_slots[pool->trs2d_count++]=(uint16_t)slot;
    }
    /* Retain actual slot order, never a projected pointer or work copy. */
    smoke_system.ef_trs2dn=0;smoke_system.ef_trs2d[0]=NULL;
    source_gidx=NULL;source_gidx_context=NULL;source_2d_pool=NULL;recvx_weather_sys=NULL;
    return failure?two_d_source_required(pool,slot,instance,"gidx-geometry-capacity-or-token"):0;
}

static int two_d_draw_required(const RecvxEffectInstancePool *pool,unsigned slot,
    const RecvxEffectInstance *instance,const char *reason) {
    fprintf(stderr,"Effect boundary=effect.2d.draw.source caller=bhDrawTrsEffect2D/njDrawTextureSub "
        "slot=%u generation=%llu id=%u owner=%u queue=%u texture=%d gidx=%u "
        "stream=%u list_slot=%u reason=%s partial_writes=retained replay=refused\n",
        slot,(unsigned long long)pool->trs2d_generation,(unsigned)instance->id,
        (unsigned)instance->native_owner,pool->trs2d_count,instance->texture_id,
        instance->texture_global_index,instance->room_texture_stream,instance->texture_gidx_slot,reason);
    return -2;
}
int recvx_effect_source_2d_draw(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t game_flags,RecvxEffect2DDraw *draw,RecvxEffectStoredGidxService service,void *context) {
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY || !draw)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    memset(draw,0,sizeof(*draw));
    if(!pool->trs2d_generation || pool->trs2d_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return two_d_draw_required(pool,slot,instance,"queue-generation-owner");
    unsigned at=0;for(;at<pool->trs2d_count;++at)if(pool->trs2d_slots[at]==slot)break;
    if(at==pool->trs2d_count)return two_d_draw_required(pool,slot,instance,"retained-queue-slot");
    /* A retained source pointer observes live skip fields before the draw
     * needs a supported family owner. Do not add an allocation-bit gate. */
    if((instance->flags&0x1000000u) || (instance->status_flags&0x1000000u) ||
       instance->texture_id<0)return 0;
    if((instance->id!=20u && instance->id!=26u) || instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return two_d_draw_required(pool,slot,instance,"authoritative-work-owner");
    if(recvx_weather_sys || source_2d_pool || source_bg_pool || source_2d_draw_op)
        return two_d_draw_required(pool,slot,instance,"source-borrow-owner");
    O_WRK op;project(instance,&op);O_WRK *token=&op;
    source_2d_draw_op=&op;source_2d_draw_instance=instance;source_2d_draw_output=draw;
    source_2d_stored_service=service;source_2d_stored_context=context;
    source_2d_draw_blend[0]=source_2d_draw_blend[1]=-1;source_2d_draw_filter=-1;
    source_2d_texture_accepted=0;source_2d_polygon_started=0;source_2d_draw_reason=NULL;failure=0;
    recvx_weather_sys=&smoke_system;smoke_system.gm_flg=game_flags;
    bhDrawTrsEffect2D(&token,1);
    /* Only the source-mutated Z fields return to the authoritative work.
     * A later primitive refusal retains these writes without controller publish. */
    if(source_2d_polygon_started)for(unsigned i=0;i<4u;++i)
        if(instance->quad_position[i][2]<1.0f)instance->quad_position[i][2]=op.tv[i].z;
    const int failed=failure;const char *reason=source_2d_draw_reason;
    source_2d_draw_op=NULL;source_2d_draw_instance=NULL;source_2d_draw_output=NULL;
    source_2d_stored_service=NULL;source_2d_stored_context=NULL;
    source_2d_texture_accepted=0;source_2d_polygon_started=0;source_2d_draw_reason=NULL;
    source_2d_draw_blend[0]=source_2d_draw_blend[1]=-1;source_2d_draw_filter=-1;
    smoke_system.gm_flg=0;recvx_weather_sys=NULL;failure=0;
    return failed?two_d_draw_required(pool,slot,instance,reason?reason:"source-service"):0;
}

/* Only a reached unbounded producer needs admission. Bounded original
 * producers retain their own ef_trsn<512 branch and natural full-queue skip. */
static RecvxEffectInstancePool *source_trs_pool;
int recvx_weather_trs_queue_admit(const O_WRK *op) {
    return op && source_trs_pool && sys==&smoke_system &&
        sys->ef_trsn>=0 && sys->ef_trsn<512 &&
        (unsigned)sys->ef_trsn==source_trs_pool->trs3d_count;
}
static int trs_source_required(const RecvxEffectInstancePool *pool,unsigned slot,
    const RecvxEffectInstance *instance,const char *reason) {
    fprintf(stderr,"Effect boundary=effect.trs.source caller=bhControlEffect/bhEff%03u "
        "slot=%u generation=%llu owner=%u flags=0x%08x mode=%u mode1=%u "
        "ct0=%d ct1=%d queue=%u parent_kind=%u parent_index=%u node=%u parent_generation=%llu parent_epoch=%llu reason=%s partial_writes=retained replay=refused\n",
        (unsigned)instance->id,slot,(unsigned long long)pool->trs3d_generation,
        (unsigned)instance->native_owner,instance->flags,(unsigned)instance->mode,
        (unsigned)instance->mode1,instance->counters[0],instance->counters[1],
        pool->trs3d_count,instance->link_kind,instance->link_index,instance->link_node,
        (unsigned long long)instance->link_room_generation,
        (unsigned long long)instance->link_slot_generation,reason);
    return -2;
}
static int trs_linked_position(RecvxEffectInstancePool *pool,unsigned slot,
    RecvxEffectInstance *instance,RecvxEffectParentService parent_service,void *parent_context)
{
    if(instance->flags&0x80u) {
        uint32_t parent_flags=0;float parent[16];
        if(!parent_service || parent_service(parent_context,pool->trs3d_generation,
                instance,0,&parent_flags,NULL))
            return trs_source_required(pool,slot,instance,"linked-parent-scalar-owner");
        /* Original inactive parent retains position and still runs controller. */
        if(parent_flags&1u) {
            if(parent_service(parent_context,pool->trs3d_generation,instance,1,NULL,parent))
                return trs_source_required(pool,slot,instance,"linked-parent-joint-owner");
            for(unsigned axis=0;axis<3u;++axis) {
                const float value=parent[axis]*instance->link_offset[0]+
                    parent[4u+axis]*instance->link_offset[1]+
                    parent[8u+axis]*instance->link_offset[2]+parent[12u+axis];
                if(!isfinite(value))return trs_source_required(pool,slot,instance,"linked-position-numeric");
                instance->position[axis]=value;
            }
        }
    }
    return 0;
}

/* bhEff008 has no RNG or external work. exp0 is the retained native static
 * table selected by source initialization, including its type2 transition. */
int recvx_effect_source_flame(RecvxEffectInstancePool *pool,unsigned slot,
    RecvxEffectParentService parent_service,void *parent_context)
{
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if(instance->id!=8u || instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return trs_source_required(pool,slot,instance,"flame-authoritative-work-owner");
    if(trs_linked_position(pool,slot,instance,parent_service,parent_context))return -2;
    if(active_pool || recvx_weather_sys || source_trs_pool ||
       !pool->trs3d_generation || pool->trs3d_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return trs_source_required(pool,slot,instance,"flame-borrow-or-queue-owner");
    O_WRK op;project(instance,&op);
    const unsigned queued=pool->trs3d_count;
    recvx_weather_sys=&smoke_system;source_trs_pool=pool;failure=0;
    smoke_system.ef_trsn=(int)queued;
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    bhEff008(&op);
    publish(instance,&op); /* Keep every accepted write before reached refusal. */
    int enqueued=0;
    if(smoke_system.ef_trsn!=(int)queued) {
        if(queued>=RECVX_EFFECT_INSTANCE_CAPACITY || smoke_system.ef_trsn!=(int)queued+1 ||
           smoke_system.ef_trs[queued]!=&op)failure=1;
        else {pool->trs3d_slots[pool->trs3d_count++]=(uint16_t)slot;enqueued=1;}
    }
    instance->draw_enabled=(uint8_t)(enqueued && (op.flg&1u));
    instance->color=instance->quad_color[0];
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    smoke_system.ef_trsn=0;source_trs_pool=NULL;recvx_weather_sys=NULL;
    const int failed=failure;failure=0;
    return failed?trs_source_required(pool,slot,instance,"flame-uv-arithmetic-or-token"):0;
}

/* Complete original010/103/119/222/223 share the live NONE slot and existing
 * SYS.ef request. All borrows and matrix service state end with this call. */
static RecvxEffectScratchService particle_scratch_service;
static void *particle_scratch_context;
static RecvxRoomEquipmentEffectFields particle_fields;
static O_WRK *particle_op;
static float particle_matrix[9];
static unsigned particle_depth,particle_rotation_stage;
RecvxRoomEquipmentEffectFields *recvx_particle_fields(void)
{
    if(!particle_op || particle_op->id!=222u || !active_pool ||
       !particle_scratch_service ||
       particle_scratch_service(particle_scratch_context,&particle_fields)) {
        failure=1;return NULL;
    }
    return &particle_fields;
}
int recvx_particle_allocate(const RecvxRoomEquipmentEffectFields *fields)
{
    if(fields!=&particle_fields || !particle_op || !active_pool ||
       *fields->id!=223u) {
        failure=1;return -2;
    }
    RecvxEffectSpawn spawn={0};
    spawn.flags=*fields->flags;spawn.id=*fields->id;spawn.type=*fields->type;
    spawn.model_version=*fields->model_version;spawn.floor=*fields->floor;
    spawn.angle_x=*fields->angle_x;spawn.angle_y=*fields->angle_y;
    for(unsigned axis=0;axis<3u;++axis) {
        spawn.position[axis]=*fields->position[axis];spawn.scale[axis]=*fields->scale[axis];
    }
    const int result=recvx_effect_set_table(active_pool,&spawn);
    if(result==-2) {failure=1;return -2;}
    /* Original ignores a full pool and still resets the emitter's cadence. */
    return 0;
}
/* 103 reaches this borrow only after its original RNG/cadence branch. */
RecvxRoomEquipmentEffectFields *recvx_steam_fields(void)
{
    if(!particle_op || particle_op->id!=103u || !active_pool ||
       !particle_scratch_service ||
       particle_scratch_service(particle_scratch_context,&particle_fields)) {
        failure=1;return NULL;
    }
    return &particle_fields;
}
int recvx_steam_allocate(const RecvxRoomEquipmentEffectFields *fields)
{
    if(fields!=&particle_fields || !particle_op || particle_op->id!=103u || !active_pool ||
       !((particle_op->type==0u && *fields->id==10u && *fields->type==1u) ||
         (particle_op->type==1u && *fields->id==119u && *fields->type==0u) ||
         (particle_op->type==2u && *fields->id==119u && *fields->type==1u))) {
        failure=1;return -2;
    }
    RecvxEffectSpawn spawn={0};
    spawn.flags=*fields->flags;spawn.id=*fields->id;spawn.type=*fields->type;
    spawn.floor=*fields->floor;spawn.model_version=*fields->model_version;
    spawn.angle_x=*fields->angle_x;spawn.angle_y=*fields->angle_y;
    for(unsigned axis=0;axis<3u;++axis) {
        spawn.position[axis]=*fields->position[axis];spawn.scale[axis]=*fields->scale[axis];
    }
    const int result=recvx_effect_set_table(active_pool,&spawn);
    if(result==-2){failure=1;return -2;}
    return 0; /* Original ignores -1 full pool; scratch/RNG/cadence persist. */
}
int recvx_steam_angle_y(int angle,int delta)
{
    /* EF_WORK.ay keeps the low signed16 bits. Avoid host narrowing ambiguity. */
    const uint32_t bits=((uint32_t)angle+(uint32_t)delta)&65535u;
    return bits<32768u?(int)bits:(int)bits-65536;
}
int recvx_steam_i32_add(int angle,int delta)
{
    /* Source ct1/ct2 are signed32 accumulators. EE add wraps; sine reads low16. */
    const uint32_t bits=(uint32_t)angle+(uint32_t)delta;
    return bits<=INT32_MAX?(int)bits:(int)((int64_t)bits-INT64_C(4294967296));
}
int recvx_steam_uv_admit(const O_WRK *op,const UV_WORK *table,size_t count)
{
    if(!op || !table || op->ct0<0)return 0;
    size_t first=0;
    if(op->exp0==(const unsigned char *)table)first=0;
    else if(op->id==119u && count>5u &&
            op->exp0==(const unsigned char *)(table+5u))first=5u;
    else return 0;
    return (size_t)op->ct0<count-first;
}
int recvx_particle_assign_int(float value,int *destination)
{
    const double integer=trunc((double)value);
    if(!particle_op || !destination || !isfinite(value) ||
       integer<-2147483648.0 || integer>2147483647.0) {failure=1;return -2;}
    *destination=(int)value;return 0;
}
int recvx_particle_alpha_admit(const O_WRK *op)
{
    if(op!=particle_op || !op || !op->ct1)return 0;
    const int64_t numerator=(int64_t)op->ct0*255;
    if(numerator<INT32_MIN || numerator>INT32_MAX ||
       (numerator==INT32_MIN && op->ct1==-1))return 0;
    const int64_t alpha=255-numerator/op->ct1;
    return alpha>=INT32_MIN && alpha<=INT32_MAX;
}
void recvx_particle_push(void)
{
    if(!particle_op || particle_op->id!=223u || particle_depth) {failure=1;return;}
    particle_depth=1;particle_rotation_stage=0;
}
void recvx_particle_unit(void)
{
    if(particle_depth!=1u || particle_rotation_stage) {failure=1;return;}
    memset(particle_matrix,0,sizeof(particle_matrix));
    particle_matrix[0]=particle_matrix[4]=particle_matrix[8]=1.0f;
    particle_rotation_stage=1;
}
static void particle_axis(unsigned axis,int angle,unsigned expected)
{
    if(particle_depth!=1u || particle_rotation_stage!=expected) {failure=1;return;}
    float s,c;source_sincos(angle,&s,&c);
    const unsigned a=axis==0u?1u:0u,b=axis==2u?1u:2u;
    /* Same post-multiply column operations as the original Ninja service.
     * Rx then Rz means a vector encounters Z then X. No Euler reordering. */
    for(unsigned row=0;row<3u;++row) {
        const float x=particle_matrix[a*3u+row],y=particle_matrix[b*3u+row];
        particle_matrix[a*3u+row]=x*c+y*s;
        particle_matrix[b*3u+row]=-x*s+y*c;
    }
    ++particle_rotation_stage;
}
void recvx_particle_rotate_x(int angle) {particle_axis(0u,angle,1u);}
void recvx_particle_rotate_z(int angle) {particle_axis(2u,angle,2u);}
void recvx_particle_point(O_WRK *op)
{
    if(op!=particle_op || particle_depth!=1u || particle_rotation_stage!=3u) {failure=1;return;}
    const float input[3]={op->xn,op->yn,op->zn};
    float output[3];
    for(unsigned row=0;row<3u;++row) {
        output[row]=particle_matrix[row]*input[0]+particle_matrix[3u+row]*input[1]+
            particle_matrix[6u+row]*input[2];
        if(!isfinite(output[row])) {failure=1;return;}
    }
    op->xn=output[0];op->yn=output[1];op->zn=output[2];
    particle_rotation_stage=4;
}
void recvx_particle_pop(void)
{
    if(particle_depth!=1u || particle_rotation_stage!=4u) {failure=1;return;}
    particle_depth=0;particle_rotation_stage=0;
}
int recvx_effect_source_particle(RecvxEffectInstancePool *pool,unsigned slot,uint32_t *random_state,
    RecvxEffectScratchService scratch_service,void *scratch_context)
{
    if(!pool || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if((instance->id!=10u && instance->id!=103u && instance->id!=119u &&
        instance->id!=222u && instance->id!=223u) ||
       instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return trs_source_required(pool,slot,instance,"particle-authoritative-work-owner");
    if(instance->flags&0x80u)
        return trs_source_required(pool,slot,instance,"particle-linked-prepass-owner");
    if(active_pool || recvx_weather_sys || particle_op || source_trs_pool ||
       !pool->trs3d_generation || pool->trs3d_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return trs_source_required(pool,slot,instance,"particle-borrow-or-queue-owner");
    O_WRK op;project(instance,&op);
    op.ct2=instance->counters[2];op.ct3=instance->counters[3];op.spd=instance->source_speed;
    op.az=instance->angle[2];op.gpy=instance->source_ground_y;
    const unsigned queued=pool->trs3d_count;
    active_pool=pool;active_random=random_state;recvx_weather_sys=&smoke_system;
    particle_scratch_service=scratch_service;particle_scratch_context=scratch_context;particle_op=&op;particle_depth=particle_rotation_stage=0;failure=0;
    source_trs_pool=pool;
    smoke_system.ef_trsn=(int)queued;
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    if(instance->id==10u)bhEff010(&op);
    else if(instance->id==103u)bhEff103(&op);
    else if(instance->id==119u)bhEff119(&op);
    else if(instance->id==222u)bhEff222(&op);else bhEff223(&op);
    publish(instance,&op); /* Preserve accepted source prefix even on refusal. */
    instance->counters[2]=op.ct2;instance->counters[3]=op.ct3;instance->source_speed=op.spd;
    instance->source_ground_y=op.gpy;
    instance->angle[0]=op.ax;instance->angle[1]=op.ay;instance->angle[2]=op.az;
    int enqueued=0;
    if(smoke_system.ef_trsn!=(int)queued) {
        if(queued>=RECVX_EFFECT_INSTANCE_CAPACITY || smoke_system.ef_trsn!=(int)queued+1 ||
           smoke_system.ef_trs[queued]!=&op)failure=1;
        else {pool->trs3d_slots[pool->trs3d_count++]=(uint16_t)slot;enqueued=1;}
    }
    instance->draw_enabled=(uint8_t)(enqueued && (op.flg&1u));
    if(instance->id==10u || instance->id==119u || instance->id==223u)instance->color=instance->quad_color[0];
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    smoke_system.ef_trsn=0;source_trs_pool=NULL;active_pool=NULL;active_random=NULL;recvx_weather_sys=NULL;
    particle_scratch_service=NULL;particle_scratch_context=NULL;particle_op=NULL;memset(&particle_fields,0,sizeof(particle_fields));
    particle_depth=particle_rotation_stage=0;memset(particle_matrix,0,sizeof(particle_matrix));
    const int failed=failure;failure=0;
    return failed?trs_source_required(pool,slot,instance,"particle-service-arithmetic-or-token"):0;
}

int recvx_effect_source_thunder(RecvxEffectInstancePool *pool,unsigned slot,
    uint32_t *random_state,uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *context)
{
    if(!pool || slot>=512u || active_pool || thunder_entered)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if(instance->id!=105u || instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)return -2;
    O_WRK object;project(instance,&object);
    object.mode2=instance->mode2;object.ct2=instance->counters[2];
    active_pool=pool;active_random=random_state;thunder_owner=thunder;
    thunder_sound=sound;thunder_sound_context=context;failure=0;
    thunder_control_entered(&object);
    /* Original effect work and SYS writes survive a later service refusal. */
    publish(instance,&object);instance->mode2=object.mode2;instance->counters[2]=object.ct2;
    instance->draw_enabled=0; /* Original105 never enqueues a draw. */
    active_pool=NULL;active_random=NULL;thunder_owner=NULL;
    thunder_sound=NULL;thunder_sound_context=NULL;
    const int failed=failure;failure=0;
    return failed?trs_source_required(pool,slot,instance,"thunder-sound-rng-or-scalar-owner"):0;
}


/* Original145/146 use the same source effect walk and SYS.ef request as smoke.
 * Borrowed head matrix is consumed only at the reached Init statement. */
static O_WRK *eye_op;
static RecvxEffectInstance *eye_instance;
static RecvxEffectParentService eye_parent;
static void *eye_parent_context;
int recvx_eye_parent_matrix(O_WRK *op)
{
    if(op!=eye_op || !eye_instance || !active_pool) {failure=1;return -2;}
    if(eye_instance->link_kind) {
        if(!eye_parent || eye_parent(eye_parent_context,active_pool->trs3d_generation,
                eye_instance,1,NULL,op->mtx[0])) {failure=1;return -2;}
    }
    for(unsigned i=0;i<16u;++i)if(!isfinite(op->mtx[0][i])) {failure=1;return -2;}
    /* Original asinf consumes this element after a successful allocation. */
    return 0;
}
void recvx_eye_point(const float *matrix,const NJS_POINT3 *point,float *output)
{
    if(!eye_op || matrix!=eye_op->mtx[0] || !point || !output) {failure=1;return;}
    const float input[3]={point->x,point->y,point->z};
    for(unsigned axis=0;axis<3u;++axis) {
        const float value=matrix[axis]*input[0]+matrix[4u+axis]*input[1]+
            matrix[8u+axis]*input[2]+matrix[12u+axis];
        if(!isfinite(value)) {failure=1;return;}
        output[axis]=value;
    }
}
RecvxEffectInstance *recvx_eye_child(int slot)
{
    if(slot==-1)return NULL; /* Original full pool: no valid child to modify. */
    if(!active_pool || !eye_op || slot<0 || slot>=512 ||
       active_pool->instances[slot].id!=146u ||
       eye_op->mtx[0][2]<-1.0f || eye_op->mtx[0][2]>1.0f) {
        failure=1;return NULL;
    }
    return &active_pool->instances[slot];
}
int recvx_effect_source_eye(RecvxEffectInstancePool *pool,unsigned slot,
    RecvxEffectParentService parent_service,void *parent_context)
{
    if(!pool || slot>=512u)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if((instance->id!=145u && instance->id!=146u) ||
       instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE || active_pool ||
       recvx_weather_sys || source_trs_pool || eye_op || !pool->trs3d_generation ||
       pool->trs3d_count>512u)
        return trs_source_required(pool,slot,instance,"eye-work-or-queue-owner");
    /* Shared bhControlEffect linked-position prefix precedes the controller.
     * The emitter later rereads the joint matrix independently of parent live. */
    if(trs_linked_position(pool,slot,instance,parent_service,parent_context))return -2;
    O_WRK op;project(instance,&op);
    op.mode2=instance->mode2;op.ct2=instance->counters[2];op.ct3=instance->counters[3];
    memcpy(op.mtx[0],instance->matrix,sizeof(instance->matrix));
    const unsigned queued=pool->trs3d_count;
    active_pool=pool;recvx_weather_sys=&smoke_system;source_trs_pool=pool;
    eye_op=&op;eye_instance=instance;eye_parent=parent_service;eye_parent_context=parent_context;failure=0;
    smoke_system.ef_trsn=(int)queued;
    if(queued<512u)smoke_system.ef_trs[queued]=NULL;
    if(instance->id==145u)bhEff145(&op);else bhEff_Sub146(&op);
    publish(instance,&op);
    instance->status_flags=op.stflg;instance->mode2=op.mode2;
    instance->counters[2]=op.ct2;instance->counters[3]=op.ct3;
    memcpy(instance->matrix,op.mtx[0],sizeof(instance->matrix));
    int enqueued=0;
    if(smoke_system.ef_trsn!=(int)queued) {
        if(queued>=512u || smoke_system.ef_trsn!=(int)queued+1 || smoke_system.ef_trs[queued]!=&op)failure=1;
        else {pool->trs3d_slots[pool->trs3d_count++]=(uint16_t)slot;enqueued=1;}
    }
    /* Sub146 deliberately enqueues before clearing flg. Retained queue owns
     * its final frame even when the allocation is already retired. */
    instance->draw_enabled=(uint8_t)enqueued;instance->color=instance->quad_color[0];
    if(queued<512u)smoke_system.ef_trs[queued]=NULL;
    smoke_system.ef_trsn=0;source_trs_pool=NULL;active_pool=NULL;recvx_weather_sys=NULL;
    eye_op=NULL;eye_instance=NULL;eye_parent=NULL;eye_parent_context=NULL;
    const int failed=failure;failure=0;
    return failed?trs_source_required(pool,slot,instance,"eye-source-service-or-token"):0;
}

/* Original177 writes lkono only on the child returned by this allocation.
 * No pointer is retained after the source call; exhaustion remains -1. */
RecvxEffectInstance *recvx_plane_child(int slot)
{
    if(!active_pool || sys!=&smoke_system || !source_trs_pool || slot<0 || slot>=512 ||
       active_pool!=source_trs_pool || active_pool->instances[slot].id!=178u ||
       !(active_pool->instances[slot].flags&1u) ||
       active_pool->instances[slot].native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE) {
        failure=1;return NULL;
    }
    return &active_pool->instances[slot];
}
int recvx_effect_source_smoke(RecvxEffectInstancePool *pool,unsigned slot,uint32_t *random_state,
    const RecvxEffectTextureOwner *textures,RecvxEffectParentService parent_service,
    void *parent_context) {
    if(!pool || slot>=512)return -2;
    RecvxEffectInstance *instance=&pool->instances[slot];
    if(instance->id!=154u && instance->id!=155u && instance->id!=162u && instance->id!=163u &&
       instance->id!=176u && instance->id!=177u && instance->id!=178u && instance->id!=179u &&
       instance->id!=180u && instance->id!=181u && instance->id!=182u &&
       instance->id!=187u && instance->id!=188u &&
       instance->id!=201u && instance->id!=218u &&
       instance->id!=231u && instance->id!=232u && instance->id!=233u && instance->id!=234u)return -2;
    if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)
        return trs_source_required(pool,slot,instance,"authoritative-work-owner");
    /* bhControlEffect resolves linked work before every family controller.
     * ACTOR/SOURCE_FIRE have separate authoritative source callers/queues. */
    if(trs_linked_position(pool,slot,instance,parent_service,parent_context))return -2;
    if(!textures)return trs_source_required(pool,slot,instance,"palette-table-owner");
    if(!pool->trs3d_generation || pool->trs3d_count>RECVX_EFFECT_INSTANCE_CAPACITY)
        return trs_source_required(pool,slot,instance,"queue-generation-owner");
    if(recvx_weather_sys || source_trs_pool || active_pool || active_random)
        return trs_source_required(pool,slot,instance,"source-borrow-owner");
    /* Preserve source conversion/subtraction semantics without undefined host
     * float-to-int, counter overflow or atlas indexing on malformed state. */
    if(instance->id==231u && (instance->type || instance->mode1)) {
        const double cadence=trunc((double)instance->scale[2]);
        if(!isfinite(cadence) || cadence < -2147483647.0 || cadence > 2147483647.0)return -2;
    }
    if(instance->id==232u && (instance->mode>1u ||
       (instance->mode && (instance->counters[0]<-1 || instance->counters[0]==INT32_MAX))))return -2;
    /* bhEff234 uses mode1 to latch a dormant spray or request its terminal
     * 13-frame sequence. Reject only states with undefined source indexing
     * or signed arithmetic; zero/negative duration still retires in source. */
    if(instance->id==234u && (instance->type || instance->mode1)) {
        const int frame=instance->counters[0];
        if(instance->mode>2u)return -2;
        if(instance->mode==1u && instance->mode1!=1u &&
           (frame < -1 || frame == INT32_MAX))return -2;
        if(instance->mode==2u) {
            const double duration=trunc((double)instance->scale[2]);
            if(frame < -1 || frame == INT32_MAX || !isfinite(duration) ||
               duration < -165191049.0 || duration > 165191049.0)return -2;
        }
    }
    if(instance->id==182u && !recvx_weather_smoke_frame_valid(instance->type,instance->mode?instance->counters[0]:0))return -2;
    active_pool=pool;active_random=random_state;recvx_weather_sys=&smoke_system;failure=0;
    source_trs_pool=pool;
    /* ef_pbkb is the actual450-entry SYS table. Convert its byte entries to
     * the source int facade; never synthesize the unused512-domain tail.
     * Current effinit callers select52/56/68/408/412 or the bounded400..407 table. */
    for(unsigned index=0;index<450u;++index)
        smoke_system.ef_pbkb[index]=(int)textures->ef_pbkb[index];
    const unsigned queued=pool->trs3d_count;
    smoke_system.ef_trsn=(int)queued;
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    O_WRK op;project(instance,&op);
    if(instance->id==154u)bhEff154(&op);
    else if(instance->id==155u)bhEff155(&op);
    else if(instance->id==162u)bhEff162(&op);
    else if(instance->id==163u)bhEff163(&op);
    else if(instance->id==176u)bhEff176(&op);
    else if(instance->id==177u)bhEff177(&op);
    else if(instance->id==178u)bhEff178(&op);
    else if(instance->id==179u)bhEff179(&op);
    else if(instance->id==180u)bhEff180(&op);
    else if(instance->id==181u)bhEff181(&op);
    else if(instance->id==182u)bhEff182(&op);
    else if(instance->id==187u)bhEff187(&op);
    else if(instance->id==188u)bhEff188(&op);
    else if(instance->id==201u)bhEff201(&op);
    else if(instance->id==218u)bhEff218(&op);
    else if(instance->id==231u)bhEff231(&op);
    else if(instance->id==232u)bhEff232(&op);
    else if(instance->id==233u)bhEff233(&op);
    else bhEff234(&op);
    publish(instance,&op); /* Preserve controller writes before queue refusal. */
    int enqueued=0;
    if(smoke_system.ef_trsn!=(int)queued) {
        if(queued>=RECVX_EFFECT_INSTANCE_CAPACITY ||
           smoke_system.ef_trsn!=(int)queued+1 || smoke_system.ef_trs[queued]!=&op)failure=1;
        else {pool->trs3d_slots[pool->trs3d_count++]=(uint16_t)slot;enqueued=1;}
    }
    /* Compatibility view only: actual source queue membership owns drawing. */
    instance->draw_enabled=(uint8_t)(enqueued && (op.flg&1u));
    if(instance->id==155u || instance->id==163u || instance->id==176u || instance->id==178u || instance->id==180u || instance->id==188u ||
       instance->id==201u || instance->id==218u)
        instance->color=instance->quad_color[0];
    if(queued<RECVX_EFFECT_INSTANCE_CAPACITY)smoke_system.ef_trs[queued]=NULL;
    smoke_system.ef_trsn=0;source_trs_pool=NULL;
    active_pool=NULL;active_random=NULL;recvx_weather_sys=NULL;
    const int failed=failure;failure=0;
    return failed?trs_source_required(pool,slot,instance,"service-uv-capacity-or-token"):0;
}

static int snow_tick_slot(RecvxWeatherState *state,RecvxEffectInstance *instance,O_WRK *op,unsigned slot)
{
    const unsigned token=state->snow.header[slot];
    const unsigned type=op->type?op->type:op->mode1;
    if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE || instance->link_kind ||
       op->mode0>1u || (op->mode0!=0u)!=(token!=0u) || token!=instance->weather_extra ||
       !isfinite(op->sx) || !isfinite(op->sy) || !isfinite(op->sz) ||
       (type && (type-1u)%3u==2u &&
        (op->sx<=0.0f || !isfinite(op->px) || !isfinite(op->py) || !isfinite(op->pz))))return -1;
    if(token) {
        if(state->snow.member[token-1u]!=slot+1u || active_pool->instances[token-1u].flags!=2u)return -1;
        op->exp0=(unsigned char *)&state->snow.payload[token-1u].header;
        /* The source assigns func on entry. Restore it with exp0 when
         * projecting the same initialized emitter on later ticks. */
        op->func=DrawEff5SnowRect;
    }
    state->system.ef_fncn=0;
    bhEff219(op);
    instance->angle[0]=op->ax;
    if(!failure && state->system.ef_fncn) {
        /* Commit the original draw's one scalar write with the queue.
         * Geometry then uses the actual presentation camera. */
        if(op->type==2u && op->sz<1.0f)op->sz=1.0f;
        WeatherSnowQueue *q=&state->snow_queue;
        if(state->system.ef_fncn!=1 || state->system.ef_fnc[0]!=op ||
           op->func!=DrawEff5SnowRect || q->count>=sizeof(q->items)/sizeof(q->items[0]) ||
           !state->snow.header[slot])failure=1;
        else q->items[q->count++]=(WeatherSnowDraw){(uint16_t)slot,state->snow.header[slot],op->type,op->sz};
    }
    publish(instance,op);instance->draw_enabled=0;
    return failure?-1:0;
}

int recvx_weather_tick(RecvxWeatherState *state,RecvxEffectInstancePool *pool,uint64_t generation,
    uint32_t special_flags,uint32_t effect_flags,RecvxWindState *wind,uint32_t *random_state,
    const float position[3],const float direction[3],const RecvxRoomCollisionView *collision) {
    if(!state || !pool || !generation || !wind || !random_state || !position || !direction || !collision ||
       !isfinite(wind->strength) || !isfinite(wind->previous_strength))return -2;
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(position[axis]) || !isfinite(direction[axis]))return -2;
    if(collision->counts[2] && !collision->records[2])return -2;
    if(state->generation!=generation){memset(state,0,sizeof(*state));state->generation=generation;}
    if(!(special_flags&8u) && !(effect_flags&1u))return 0;
    if(state->materialization_revision==UINT64_MAX)return -2;
    ++state->materialization_revision;
    state->count=0;state->snow_queue.count=0;state->system.sp_flg=special_flags;state->system.wind=wind;
    active=state;active_pool=pool;active_random=random_state;active_collision=collision;
    recvx_weather_sys=&state->system;failure=0;
    cam.wpx=position[0];cam.wpy=position[1];cam.wpz=position[2];
    cam.vx=direction[0];cam.vy=direction[1];cam.vz=direction[2];
    snow_retire_inactive(state,pool);
    O_WRK work[512];unsigned queued=0;
    for(unsigned slot=0;slot<512 && !failure;++slot) {
        RecvxEffectInstance *instance=&pool->instances[slot];
        if(!(instance->flags&1u) || (instance->status_flags&0x1000000u) ||
           (instance->id!=100u && instance->id!=101u && instance->id!=102u && instance->id!=107u &&
            instance->id!=219u))continue;
        O_WRK *op=&work[queued];project(instance,op);current_slot=slot;
        if(instance->id==219u) {
            if(snow_tick_slot(state,instance,op,slot)) {
                fprintf(stderr,"Native boundary failure: boundary=effect219.snow.control "
                    "generation=%llu slot=%u type=%u mode=%u work=%u\n",
                    (unsigned long long)generation,slot,(unsigned)op->type,
                    (unsigned)op->mode0,(unsigned)instance->weather_extra);
                failure=1;
            }
            continue;
        }
        if(instance->weather_extra) {
            for(unsigned i=0;i<WEATHER_PAYLOADS;++i)if(state->extra[i].flags && state->extra_slot[i]==instance->weather_extra) {
                op->exp0=(unsigned char *)&state->extra[i];break;
            }
            if(!op->exp0){failure=1;break;}
        }
        state->system.ef_fncn=0;
        switch(instance->id) {
        case 100:op->func=bhEff106;bhEff100(op);break;
        case 101:bhEff101(op);break;
        case 102:bhEff102(op);break;
        case 107:op->func=bhDraw107;bhEff107(op);break;
        }
        publish(instance,op);instance->draw_enabled=0;
        release_extra_slots(state,pool);
        if(state->system.ef_fncn)++queued;
    }
    /* Original bhDrawEffect invokes custom functions after transparent
     * sprites. Advance these once per simulation frame, then expose immutable
     * snapshots to every presenter/readback consumer. */
    for(unsigned i=0;i<queued && !failure;++i)work[i].func(&work[i]);
    release_extra_slots(state,pool);
    active=NULL;active_pool=NULL;active_random=NULL;active_collision=NULL;recvx_weather_sys=NULL;
    state->system.wind=NULL; /* The session owner outlives room particle storage. */
    return failure?-2:0;
}
unsigned recvx_weather_draws(const RecvxWeatherState *state,RecvxEffect3DDraw *draws,unsigned capacity) {
    if(!state || (!draws && capacity))return 0;
    const unsigned copy=state->count<capacity?state->count:capacity;
    if(copy)memcpy(draws,state->draws,copy*sizeof(*draws));
    return state->count;
}


unsigned recvx_weather_snow_draws(const RecvxWeatherState *state,const RecvxWindState *wind,
    const float view[16],RecvxEffect3DDraw *draws,unsigned capacity)
{
    if(!state || !state->snow_queue.count)return 0;
    const WeatherSnowQueue *q=&state->snow_queue;
    if(active || recvx_weather_sys || snow_draw.view || !view || !wind || !isfinite(wind->strength) ||
       q->count>sizeof(q->items)/sizeof(q->items[0]))return UINT32_MAX;
    for(unsigned i=0;i<16u;++i)if(!isfinite(view[i]))return UINT32_MAX;
    RecvxWindState wind_view=*wind;
    RecvxWeatherSourceSystem draw_system={0};
    draw_system.wind=&wind_view;
    recvx_weather_sys=&draw_system;
    snow_draw.view=view;snow_draw.output=draws;snow_draw.capacity=capacity;
    snow_draw.texture_list=&state->system.ef_tlist;
    failure=0;
    for(unsigned i=0;i<q->count && !failure;++i) {
        const WeatherSnowDraw *queued=&q->items[i];
        if(!queued->work || queued->work>RECVX_EFFECT_INSTANCE_CAPACITY ||
           queued->emitter>=RECVX_EFFECT_INSTANCE_CAPACITY ||
           state->snow.header[queued->emitter]!=queued->work ||
           state->snow.member[queued->work-1u]!=queued->emitter+1u) {
            failure=1;break;
        }
        O_WRK op={0};
        op.id=219;op.type=queued->type;op.sz=queued->aspect;
        op.exp0=(unsigned char *)&state->snow.payload[queued->work-1u].header;
        snow_draw.texture=0;snow_draw.type=op.type;
        DrawEff5SnowRect(&op);
    }
    const unsigned count=failure?UINT32_MAX:snow_draw.count;
    failure=0;memset(&snow_draw,0,sizeof(snow_draw));recvx_weather_sys=NULL;
    return count;
}

#include "versions/ps2/runtime/effect_work_image.h"
typedef struct RecvxWeatherEffectImage {
    const RecvxWeatherState *owner;
    uint64_t generation,materialization_revision;
    WeatherExtra extra[WEATHER_PAYLOADS];
    uint16_t extra_slot[WEATHER_PAYLOADS];
    WeatherSnowWork snow;
    WeatherSnowQueue snow_queue;
    RecvxEffect3DDraw draws[WEATHER_DRAWS];
    unsigned count;
} RecvxWeatherEffectImage;
size_t recvx_weather_effect_image_size(void){return sizeof(RecvxWeatherEffectImage);}
int recvx_weather_effect_image(RecvxWeatherState *s,void *image,size_t bytes,int operation)
{
    if(!s || !image || bytes!=sizeof(RecvxWeatherEffectImage) || active || active_pool ||
       recvx_weather_sys || thunder_entered || source_2d_draw_op)return -1;
    RecvxWeatherEffectImage *v=image;
    if(operation==RECVX_EFFECT_IMAGE_SAVE_WORK) {
        v->owner=s;v->generation=s->generation;
        v->materialization_revision=s->materialization_revision;
        memcpy(v->extra,s->extra,sizeof(v->extra));
        memcpy(v->extra_slot,s->extra_slot,sizeof(v->extra_slot));
        /* Internal pointers still address fixed storage in this same
         * room owner. The owner and materialization revision guard restore. */
        v->snow=s->snow;return 0;
    }
    if(v->owner!=s || v->generation!=s->generation ||
       v->materialization_revision!=s->materialization_revision)return -1;
    switch(operation) {
    case RECVX_EFFECT_IMAGE_CHECK:return 0;
    case RECVX_EFFECT_IMAGE_SAVE_QUEUES:
        memcpy(v->draws,s->draws,sizeof(v->draws));v->count=s->count;
        v->snow_queue=s->snow_queue;return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_WORK:
        memcpy(s->extra,v->extra,sizeof(v->extra));
        memcpy(s->extra_slot,v->extra_slot,sizeof(v->extra_slot));
        s->snow=v->snow;return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_QUEUES:
        memcpy(s->draws,v->draws,sizeof(v->draws));s->count=v->count;
        s->snow_queue=v->snow_queue;return 0;
    default:return -1;
    }
}
