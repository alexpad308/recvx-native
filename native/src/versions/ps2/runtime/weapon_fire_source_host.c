#include "versions/ps2/runtime/weapon_fire.h"
#include "versions/ps2/runtime/player_control.h"
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/player_knife_wall.h"
#include "versions/ps2/runtime/player_collision.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <setjmp.h>
#include "versions/ps2/runtime/weapon_fire_source_host.h"

_Static_assert(sizeof(WPN_TAB)==0x68 && sizeof(EF_WORK)==0x28,
    "Pinned pointer-free weapon tables retain PS2 sizes");
_Static_assert(sizeof(NJS_TEXTUREH_VTX)==28,"Source H vertex scalar view");
enum { WEAPON_DRAWS=8192 };
/* bhDraw024 needs 4 + 64*16 bytes, bhEff025 needs 4 + 8*32, and
 * bhEff027 needs 4 + 16*32.
 * One payload reserves one slot in the original shared 512-slot domain.
 * Never reinterpret a native pointer-bearing O_WRK as scratch storage. */
typedef union { uint64_t alignment; unsigned char bytes[1028]; } ExtraPayload;
struct RecvxWeaponFireState {
    uint64_t generation;
    uint64_t materialization_revision; /* Native validity; never restored. */
    O_WRK works[512];
    ExtraPayload extra[512];
    RecvxEffect3DDraw draws[WEAPON_DRAWS];
    unsigned count;
};
RecvxWeaponSourceSystem *sys;
RecvxWeaponSourceRoom *rom;
RecvxWeaponSourceCamera cam;
O_WRK *eff;
static RecvxWeaponSourceSystem source_system;
static RecvxWeaponSourceRoom source_room;
static LGT_WORK emitter_light;
static RecvxWeaponFireState *active;
static RecvxEffectInstancePool *active_pool;
static RecvxRoomRuntimeView *active_room;
static const RecvxRoomObjectWork *active_player;
static unsigned active_player_count;
static const RecvxPlayerResource *active_appearance;
static float *active_launcher_matrix;
static RecvxGunSparkPool *active_sparks;
static uint32_t *active_random;
static unsigned active_enemy;
static int failure;
/* Valid only during an emitter call; rejected source operands must return
 * through this owner's projection/free/unbind tail, not the actor escape. */
static BH_PWORK *emitter_parent;
static O_WORK *emitter_nodes;
static unsigned emitter_node;
static int emitter_casing,emitter_result,emitter_jump_enabled;
static RecvxWeaponEmitterMatrix emitter_provider;
static void *emitter_context;
static jmp_buf emitter_escape;
static RecvxWeaponCaseSound active_sound;
static int (*active_weapon_sound)(void *,unsigned,unsigned,const float[3]);
static uint32_t *(*active_hand_node_flags)(void *,unsigned);
static void *active_sound_context;
static int (*active_vibration)(void *,unsigned,unsigned);
static void *active_vibration_context;
static float current[16],stack[16][16];
static unsigned billboard,billboard_stack[16];
static unsigned depth,texture,blend[2],draw_id;
static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
EF_WORK *recvx_weapon_effect_request(void)
{
    EF_WORK *request=active && active_pool ?
        recvx_actor_effect_request_borrow(active_pool,active->generation):NULL;
    if(!request) {
        fprintf(stderr,"Native boundary failure: boundary=weapon.effect.request-owner "
            "generation=%llu pool_generation=%llu partial_writes=retained\n",
            (unsigned long long)(active?active->generation:0),
            (unsigned long long)(active_pool?active_pool->actor_slot_generation:0));
        failure=1;
    }
    return request;
}
int recvx_weapon_effect_slow(int *value) {
    if(!sys || !sys->effect_slow || !value) {
        fprintf(stderr,"Native boundary failure: boundary=weapon.effect.slow-owner caller=bhEff114/bhEff221\n");
        failure=1;return 0;
    }
    *value=*sys->effect_slow;return 1;
}
int recvx_weapon_effect_slow_divisor(int numerator,int divisor) {
    if(!divisor || (divisor==-1 && numerator==INT32_MIN)) {
        fprintf(stderr,"Native boundary failure: boundary=weapon.effect.slow-divisor numerator=%d divisor=%d\n",numerator,divisor);
        failure=1;return 0;
    }
    return 1;
}
/* Existing generated controllers cover these evidenced event emitters.
 * Weapon7 retains weapon4 topology; weapon8 uses its own flash/smoke/casing. */
static int event_weapon_supported(unsigned weapon) {
    return weapon==4u || weapon==7u || weapon==8u || weapon==13u || weapon==21u || weapon==22u;
}
static int room_explosion_id(unsigned id) {return id==158u || id==159u || id==164u || id==165u;}
/* Machine231/232 belongs exclusively to recvx_effect_tick_room_animated.
 * Its source work and draw fields live in the shared instance, not here. */
static int room_detail_id(unsigned id) {return id==122u || id==125u || id==126u || id==220u || id==221u || (id>=240u && id<=249u);}
static int room_source_id(unsigned id,unsigned type) {
    return id==398u || id==113u || id==114u || (id==115u && type==0u) ||
        id==123u || id==230u || room_detail_id(id) || room_explosion_id(id);
}
_Static_assert(sizeof(ATR_WORK)==0x24,"Pointer-free PS2 wall work");
static int wall_view(ATR_WORK *out,const RecvxRoomCollisionRecord *in) {
    if(in->type>7u || ((in->type==4u || in->type==6u) && in->id>3u))return -1;
    memset(out,0,sizeof(*out));out->flg=in->flags;out->type=in->type;out->id=in->id;
    out->flr_no=in->floor;out->attr=in->attributes;
    memcpy(&out->px,in->position,12);memcpy(&out->w,in->extent,12);
    memcpy(&out->prm0,in->parameters,4);
    for(unsigned i=0;i<3;++i)if(!isfinite(in->position[i]) || !isfinite(in->extent[i]))return -2;
    return 0;
}

RecvxWeaponFireState *recvx_weapon_fire_create(void) { return calloc(1,sizeof(RecvxWeaponFireState)); }
void recvx_weapon_fire_destroy(RecvxWeaponFireState *state) { free(state); }
int recvx_weapon_fire_sound(unsigned weapon,unsigned *sound) {
    if(weapon>=23 || !sound)return -2;
    *sound=WpnTab[weapon].seno0;return 0;
}
static int bind(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,uint64_t generation) {
    if(!state || !pool || !generation || active ||
       pool->casing_cursor < 0 || pool->casing_cursor > 31)return -2;
    if(state->generation!=generation){memset(state,0,sizeof(*state));state->generation=generation;}
    if(state->materialization_revision==UINT64_MAX)return -1;
    ++state->materialization_revision;
    active=state;active_pool=pool;sys=&source_system;rom=&source_room;eff=state->works;
    memset(&source_system,0,sizeof(source_system));memset(&source_room,0,sizeof(source_room));failure=0;
    sys->casing_cursor=&pool->casing_cursor;
    for(unsigned i=0;i<sizeof(pool->manifest->effect_texture_first)/sizeof(pool->manifest->effect_texture_first[0]);++i)
        source_system.ef_tn[i]=pool->manifest->effect_texture_first[i];
    depth=0;billboard=0;memcpy(current,identity,sizeof(current));memcpy(cam.mtx,identity,sizeof(cam.mtx));
    return 0;
}
/* Production reads the accepted SYS registration owner. Standalone atomic
 * imports retain their metadata-only map contract until they gain GPU owners. */
static int room_texture_selector(const RecvxRoomRuntimeView *room, unsigned id,
    unsigned *stream, unsigned *first, unsigned *count) {
    if(id>=450u || !room || !stream || !first || !count)return 0;
    if(room->effect_texture_owner_map_valid) {
        const RecvxEffectTextureOwner *owner=room->effect_textures;
        uint32_t local=0;
        if(recvx_room_effect_texture_selector(room,id,0,stream,&local))return 0;
        *first=(unsigned)owner->ef_tn[id];*count=owner->slot_count[id];
        return 1;
    }
    if(room->effect_texture_attempted)return 0;
    *first=0;*count=UINT32_MAX;*stream=UINT32_MAX;
    for(unsigned i=0;i<room->effect_count;++i)if(room->effects[i].spawn.id==id) {
        *stream=room->effects[i].texture_stream;break;
    }
    return *stream<UINT32_MAX-1u;
}
static void unbind(void) {
    active=NULL;active_pool=NULL;active_room=NULL;active_sparks=NULL;
    active_player=NULL;active_player_count=0;
    active_appearance=NULL;active_launcher_matrix=NULL;
    source_system.casing_cursor=NULL;source_system.effect_slow=NULL;
    active_random=NULL;active_sound=NULL;active_sound_context=NULL;sys=NULL;rom=NULL;eff=NULL;
    active_weapon_sound=NULL;active_hand_node_flags=NULL;
    active_vibration=NULL;active_vibration_context=NULL;
    emitter_parent=NULL;emitter_nodes=NULL;emitter_provider=NULL;emitter_context=NULL;
    emitter_node=0;emitter_casing=emitter_result=emitter_jump_enabled=0;
}
const float *recvx_weapon_emitter_matrix(BH_PWORK *parent,int node)
{
    const float *matrix=NULL;
    int result=-1;
    if(!emitter_jump_enabled || parent!=emitter_parent || node<0 || node>=256 ||
       ((unsigned)node!=emitter_node && !(emitter_casing && node==0)))goto rejected;
    if(emitter_provider) {
        result=emitter_provider(emitter_context,(unsigned)node,&matrix);
        if(result)goto rejected;
        if(!matrix){result=-1;goto rejected;}
        for(unsigned i=0;i<16u;++i)if(!isfinite(matrix[i])){result=-2;goto rejected;}
        return matrix;
    }
    if(!parent->mlwP || parent->mlwP->owP!=emitter_nodes)goto rejected;
    return emitter_nodes[node].mtx;
rejected:
    emitter_result=result==-2?-2:-1;
    /* All generated emitter reads are enclosed by the owner's setjmp. */
    if(emitter_jump_enabled)longjmp(emitter_escape,1);
    failure=1;return NULL;
}
void njPushMatrixEx(void) {
    if(depth>=16){failure=1;return;}
    billboard_stack[depth]=billboard;memcpy(stack[depth++],current,sizeof(current));
}
void njPopMatrixEx(void) {
    if(!depth){failure=1;return;} memcpy(current,stack[--depth],sizeof(current));billboard=billboard_stack[depth];
}
void njUnitMatrix(void *m) {memcpy(m?m:current,identity,sizeof(current));if(!m)billboard=0;}
void njSetMatrix(void *m,const void *source) {
    /* PS2 snapshots all four source vectors before writing the target. */
    if(!source){failure=1;return;}memmove(m?m:current,source,sizeof(current));if(!m)billboard=0;
}
void njUnitRotPortion(void *m) {
    if(m){failure=1;return;}
    /* Match the source three 128-bit stores, preserving current[12..15]. */
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<4;++r)current[c*4+r]=(float)(c==r);
    /* cam.mtx is deferred to the native presenter: retain world translation
     * and express the source view-aligned rotation as a billboard packet. */
    billboard=1;
}
void njControl3D(unsigned flags) {if(flags)failure=1;}
void njGetMatrix(void *m) {
    /* The original getter has the same four-load/four-store contract. */
    if(!m){failure=1;return;}memmove(m,current,sizeof(current));
}
void njMultiMatrix(void *m,const void *source) {
    if(!source){failure=1;return;}
    float *a=m?m:current;
    /* PS2 VU composes xyz and retains each source column's w lane.
     * The shared helper snapshots inputs before publishing an aliased result. */
    recvx_player_matrix_multiply(a,source,a);
}
void njTranslate(void *m,float x,float y,float z) {
    float *a=m?m:current;
    for(unsigned r=0;r<3;++r)a[12+r]+=x*a[r]+y*a[4+r]+z*a[8+r];
}
static void rotate(void *m,unsigned a,unsigned b,int angle) {
    float s,c;if(recvx_player_sincos(angle,&s,&c)){failure=1;return;}
    float *v=m?m:current;
    for(unsigned i=0;i<4;++i){float x=v[a*4+i],y=v[b*4+i];v[a*4+i]=c*x+s*y;v[b*4+i]=-s*x+c*y;}
}
void njRotateX(void *m,int a){rotate(m,1,2,a);}
void njRotateY(void *m,int a){rotate(m,2,0,a);}
void njRotateZ(void *m,int a){rotate(m,0,1,a);}
#define RECVX_ROTATE_MATRIX void
#define RECVX_ROTATE_CURRENT_MATRIX ((void *)current)
#include "matrix_rotate_xyz.inc"
#undef RECVX_ROTATE_CURRENT_MATRIX
#undef RECVX_ROTATE_MATRIX
float njSin(int angle){float s,c;recvx_player_sincos(angle,&s,&c);return s;}
float njCos(int angle){float s,c;recvx_player_sincos(angle,&s,&c);return c;}
void njSinCos(int angle,float *s,float *c){if(recvx_player_sincos(angle,s,c))failure=1;}
void njScale(void *m,float x,float y,float z) {
    float *a=m?m:current;for(unsigned r=0;r<4;++r){a[r]*=x;a[4+r]*=y;a[8+r]*=z;}
}
void njTranslateEx(NJS_VECTOR *v){if(!v){failure=1;return;}njTranslate(NULL,v->x,v->y,v->z);}
void njRotateEx(int *v,int order){if(!v || order){failure=1;return;}njRotateXYZ(NULL,v[0],v[1],v[2]);}
void njScaleEx(NJS_VECTOR *v){if(!v){failure=1;return;}njScale(NULL,v->x,v->y,v->z);}
void njCalcVector(const void *m,const NJS_POINT3 *p,NJS_POINT3 *out) {
    const float *a=m?m:current;NJS_POINT3 v=*p;
    out->x=a[0]*v.x+a[4]*v.y+a[8]*v.z;
    out->y=a[1]*v.x+a[5]*v.y+a[9]*v.z;
    out->z=a[2]*v.x+a[6]*v.y+a[10]*v.z;
}
void njCalcPoint(const void *m,const NJS_POINT3 *p,NJS_POINT3 *out) {
    const float *a=m?m:current;njCalcVector(m,p,out);out->x+=a[12];out->y+=a[13];out->z+=a[14];
}
void npClrTranslate(void) { current[12]=current[13]=current[14]=0; }
void njTransposeMatrix(void *m) {
    float *a=m?m:current;
    for(unsigned row=0;row<3;++row)for(unsigned col=row+1;col<3;++col) {
        const float v=a[row*4+col];a[row*4+col]=a[col*4+row];a[col*4+row]=v;
    }
}
void njSetTexture(void *list){if(list!=&sys->ef_tlist)failure=1;}
void njSetTextureNum(int n){if(n<0 || n>65535){failure=1;return;}texture=(unsigned)n;}
void njTextureFilterMode(int n){if(n!=0 && n!=1)failure=1;}
void njColorBlendingMode(int i,int n){if(i<0 || i>1 || n<0 || n>255){failure=1;return;}blend[i]=(unsigned)n;}
static RecvxEffect3DDraw *next_draw(void) {
    if(!active || active->count>=WEAPON_DRAWS){failure=1;return NULL;}
    RecvxEffect3DDraw *d=&active->draws[active->count++];memset(d,0,sizeof(*d));
    d->draw_enabled=1;d->color=UINT32_MAX;d->texture_stream=UINT32_MAX-1u;
    d->scale[0]=d->scale[1]=d->scale[2]=1;return d;
}
void njDrawTexture3DEx(NJS_TEXTURE_VTX *v,int count,int flags) {
    if(count!=4 || flags!=1){failure=1;return;}
    RecvxEffect3DDraw *d=next_draw();if(!d)return;
    d->id=(uint16_t)draw_id;d->world_space=(uint8_t)!billboard;d->texture_slot=(uint16_t)texture;
    d->blend_source=(uint8_t)blend[0];d->blend_destination=(uint8_t)blend[1];
    d->vertex_colors=1;d->color=UINT32_MAX;
    if(billboard)memcpy(d->position,current+12,12);
    for(unsigned i=0;i<4;++i) {
        NJS_POINT3 p={v[i].x,v[i].y,v[i].z},out;
        if(billboard)njCalcVector(NULL,&p,&out);else njCalcPoint(NULL,&p,&out);
        d->local_position[i][0]=out.x;d->local_position[i][1]=out.y;d->local_position[i][2]=out.z;
        d->corner_color[i]=v[i].col; /* Native Byte128 vertex-alpha convention. */
        d->uv[i][0]=v[i].u;d->uv[i][1]=v[i].v;
    }
}
void njDrawTexture3DHEx(NJS_TEXTUREH_VTX *v,int count,int flags) {
    if(!v || count!=4 || flags!=1){failure=1;return;}
    RecvxEffect3DDraw *d=next_draw();if(!d)return;
    d->id=(uint16_t)draw_id;d->world_space=(uint8_t)!billboard;d->vertex_colors=1;
    if(billboard)memcpy(d->position,current+12,12);
    d->texture_slot=(uint16_t)texture;d->blend_source=(uint8_t)blend[0];d->blend_destination=(uint8_t)blend[1];
    /* ps2_NaDraw.c sets temporary fog color from ocol, forwards bcol as
     * diffuse and sends fog128 in njDrawTextureSub3DH. */
    d->fog_override=1;d->fog_power=128;d->fog_color=v[0].ocol;
    for(unsigned i=0;i<4;++i) {
        NJS_POINT3 p={v[i].x,v[i].y,v[i].z},out;
        if(billboard)njCalcVector(NULL,&p,&out);else njCalcPoint(NULL,&p,&out);
        memcpy(d->local_position[i],&out,12);d->uv[i][0]=v[i].u;d->uv[i][1]=v[i].v;
        /* njDrawTextureSub3DH rounds alpha into GS0..128 before drawing.
         * The presenter already consumes that byte domain. In particular,
         * source glass alpha0xc0 becomes96/128, not clamped192/128. */
        d->corner_color[i]=(v[i].bcol&0x00ffffffu) |
            ((((v[i].bcol>>24)+1u)>>1)<<24);
    }
}
int rand(void) {
    if(!active_random){failure=1;return 0;}
    *active_random=*active_random*1103515245u+12345u;return (int)(*active_random&0x7fffffffu);
}
#include "room_light_table.inc"

int recvx_room_lighter_light_install(RecvxRoomLightView *light)
{
    if(!light || active || active_room || active_random)
        return RECVX_ROOM_BAD_ARGUMENT;
    failure=0;
    /* Direct writes to the existing room owner; no discarded work fields
     * or second light state. The source does not initialize work position
     * or direction; their ordinary link/control schedule remains in charge. */
    source_bhSetLightTab_scalars(&source_lighter_table,light);
    if(failure)return RECVX_ROOM_REQUIRED;
    light->flags|=2u; /* bhControlPlayer caller, after bhSetLightTab. */
    return RECVX_ROOM_OK;
}

int recvx_room_light_thunder_source(RecvxRoomLightView *light,const uint32_t *thunder)
{
    if(!light || light->type!=7u || active || active_room || active_random)
        return RECVX_ROOM_BAD_ARGUMENT;
    if((light->flags&3u)!=3u)return RECVX_ROOM_OK;
    if(!thunder)return RECVX_ROOM_REQUIRED;
    LGT_WORK source={0};source.type=7u;
    float color[3]={0},direction[3]={0};
    recvx_room_source_lamp_tick(&source,color,direction,*thunder);
    memcpy(light->work_color,color,sizeof(color));
    return RECVX_ROOM_OK;
}

int recvx_room_light_lamp_source(RecvxRoomLightView *light,uint32_t *seed) {
    if(!light || (light->type>6u && (light->type<8u || light->type>13u) && light->type!=100u) ||
       active || active_room || active_random)return RECVX_ROOM_BAD_ARGUMENT;
    if((light->flags&3u)!=3u)return RECVX_ROOM_OK;
    if(light->type<=6u || light->type==100u) {
        const uint32_t type=light->type;
        if(type>=1u && type<=6u &&
           (light->aspect_speed<0 || light->aspect_speed>INT32_MAX/256))
            return RECVX_ROOM_BAD_MODEL;
        /* Cases1..3 add signed before masking. Cases4..6 deliberately add
         * unsigned after their source-positioned random draw. */
        if(type>=1u && type<=3u &&
           (int64_t)light->ct0+(int64_t)light->aspect_speed*256>INT32_MAX)
            return RECVX_ROOM_BAD_MODEL;
        if(type>=4u && type<=6u && !seed)return RECVX_ROOM_BAD_ARGUMENT;
        if(type==100u && light->mode>INT32_MAX)return RECVX_ROOM_BAD_MODEL;
        LGT_WORK source={0};source.type=type;source.flg=light->flags;
        source.ct0=light->ct0;source.aspd=light->aspect_speed;
        if(type==100u)source.mode=(int)light->mode;
        source.r=light->r;source.g=light->g;source.b=light->b;
        float color[3]={light->r,light->g,light->b};
        float direction[3]={0}; /* Unused by these source cases. */
        for(unsigned i=0;i<3;++i)if(!isfinite(color[i]))return RECVX_ROOM_BAD_MODEL;
        active_random=seed;failure=0;
        recvx_room_source_lamp_tick(&source,color,direction,0u);
        active_random=NULL;
        /* Retain source writes on this borrowed owner even if validation
         * refuses. Monitor separately owns its existing staged publication. */
        if(type>=1u && type<=6u)light->ct0=source.ct0;
        if(type==100u){light->flags=source.flg;light->mode=(uint32_t)source.mode;}
        if(failure)return RECVX_ROOM_REQUIRED;
        for(unsigned i=0;i<3;++i)if(!isfinite(color[i]))return RECVX_ROOM_BAD_MODEL;
        memcpy(light->work_color,color,sizeof(color));
        return RECVX_ROOM_OK;
    }
    if(light->mode>INT32_MAX || light->aspect_speed<0 || light->aspect_speed>INT32_MAX/256 ||
       (light->type>=10u && light->type<=12u && !seed))return RECVX_ROOM_BAD_MODEL;
    if(light->type==13u && (int64_t)light->ct0+(int64_t)light->aspect_speed*256>INT32_MAX)
        return RECVX_ROOM_BAD_MODEL;
    LGT_WORK source={0};source.flg=light->flags;source.type=light->type;
    source.mode=(int)light->mode;source.ct0=light->ct0;source.aspd=light->aspect_speed;
    source.r=light->r;source.g=light->g;source.b=light->b;
    source.spc=light->spot;source.dif=light->diffuse;source.amb=light->ambient;
    source.wax=light->work_angles[0];source.way=light->work_angles[1];source.waz=light->work_angles[2];
    /* Retain PS2 yaw wrapping without overflowing a host signed int. */
    if(light->type==8u || light->type==9u)source.way=(int)((uint32_t)source.way&65535u);
    if(light->type==12u && light->ct0==INT32_MIN)return RECVX_ROOM_BAD_MODEL;
    if((light->type==10u && (light->mode==2u || light->mode==3u) && light->ct0==INT32_MIN) ||
       (light->type==11u && light->mode==2u && light->ct0==INT32_MIN))return RECVX_ROOM_BAD_MODEL;
    float color[3]={light->r,light->g,light->b};
    float direction[3]={light->vx,light->vy,light->vz};
    for(unsigned i=0;i<3;++i)if(!isfinite(color[i]) || !isfinite(direction[i]))return RECVX_ROOM_BAD_MODEL;
    if(!isfinite(source.spc) || !isfinite(source.dif) || !isfinite(source.amb))return RECVX_ROOM_BAD_MODEL;
    active_random=seed;failure=0;
    recvx_room_source_lamp_tick(&source,color,direction,0u);
    active_random=NULL;
    /* These writes occur inside the color switch, before its math/output
     * admission and before the later link/select/work tail. */
    light->flags=source.flg;light->mode=(uint32_t)source.mode;light->ct0=source.ct0;
    light->spot=source.spc;light->diffuse=source.dif;light->ambient=source.amb;
    light->work_angles[0]=source.wax;light->work_angles[1]=source.way;light->work_angles[2]=source.waz;
    if(failure)return RECVX_ROOM_REQUIRED;
    for(unsigned i=0;i<3;++i)if(!isfinite(color[i]) || !isfinite(direction[i]))return RECVX_ROOM_BAD_MODEL;
    memcpy(light->work_color,color,sizeof(color));
    memcpy(light->work_direction,direction,sizeof(direction));
    return RECVX_ROOM_OK;
}
int recvx_room_item_highlights_tick(RecvxRoomRuntimeView *room,uint32_t *seed) {
    if(!room || !seed || active || room->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)return -2;
    active_random=seed;failure=0;
    for(unsigned i=0;i<room->item_count;++i) {
        RecvxRoomEntityState *v=&room->item_state[i];
        if(!(v->flags&1u) || (v->status_flags&0x1000000u))continue;
        O_WRK op={0};op.mdflg=v->item_highlight_flags;op.aspd=(int32_t)v->aspect_speed;
        op.ct0=v->item_light_counters[0];op.ct1=v->item_light_counters[1];
        op.ct2=v->item_light_counters[2];op.ayp=v->item_light_angle;
        recvx_item_source_highlight_tick(&op);
        v->item_highlight_flags=op.mdflg;v->item_light_angle=op.ayp;
        v->item_light_counters[0]=op.ct0;v->item_light_counters[1]=op.ct1;
        v->item_light_counters[2]=op.ct2;
    }
    active_random=NULL;return failure?-1:0;
}
int recvx_room_item_highlight_light(const RecvxRoomEntityState *item,float direction[3],float rgb[3]) {
    if(!item || !direction || !rgb)return -2;
    NJS_VECTOR vector;
    recvx_item_source_light_vector(57344,item->item_light_angle,0,&vector);
    const float *v=&vector.x;
    for(unsigned axis=0;axis<3;++axis) {
        /* njCnkSetEasyMultiLightVector stores the negative world vector. */
        direction[axis]=-v[axis];rgb[axis]=0.1f*(int32_t)item->aspect_speed;
        if(!isfinite(direction[axis]) || !isfinite(rgb[axis]))return -2;
    }
    return 0;
}
/* The caller owns changed nodes/light storage outside this setjmp frame. */
static jmp_buf spotlight_escape;
static int spotlight_jump_enabled;
static O_WRK *spotlight_object;
static RecvxRoomEntityView *spotlight_entity;
static int32_t *spotlight_node_angles(O_WRK *object,unsigned node)
{
    if(spotlight_jump_enabled && object==spotlight_object && active_room &&
       spotlight_entity && spotlight_entity->pose &&
       spotlight_entity->model_object_count<=256u &&
       node<spotlight_entity->model_object_count)return spotlight_entity->pose[node].angles;
    failure=1;
    if(spotlight_jump_enabled)longjmp(spotlight_escape,1);
    return NULL;
}
void recvx_spotlight_rotate_node(O_WRK *object,unsigned node)
{
    const int32_t *angles=spotlight_node_angles(object,node);
    if(angles)njRotateXYZ(NULL,angles[0],angles[1],angles[2]);
}
void recvx_spotlight_write_node2(O_WRK *object,int angle)
{
    int32_t *angles=spotlight_node_angles(object,2u);
    if(angles)angles[2]=angle;
}
/* Call-local collision materialization is reached only by bhObj006's wall
 * branch, after its node write and checked event-light borrow. */
static int spotlight_wall(NJS_LINE *line,unsigned attributes,float *length)
{
    RecvxRoomRuntimeView *room=active_room;
    const unsigned wall_count=room->collision.counts[0];
    if(wall_count>65535u || (wall_count && !room->collision.records[0]))return -1;
    ATR_WORK *walls=wall_count?calloc(wall_count,sizeof(*walls)):NULL;
    if(wall_count && !walls)return -1;
    ATR_WORK moving[64];RecvxRoomCollisionRecord dynamic[64];size_t dynamic_count=0;
    char error[192]={0};int result=0;
    for(unsigned i=0;i<wall_count && !result;++i)
        result=wall_view(&walls[i],&room->collision.records[0][i]);
    if(!result && room->actor_graph_owner &&
       recvx_room_actor_graph_dynamic_walls(room,dynamic,64,&dynamic_count,error,sizeof(error)))result=-1;
    for(unsigned i=0;i<dynamic_count && !result;++i)result=wall_view(&moving[i],&dynamic[i]);
    if(!result) {
        sys->mwal_n=(int)dynamic_count;sys->mwalp=moving;
        rom->wal_n=(int)wall_count;rom->walp=walls;
        result=recvx_weapon_wall_source(line,attributes,length);
        if(failure)result=-1;
    }
    sys->mwal_n=0;sys->mwalp=NULL;rom->wal_n=0;rom->walp=NULL;
    free(walls);
    return result;
}
LGT_WORK *recvx_spotlight_event_light(int index)
{
    if(active_room && rom && rom->evlp && index>0 &&
       (unsigned)index<active_room->event_light_count)return &rom->evlp[index];
    failure=1;
    if(spotlight_jump_enabled)longjmp(spotlight_escape,1);
    return NULL;
}

static void spotlight_control_entered(O_WRK *object)
{
    spotlight_jump_enabled=1;
    if(!setjmp(spotlight_escape))bhObj006(object);
    spotlight_jump_enabled=0;
}

static int spotlights_tick(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,const float camera_position[3],int calculate_model,int prefix_entered,unsigned first,unsigned limit) {
    if(!room || !camera_position || first>limit || limit>room->object_count || active || active_room ||
       room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
       room->event_light_count>RECVX_ROOM_RUNTIME_MAX_LIGHTS)return -2;
    if(callback_flags&0x40000000u)return 0; /* Source controls equipment slots only. */
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(camera_position[axis]))return -2;
    unsigned selected=0;
    for(unsigned i=first;i<limit;++i) {
        const RecvxRoomEntityState *state=&room->object_state[i];
        unsigned type=0;
        if(recvx_room_object_control_type(room,i,&type))return -2;
        if(room->objects[i].id<1200u && type==6u &&
           (state->flags&1u) && (!(state->status_flags&0x1000000u) || sleep_count))++selected;
    }
    if(!selected)return 0;
    char error[192]={0};int result=0;
    memset(&source_system,0,sizeof(source_system));memset(&source_room,0,sizeof(source_room));
    sys=&source_system;rom=&source_room;active_room=room;failure=0;
    rom->h=room->state.height;
    memcpy(&cam.wpx,camera_position,12);
    LGT_WORK lights[RECVX_ROOM_RUNTIME_MAX_LIGHTS]={0};rom->evlp=lights;
    for(unsigned i=0;i<room->event_light_count;++i) {
        memcpy(&lights[i].px,&room->event_lights[i].px,12);
        lights[i].nr=room->event_lights[i].near_range;lights[i].fr=room->event_lights[i].far_range;
    }
    for(unsigned i=first;i<limit && !result;++i) {
        RecvxRoomEntityView *entity=&room->objects[i];
        RecvxRoomEntityState *state=&room->object_state[i];
        unsigned type=0;
        if(recvx_room_object_control_type(room,i,&type)){result=-2;break;}
        if(entity->id>=1200u || type!=6u || !(state->flags&1u) ||
           ((state->status_flags&0x1000000u) && !sleep_count))continue;
        /* Indexed production already consumed its source link prefix. The
         * standalone legacy API still requires that missing linked prefix. */
        if(!prefix_entered && (state->flags&0x80u)) {
            fprintf(stderr,"Native boundary failure: boundary=object.spotlight.source caller=bhObj006 object=%u id=%u type=%u light=%d reason=pose-parent-or-light-owner\n",
                i,entity->id,entity->type,(int32_t)state->aspect_speed);
            result=-1;break;
        }
        O_WRK op={0};
        memcpy(&op.px,state->position,12);op.ax=state->angles[0];op.ay=state->angles[1];op.az=state->angles[2];
        op.aspd=(int32_t)state->aspect_speed;
        spotlight_object=&op;spotlight_entity=entity;
        spotlight_control_entered(&op);
        spotlight_object=NULL;spotlight_entity=NULL;
        /* Node2 is already written to the actual pose at its source point;
         * later light/wall refusal retains it without a deferred copyback. */
        if(op.aspd>0 && (unsigned)op.aspd<room->event_light_count) {
            RecvxRoomLightView *light=&room->event_lights[op.aspd];
            memcpy(&light->px,&lights[op.aspd].px,12);
            light->near_range=lights[op.aspd].nr;light->far_range=lights[op.aspd].fr;
        }
        if(failure || (calculate_model &&
           (recvx_room_entity_matrix(state,NULL,0,error,sizeof(error)) ||
            recvx_room_calc_tree(entity->pose,entity->model_object_count,entity->object_work,
                state->matrix,error,sizeof(error)))))result=-1;
        if(result)fprintf(stderr,"Native boundary failure: boundary=object.spotlight.source caller=bhObj006 object=%u id=%u type=%u light=%d source_failure=%d reason=%s\n",
            i,entity->id,entity->type,op.aspd,failure,error);
    }
    unbind();return result;
}
int recvx_room_spotlights_tick(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,const float camera_position[3]) {
    return spotlights_tick(room,callback_flags,sleep_count,camera_position,1,0,room && room->object_count<4u?room->object_count:4u,room?room->object_count:4u);
}
/* Monitor owns the later ordered model tail for this production control pass. */
int recvx_room_spotlight_controllers_tick(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,const float camera_position[3]) {
    return spotlights_tick(room,callback_flags,sleep_count,camera_position,0,0,room && room->object_count<4u?room->object_count:4u,room?room->object_count:4u);
}
int recvx_room_spotlight_controller_index(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,const float camera_position[3],unsigned index)
{
    if(!room || index<4u || index>=room->object_count)return -2;
    return spotlights_tick(room,callback_flags,sleep_count,camera_position,0,1,index,index+1u);
}
void StartVibrationEx(int attribute,int pattern) {
    if(attribute<0 || pattern<0 || !active_vibration ||
       active_vibration(active_vibration_context,(unsigned)attribute,(unsigned)pattern))failure=1;
}
static void mirror(unsigned slot) {
    const O_WRK *op=&eff[slot];RecvxEffectInstance *instance=&active_pool->instances[slot];
    instance->flags=op->flg;instance->mode=(uint8_t)op->mode0;
    instance->counters[0]=op->ct0;instance->counters[1]=op->ct1;
    instance->animation_index=(uint8_t)op->ct0;instance->draw_enabled=0;
    memcpy(instance->position,&op->px,3*sizeof(float));memcpy(instance->matrix,op->mtx,64);
}
void recvx_room_detail_child_plane(int slot,int height) {
    if(!active_pool || slot<0 || slot>=512 || eff[slot].id!=246) {failure=1;return;}
    eff[slot].lkono=height;
    active_pool->instances[slot].link_node=(uint32_t)height;
}
void recvx_room_detail_invalid_selector(void) {failure=1;}
void *bhSetExtraEffectWork(void) {
    if(!active || !active_pool){failure=1;return NULL;}
    const int slot=recvx_effect_set_extra_work(active_pool);
    if(slot<0) {if(slot!=-1)failure=1;return NULL;}
    const unsigned i=(unsigned)slot;
    memset(&active->extra[i],0,sizeof(active->extra[i]));
    const uint32_t reserved=2;memcpy(active->extra[i].bytes,&reserved,4);
    memset(&eff[i],0,sizeof(eff[i]));eff[i].flg=2;
    active_pool->instances[i].native_owner=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE;
    return active->extra[i].bytes;
}
static int extra_index(const RecvxWeaponFireState *state,const RecvxEffectInstancePool *pool,
    const unsigned char *p)
{
    if(!state || !pool || !p)return -1;
    const uintptr_t begin=(uintptr_t)&state->extra[0],address=(uintptr_t)p;
    if(address<begin || address-begin>=sizeof(state->extra) ||
       (address-begin)%sizeof(ExtraPayload))return -1;
    const unsigned index=(unsigned)((address-begin)/sizeof(ExtraPayload));
    uint32_t flags=0;memcpy(&flags,p,4);
    return flags==2 && state->works[index].flg==2 && pool->instances[index].flags==2 &&
        pool->instances[index].native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE?(int)index:-1;
}
static void clear_extra(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,unsigned slot)
{
    const uint32_t cleared=0;memcpy(state->extra[slot].bytes,&cleared,4);
    state->works[slot].flg=0;pool->instances[slot].flags=0;
}
void recvx_weapon_extra_release(unsigned char *p)
{
    const int i=extra_index(active,active_pool,p);
    if(i<0){failure=1;return;}
    clear_extra(active,active_pool,(unsigned)i);
}

int recvx_weapon_clear_effect_expansion(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned slot)
{
    if(!state || !pool || !generation || slot>=512u || active || eff ||
       state->generation!=generation || state->materialization_revision==UINT64_MAX)return -1;
    const RecvxEffectInstance *view=&pool->instances[slot];
    O_WRK *op=&state->works[slot];
    if(view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE || view->flags ||
       op->id!=view->id || !(op->flg&1u) ||
       (op->id!=24u && op->id!=25u && op->id!=27u))return -1;
    ++state->materialization_revision;
    op->flg=0;
    if(!op->exp0)return op->mode0==0?0:-1;
    const int extra=extra_index(state,pool,op->exp0);
    if(extra<0)return -1;
    clear_extra(state,pool,(unsigned)extra);
    return 0;
}

const float *recvx_weapon_launcher_joint(void)
{
    if(active_player && active_player_count>9u) {
        if(!recvx_player_appearance_joint(active_appearance,active_player,active_player_count,9u,
                active_launcher_matrix))return active_launcher_matrix;
    }
    fprintf(stderr,"Native boundary failure: boundary=weapon.launcher.flash.joint-owner "
        "caller=bhEff027 stage=%d room=%d generation=%llu node=9 count=%u partial_writes=retained\n",
        sys->stg_no,sys->rom_no,(unsigned long long)active->generation,active_player_count);
    failure=1;
    return NULL;
}
static int set_effect_table(const EF_WORK *ef,const NJS_POINT3 *offset,int linked,int node) {
    if(!active_pool || !ef || (!room_explosion_id(ef->id) && ef->id!=126 && ef->id!=221 && ef->id!=242 && ef->id!=246 && ef->id!=248 && ef->id!=229 && ef->id!=2 && ef->id!=3 && ef->id!=7 && ef->id!=14 && ef->id!=15 && ef->id!=11 && ef->id!=0 && ef->id!=113 && ef->id!=114 && ef->id!=23 && ef->id!=24 && ef->id!=25 && ef->id!=27 && ef->id!=123 && ef->id!=398) ||
       (ef->id==398 && ef->type>10) ||
       (ef->id==126 && (ef->type>6 || ef->mdlver>3)) ||
       (ef->id==221 && ef->mdlver>=55) ||
       (ef->id==246 && (ef->type>1 || ef->mdlver>1)) ||
       (ef->id==159 && ef->type>2) ||
       (ef->id==23 && (ef->type>2 || ef->mdlver>1 || ef->flr_no<0 || ef->flr_no>1)) ||
       ((ef->id==24 || ef->id==25) && ef->type!=0) ||
       (ef->id==27 && (ef->flg!=1u || ef->type || ef->mdlver || ef->flr_no || node || linked || !offset)) ||
       (ef->id==2 && ef->mdlver!=0 && ef->mdlver!=8 && ef->mdlver!=10 &&
        !(ef->mdlver==1 && (ef->type==6 || ef->type==9)) &&
        !(ef->mdlver==2 && ef->flr_no==0 && (ef->type==3 ||
          (ef->type==5 && !linked && offset && node==9))) &&
        !(ef->mdlver==3 && ((ef->type==4 && ef->flr_no==10) || ((ef->type==8 || ef->type==10) && ef->flr_no==0))) &&
        !(ef->mdlver==4 && ef->type==7) &&
        !(ef->mdlver==9 && ef->type==6 && ef->flr_no==0) &&
        !(ef->mdlver==11 && ef->type==3 && (linked ? ef->flr_no==3 : ef->flr_no==0))) ||
       (ef->id==3 && !((ef->type==0 && ef->mdlver<=1) ||
        (ef->type==1 && ef->mdlver<=1 && ef->flr_no==3 && linked && offset && node==9) ||
        (ef->type==2 && ef->mdlver<=1 && ef->flr_no==3) ||
        (ef->type==3 && ef->mdlver==0 && ef->flr_no==4) ||
        (ef->type==5 && ef->mdlver==0 && ef->flr_no==2 && !linked && node==9))) ||
       (ef->id==7 && (ef->flg!=0x40001u || ef->type || ef->mdlver>2 ||
        ef->flr_no<0 || ef->flr_no>7 || !linked || !offset || node!=9)) ||
       (ef->id==14 && (ef->mdlver!=0 || ef->flr_no!=0 || ef->type>3 ||
        (ef->type==3 ? (!linked || !offset) : (linked || node || (ef->type==2 && !offset))))) ||
       (ef->id==113 && ef->type>2) || (ef->id==114 && (ef->type!=0 || ef->mdlver>=55)) ||
       (ef->id==15 && (ef->type>6 || ef->mdlver!=0)) ||
       (ef->id==11 && !((ef->mdlver==0 && (ef->type<=2 || ef->type==10 || ef->type==11)) ||
         (ef->mdlver==1 && (ef->type==1 || ef->type==2 || ef->type==5)))) ||
       (ef->id==0 && !((ef->mdlver==0 && (ef->type==0 || ef->type==2 || ef->type==3 ||
        (ef->type==1 && ef->flr_no>=0 && ef->flr_no<32) ||
        (ef->type==10 && ef->flg==1u && linked && offset && node==9 && ef->flr_no>=0 && ef->flr_no<32))) ||
        (ef->mdlver==1 && ef->type==0 && linked && offset && ef->flr_no>=0 && ef->flr_no<32))) ||
       node<0 || node>=256) {
        fprintf(stderr,"Weapon source effect required: id=%u type=%u model=%u node=%d\n",
            ef?ef->id:0,ef?ef->type:0,ef?ef->mdlver:0,node);
        failure=1;return -1;
    }
    RecvxEffectSpawn spawn={0};spawn.flags=ef->flg;spawn.id=ef->id;spawn.type=ef->type;
    spawn.floor=ef->flr_no;spawn.model_version=ef->mdlver;spawn.angle_x=ef->ax;spawn.angle_y=ef->ay;
    memcpy(spawn.position,&ef->px,12);memcpy(spawn.scale,&ef->sx,12);
    const int slot=recvx_effect_set_table(active_pool,&spawn);
    if(slot<0){if(slot==-2)failure=1;return -1;} /* Source callers recognize only -1. */
    O_WRK *op=&eff[slot];memset(op,0,sizeof(*op));
    op->flg=ef->flg;op->id=ef->id;op->type=ef->type;op->flr_no=ef->flr_no;op->mdlver=ef->mdlver;
    memcpy(&op->px,&ef->px,12);memcpy(&op->sx,&ef->sx,12);memcpy(&op->sxb,&ef->sx,12);
    op->ax=ef->ax;op->ay=ef->ay;op->pn=4;op->tvp=op->tv;op->pvp=op->pv;op->lkono=node;
    for(unsigned i=0;i<4;++i){op->tv[i].x=(i&1)?1.0f:-1.0f;op->tv[i].y=(i&2)?1.0f:-1.0f;}
    if(offset)memcpy(&op->lox,offset,12);memcpy(op->mtx,identity,64);
    RecvxEffectInstance *instance=&active_pool->instances[slot];
    instance->native_owner=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE;
    if(linked) {
        instance->flags|=0x80u;op->flg=instance->flags;
        instance->link_kind=active_enemy==UINT32_MAX?1u:2u;
        instance->link_index=active_enemy==UINT32_MAX?0u:active_enemy;
        instance->enemy_slot=active_enemy;instance->link_node=(unsigned)node;
        memcpy(instance->link_offset,&op->lox,12);
    }
    return slot;
}
int bhSetEffectTb(EF_WORK *ef,NJS_POINT3 *offset,unsigned char *link,int node) {
    return set_effect_table(ef,offset,link!=NULL,node);
}
int recvx_weapon_explosion_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,const float position[3],const float camera_direction[3],uint32_t *seed) {
    if(!state || !pool || !pool->manifest || !pool->graph || !generation || !position || !camera_direction || !seed)return -2;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]) || !isfinite(camera_direction[i]))return -2;
    if(bind(state,pool,generation))return -2;active_random=seed;
    cam.vx=camera_direction[0];cam.vy=camera_direction[1];cam.vz=camera_direction[2];
    NJS_POINT3 point;memcpy(&point,position,12);bhSetExplosionEffect(&point);
    const int result=failure?-1:0;unbind();return result;
}
int recvx_weapon_action_submit(RecvxWeaponFireState *state, RecvxEffectInstancePool *pool,
    uint64_t generation, const RecvxEffectSpawn *in)
{
    if (!state || !pool || !pool->manifest || !pool->graph || !generation || !in ||
        in->id != 2u || in->type != 9u || in->model_version != 1u) return -2;
    if (bind(state, pool, generation)) return -2;
    active_enemy = UINT32_MAX;
    EF_WORK request = {0};
    request.flg = in->flags; request.id = in->id; request.type = in->type;
    request.mdlver = in->model_version; request.flr_no = in->floor;
    request.ax = in->angle_x; request.ay = in->angle_y;
    memcpy(&request.px, in->position, 12); memcpy(&request.sx, in->scale, 12);
    int slot = bhSetEffectTb(&request, NULL, NULL, 0);
    if (slot >= 0) mirror((unsigned)slot);
    if (failure) slot = -2;
    unbind();
    return slot;
}

int recvx_weapon_impact_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,const RecvxEffectSpawn *in,const float offset[3],int node)
{
    const int linked_reload=in && (in->id==7u || (in->id==0u && in->type==10u));
    if(!state || !pool || !pool->manifest || !pool->graph || !generation || !in ||
       (!linked_reload && in->id!=11u && !(in->id==15u && in->type==2u && in->model_version==0u && !offset && !node) &&
        !(in->id==23u && in->model_version==1u && in->flags==1u && !offset && !node &&
          ((in->type==2u && in->floor==0) || (in->type==0u && in->floor==1))) &&
        !(in->id==2u && !node && ((in->type==3u && !in->model_version && in->flags==0x100001u && !in->floor && !offset) ||
          (in->type==7u && in->model_version==4u && !offset) ||
          (in->type==8u && in->model_version==3u && in->floor==0 && offset)))))
        return -2;
    if(bind(state,pool,generation))return -2;active_enemy=UINT32_MAX;
    EF_WORK request={0};request.flg=in->flags;request.id=in->id;request.type=in->type;
    request.mdlver=in->model_version;
    request.flr_no=(short)(linked_reload?in->floor:(unsigned char)in->floor);
    memcpy(&request.px,in->position,12);memcpy(&request.sx,in->scale,12);
    request.ax=in->angle_x;request.ay=in->angle_y;
    /* Resolve the player joint in the Effect pass after pose publication. */
    NJS_POINT3 local={0};
    if(offset)memcpy(&local,offset,sizeof(local));
    int slot=set_effect_table(&request,offset?&local:NULL,linked_reload,node);
    if(slot>=0)mirror((unsigned)slot);
    if(failure)slot=-2;
    unbind();return slot;
}
int recvx_weapon_event_effect(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned id,unsigned type,const float position[3],const float offset[3],
    int32_t ax,int32_t ay) {
    if(!state || !pool || !pool->manifest || !pool->graph || !generation || !position || !offset)return -2;
    /* bhEff113 defines three emitters (64, 196/225 and 128 fragments).
     * Room/event pickup glints use the same source pool with bhEff123;
     * type 0..5 retains its authored color table. */
    if((id!=113 && id!=123 && id!=398) || (id==113 ? type>2 : id==398 ? type>10 : type>5))return -1;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]) || !isfinite(offset[i]))return -2;
    if(bind(state,pool,generation))return -2;active_enemy=UINT32_MAX;
    EF_WORK request={0};request.flg=1;request.id=(uint16_t)id;request.type=(uint16_t)type;
    request.sx=request.sy=request.sz=1;request.ax=(short)ax;request.ay=(short)ay;
    memcpy(&request.px,position,12);
    const int slot=bhSetEffectTb(&request,(NJS_POINT3 *)offset,NULL,0);
    if(slot>=0){eff[slot].ax=ax;eff[slot].ay=ay;mirror((unsigned)slot);}
    /* bhHEffectSet ignores the original exhausted-pool result. Malformed
     * allocation remains a latched failure, not an exhausted-pool success. */
    fprintf(stderr,"Weapon source event effect: id=%u type=%u slot=%d allocation=%s\n",id,type,slot,slot>=0?"accepted":"exhausted");
    const int result=failure?-1:0;unbind();return result;
}
int bhCheckL2Wall(NJS_LINE *line,int attributes,float *length) {
    if(!active_room || !line || !length || attributes!=0x400){failure=1;return 0;}
    if(spotlight_jump_enabled) {
        const int result=spotlight_wall(line,(unsigned)attributes,length);
        if(result<0) {
            failure=1;
            longjmp(spotlight_escape,1);
        }
        return result;
    }
    return recvx_weapon_wall_source(line,(unsigned)attributes,length);
}
int bhCheckWallAttrB89(ATR_WORK *wall) {
    if(!wall){failure=1;return 0;}
    return recvx_weapon_wall_attr_source(wall);
}
int bhCheckInnerTriangle(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height) {
    RecvxRoomCollisionRecord view={0};
    view.flags=wall->flg;view.type=wall->type;view.id=wall->id;view.floor=wall->flr_no;
    view.attributes=wall->attr;memcpy(view.position,&wall->px,12);memcpy(view.extent,&wall->w,12);
    memcpy(view.parameters,&wall->prm0,4);int inside=0;
    if(recvx_player_collision_triangle_contains(&view,rom->h,(const float *)position,radius,height,&inside))failure=1;
    return inside;
}
int bhCheckBox(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height,unsigned mask) {
    RecvxRoomCollisionRecord view={0};memcpy(view.position,&wall->px,12);memcpy(view.extent,&wall->w,12);
    float out[3];int hit=0;
    if(recvx_player_collision_box(&view,rom->h,(const float *)position,radius,height,mask,out,&hit))failure=1;
    if(hit)memcpy(position,out,12);return hit;
}
void CallYakkyouSe(NJS_POINT3 *position,int number) {
    const int result=active_sound?active_sound(active_sound_context,(unsigned)number,(const float *)position):-1;
    if(result){fprintf(stderr,"Weapon casing sound required: number=%d result=%d position=%.4f,%.4f,%.4f\n",number,result,position->x,position->y,position->z);failure=1;}
}
int recvx_weapon_hide_magazine_hand_node(void)
{
    uint32_t *flags=active_hand_node_flags?active_hand_node_flags(active_sound_context,2u):NULL;
    if(flags) {
        *flags|=0x8u;
        return 1;
    }
    fprintf(stderr,"Native boundary failure: boundary=effect.magazine.hand-node caller=bhEff007 "
        "stage=%d room=%d generation=%llu node=2 partial_writes=retained\n",
        sys->stg_no,sys->rom_no,(unsigned long long)active->generation);
    failure=1;
    return 0;
}

int recvx_weapon_magazine_sound(const NJS_POINT3 *position)
{
    const int result=active_weapon_sound?
        active_weapon_sound(active_sound_context,259u,0u,(const float *)position):-1;
    if(!result)return 1;
    fprintf(stderr,"Native boundary failure: boundary=effect.magazine.sound caller=bhEff007 "
        "stage=%d room=%d generation=%llu number=259 result=%d partial_writes=retained\n",
        sys->stg_no,sys->rom_no,(unsigned long long)active->generation,result);
    failure=1;
    return 0;
}

void bhSetEffGunSpark(NJS_POINT3 *position,NJS_POINT3 *direction,uint32_t first,uint32_t last,int type) {
    if(!active_sparks || type<0){failure=1;return;}
    RecvxGunSparkCreation creation;
    const int slot=recvx_gun_spark_create(active_pool,(const float *)position,(const float *)direction,
        first,last,(unsigned)type,&creation);
    if(slot==-2){failure=1;return;}
    if(slot>=0){RecvxGunSparkWork *work=&active_sparks->slots[slot];memset(work,0,sizeof(*work));work->creation=creation;work->active=1;}
}
int recvx_weapon_fire_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t special,unsigned cut,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,
    int32_t angle,const float matrix[16]) {
    return recvx_weapon_fire_submit_ex(state,pool,room,sparks,generation,special,cut,enemy,
        node,weapon,hand,angle,matrix,0u,angle,NULL,NULL,NULL);
}
static int fire_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t special,unsigned cut,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,
    int32_t angle,const float matrix[16],unsigned player_id,int32_t body_yaw,
    int (*vibration)(void *,unsigned,unsigned),
    void *context,uint32_t *seed,RecvxWeaponEmitterMatrix provider,void *provider_context) {
    if(!state || !pool || !pool->manifest || !pool->graph || !room || !sparks || !generation ||
       (!provider && !matrix) || weapon>=23 || node>=256 || hand>255 || player_id>3u)return -2;
    /* Reuse original event tables and complete control/draw families. */
    if(enemy!=UINT32_MAX && !event_weapon_supported(weapon))return -1;
    if((enemy!=UINT32_MAX && enemy>=room->enemy_pool_count) ||
       ((WpnTab[weapon].flg&4u) && !room->light_count))return -1;
    if(!provider)for(unsigned i=0;i<16;++i)if(!isfinite(matrix[i]))return -2;
    if(bind(state,pool,generation))return -2;active_room=room;active_sparks=sparks;
    active_vibration=vibration;active_vibration_context=context;active_random=seed;
    active_enemy=enemy;sys->st_flg=special;sys->ply_id=(int)player_id;cam.ncut=(int)cut;
    const unsigned wall_count=room->collision.counts[0];
    if((wall_count && !room->collision.records[0]) || wall_count>65535u){unbind();return -2;}
    ATR_WORK *walls=wall_count?calloc(wall_count,sizeof(*walls)):NULL;
    if(wall_count && !walls){unbind();return -1;}
    int wall_result=0;
    for(unsigned i=0;i<wall_count;++i)if((wall_result=wall_view(&walls[i],&room->collision.records[0][i])))break;
    RecvxRoomCollisionRecord dynamic[64];size_t dynamic_count=0;char error[128];
    ATR_WORK moving[64];
    if(!wall_result && room->actor_graph_owner &&
       recvx_room_actor_graph_dynamic_walls(room,dynamic,64,&dynamic_count,error,sizeof(error)))wall_result=-1;
    for(unsigned i=0;!wall_result && i<dynamic_count;++i)wall_result=wall_view(&moving[i],&dynamic[i]);
    if(wall_result){free(walls);unbind();return wall_result;}
    rom->wal_n=(int)wall_count;rom->walp=walls;rom->h=room->state.height;
    sys->mwal_n=(int)dynamic_count;sys->mwalp=moving;
    memset(&emitter_light,0,sizeof(emitter_light));
    LGT_WORK *light=&emitter_light;rom->lgtp=light;
    O_WORK nodes[256]={0};
    if(!provider)memcpy(nodes[node].mtx,matrix,64);
    ML_WORK model={nodes};
    BH_PWORK parent={0};parent.mlwP=&model;parent.idx_ct=(int)enemy;parent.ay=body_yaw;
    if(enemy==UINT32_MAX)parent.stflg=0x40000000u;
    emitter_parent=&parent;emitter_nodes=nodes;emitter_node=node;
    emitter_provider=provider;emitter_context=provider_context;emitter_result=0;emitter_casing=0;
    emitter_jump_enabled=1;
    if(!setjmp(emitter_escape))bhSetGunFire(&parent,(int)weapon,(int)node,(int)hand,angle);
    emitter_jump_enabled=0;
    for(unsigned slot=0;slot<512;++slot)
        if(pool->instances[slot].native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE &&
           (pool->instances[slot].flags&1u))mirror(slot);
    if(light->flg) {
        RecvxRoomLightView *l=&room->lights[0];l->flags=light->flg;l->type=light->type;
        l->weapon_flash=1;
        l->aspect_speed=light->aspd;l->link_flags=light->lkflg;l->link_object=light->lkono;
        if(light->lkflg==1u && enemy==UINT32_MAX)l->link_number=light->lkno;
        else {
            unsigned record=0;for(;record<room->enemy_count;++record)if(room->enemy_pool_slot[record]==enemy)break;
            if(record==room->enemy_count)failure=1;
            else l->link_number=(int)record;
        }
        l->mode=(unsigned)light->mode;l->source=light->lsrc;l->r=light->r;l->g=light->g;l->b=light->b;
        l->near_range=light->nr;l->far_range=light->fr;l->lx=light->lx;l->ly=light->ly;l->lz=light->lz;
    }
    const int result=emitter_result?emitter_result:failure?-1:0;free(walls);unbind();return result;
}
int recvx_weapon_fire_submit_ex(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t special,unsigned cut,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,
    int32_t angle,const float matrix[16],unsigned player_id,int32_t body_yaw,
    int (*vibration)(void *,unsigned,unsigned),void *context,uint32_t *seed)
{
    return fire_submit(state,pool,room,sparks,generation,special,cut,enemy,node,weapon,hand,
        angle,matrix,player_id,body_yaw,vibration,context,seed,NULL,NULL);
}
static const float *parent_matrix(const RecvxEffectInstance *instance,const RecvxRoomRuntimeView *room,
    const RecvxRoomObjectWork *player,unsigned player_count) {
    if(instance->link_kind==1u)return player && instance->link_node<player_count?player[instance->link_node].matrix:NULL;
    if(instance->link_kind==3u || instance->link_kind==4u) {
        const unsigned index=instance->link_index;
        const RecvxRoomEntityView *entity=NULL;
        if(instance->link_kind==3u && index<room->object_count)entity=&room->objects[index];
        if(instance->link_kind==4u && index<room->item_count)entity=&room->items[index];
        return entity && entity->object_work && instance->link_node<entity->model_object_count?
            entity->object_work[instance->link_node].matrix:NULL;
    }
    const unsigned slot=instance->link_index;
    if(instance->link_kind!=2u || slot>=room->enemy_pool_count)return NULL;
    for(unsigned record=0;record<room->enemy_count;++record)if(room->enemy_pool_slot[record]==slot) {
        const unsigned n=room->actor_state[slot].model_number;
        const RecvxRoomEnemyContainer *c=&room->enemy_models[record];if(n>=c->model_count)return NULL;
        const RecvxRoomEnemyModel *m=&c->models[n];
        const RecvxRoomObjectWork *w=m->face_hierarchy?RECVX_ROOM_FACE_WORK(m->face_hierarchy):m->object_work;
        const unsigned count=m->face_hierarchy?m->face_hierarchy->count:m->object_count;
        return w && instance->link_node<count?w[instance->link_node].matrix:NULL;
    }
    return NULL;
}
void recvx_room_detail_parent_matrix(O_WRK *parent) {
    const uintptr_t begin=(uintptr_t)eff,address=(uintptr_t)parent;
    if(!active_room || !eff || address<begin || address-begin>=512u*sizeof(*eff) ||
       (address-begin)%sizeof(*eff)) {failure=1;return;}
    const unsigned slot=(unsigned)((address-begin)/sizeof(*eff));
    const RecvxEffectInstance *instance=&active_pool->instances[slot];
    const float *matrix=parent_matrix(instance,active_room,active_player,active_player_count);
    if(!matrix){failure=1;return;}
    njSetMatrix(NULL,matrix);
}
static int parent_live(const RecvxEffectInstance *instance,const RecvxRoomRuntimeView *room) {
    if(instance->link_kind==1u)return 1;
    if(instance->link_kind==2u && instance->link_index<room->enemy_pool_count)
        return (room->enemy_state[instance->link_index].flags&1u)!=0;
    if(instance->link_kind==3u && instance->link_index<room->object_count)
        return (room->object_state[instance->link_index].flags&1u)!=0;
    if(instance->link_kind==4u && instance->link_index<room->item_count)
        return (room->item_state[instance->link_index].flags&1u)!=0;
    return 0;
}
/* bhDrawPolEffect consumes exactly objP[mdlver].model, without traversing
 * children or applying the object's local transform. Preserve the CNK strips
 * and texture-list base; a degenerate second triangle fits the existing quad
 * submission seam without replacing the authored mesh with a billboard. */
static void weapon_polygon_draw(const O_WRK *op,const RecvxEffectInstance *instance) {
    const RecvxEffectObjectNode *node=instance->model_root;
    if(op->mdlver>0 && op->type==0u && node &&
       ((op->id==0u && op->mdlver==1) || (op->id==7u && op->mdlver<=2))) {
        const unsigned variant=(unsigned)op->mdlver;
        const RecvxEffectRuntimeManifest *manifest=active_pool->manifest;
        const RecvxEffectObjectGraph *graph=active_pool->graph;
        unsigned first=0;
        for(unsigned block=0;block<manifest->block_count;++block) {
            const unsigned count=manifest->blocks[block].object_count;
            if(graph->roots[block]==node) {
                node=variant<count && first+variant<graph->object_count?&graph->nodes[first+variant]:NULL;
                break;
            }
            first+=count;
        }
        if(node==instance->model_root)node=NULL;
    } else if(op->mdlver) {
        failure=1;return;
    }
    const RecvxEffectRuntimeModel *model=node?node->model:NULL;
    njUnitMatrix(NULL);njTranslate(NULL,op->px,op->py,op->pz);
    njRotateXYZ(NULL,op->ax,op->ay,op->az);njScale(NULL,op->sx,op->sy,op->sz);
    if(op->tex_id<0 || op->ani_ct<0){failure=1;return;}
    const unsigned n=recvx_effect_polygon_draws(active_pool->manifest,model,current,op->tex_id+op->ani_ct,
        active->draws+active->count,WEAPON_DRAWS-active->count);
    if(n==UINT32_MAX || n>WEAPON_DRAWS-active->count){failure=1;return;}
    for(unsigned i=0;i<n;++i) {
        active->draws[active->count+i].id=op->id;
        active->draws[active->count+i].type=op->type;
    }
    active->count+=n;
}
static int casing_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,int32_t angle,
    const float matrix[16],const float root[16],RecvxWeaponEmitterMatrix provider,void *provider_context) {
    if(!state || !pool || !pool->manifest || !pool->graph || !generation ||
       (!provider && (!matrix || !root)) || weapon>=23u || node>=256 || hand>255)return -2;
    if(!provider)for(unsigned i=0;i<16;++i)if(!isfinite(matrix[i]) || !isfinite(root[i]))return -2;
    /* Share fire_submit's evidenced event weapon family admission. */
    if(enemy!=UINT32_MAX && !event_weapon_supported(weapon))return -1;
    if(bind(state,pool,generation))return -2;active_enemy=enemy;
    O_WORK nodes[256]={0};
    if(!provider){memcpy(nodes[0].mtx,root,64);memcpy(nodes[node].mtx,matrix,64);}
    ML_WORK model={nodes};BH_PWORK parent={0};parent.mlwP=&model;parent.idx_ct=(int)enemy;
    emitter_parent=&parent;emitter_nodes=nodes;emitter_node=node;emitter_casing=1;
    emitter_provider=provider;emitter_context=provider_context;emitter_result=0;
    emitter_jump_enabled=1;
    if(!setjmp(emitter_escape))bhSetYakkyou(&parent,(int)weapon,(int)node,(int)hand,angle);
    emitter_jump_enabled=0;
    const int result=emitter_result?emitter_result:failure?-1:0;unbind();return result;
}
int recvx_weapon_casing_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,int32_t angle,
    const float matrix[16],const float root[16])
{
    return casing_submit(state,pool,generation,enemy,node,weapon,hand,angle,matrix,root,NULL,NULL);
}
int recvx_weapon_emitter_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t special,unsigned cut,unsigned node,unsigned weapon,unsigned hand,
    int32_t angle,int casing,RecvxWeaponEmitterMatrix matrix,void *matrix_context,
    unsigned player_id,int32_t body_yaw,int (*vibration)(void *,unsigned,unsigned),void *context,uint32_t *seed)
{
    if(!matrix || (casing!=0 && casing!=1))return -2;
    if(casing)return casing_submit(state,pool,generation,UINT32_MAX,node,weapon,hand,angle,
        NULL,NULL,matrix,matrix_context);
    return fire_submit(state,pool,room,sparks,generation,special,cut,UINT32_MAX,node,weapon,hand,
        angle,NULL,player_id,body_yaw,vibration,context,seed,matrix,matrix_context);
}
int recvx_weapon_casings_clear(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation)
{
    if(!state || !pool || !generation)return -2;
    if(active || eff)return -1;
    if(state->generation!=generation){memset(state,0,sizeof(*state));state->generation=generation;}
    if(state->materialization_revision==UINT64_MAX)return -1;
    ++state->materialization_revision;
    /* Flags/id are the existing shared effect admission view. Foreign slots
     * borrow only these scalars, never their controller payload or pointers.
     * Actor-owned slots reserve bit1 (not active bit0); the caller retires
     * their casings on the actor owner first. Weapon payloads/yk_ct survive. */
    eff=state->works;
    for(unsigned slot=0;slot<512;++slot) {
        eff[slot].flg=pool->instances[slot].flags;
        eff[slot].id=pool->instances[slot].id;
    }
    bhDeleteYakkyou();
    for(unsigned slot=0;slot<512;++slot) {
        RecvxEffectInstance *view=&pool->instances[slot];
        if(view->flags!=eff[slot].flg) {
            view->flags=eff[slot].flg;view->draw_enabled=0;
        }
    }
    eff=NULL;
    /* Keep packets already queued by the earlier Game task: the original
     * leaf only clears flags, and bhDrawPolEffect does not test active bit0.
     * The next effect tick rebuilds that derived queue without the casings. */
    return 0;
}
int recvx_weapon_retire_reload_casing(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned slot)
{
    if(!state || !pool || !generation || active || eff || state->generation!=generation ||
       state->materialization_revision==UINT64_MAX || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)
        return -1;
    RecvxEffectInstance *view=&pool->instances[slot];
    O_WRK *op=&state->works[slot];
    if(view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE || !(view->flags&1u) ||
       view->id!=0u || view->floor!=pool->casing_cursor || op->id!=0u ||
       !(op->flg&1u) || op->flr_no!=view->floor)
        return -1;
    ++state->materialization_revision;
    op->flg=0;
    view->flags=0;
    view->draw_enabled=0;
    return 0;
}

int recvx_weapon_fire_tick(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    const RecvxRoomRuntimeView *room,uint64_t generation,uint32_t special,uint32_t effect_flags,
    uint32_t *seed,const RecvxRoomObjectWork *player,unsigned player_count,
    const RecvxPlayerResource *appearance,uint32_t system_flags,
    uint32_t game_flags,uint32_t callback_flags,unsigned stage,unsigned room_number,const float camera_direction[3],
    const int32_t *effect_slow,RecvxWeaponCaseSound sound,
    int (*weapon_sound)(void *,unsigned,unsigned,const float[3]),
    uint32_t *(*hand_node_flags)(void *,unsigned),void *sound_context) {
#ifndef RECVX_DISTRIBUTION
    static double control_ms[231],draw_ms[231];
    static unsigned calls[231],profile_frames;
    const char *profile_value=getenv("RECVX_GAME_TICK_PROFILE");
    const int profiling=profile_value && !strcmp(profile_value,"1");
#endif
    if(!state || !pool || !room || !generation || !seed)return -2;
    if(bind(state,pool,generation))return -2;active_random=seed;
    if(!(special&8u) && !(effect_flags&1u)){unbind();return 0;}
    state->count=0;
    /* bhEffectKokuenSet uses the shared first-free 512 slots. Adopt only its
     * complete request once; velocity/UV/scale remain in this bhEff002 owner. */
    for(unsigned slot=0;slot<512u;++slot) {
        RecvxEffectInstance *v=&pool->instances[slot];
        if(!(v->flags&1u) || v->id!=2u || v->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)continue;
        if(v->flags!=1u || v->type!=1u || v->model_version!=0u || v->floor!=0 ||
            v->scale[0]!=4.0f || v->scale[1]!=4.0f || v->scale[2]!=4.0f ||
            v->base_scale[0]!=4.0f || v->base_scale[1]!=4.0f || v->base_scale[2]!=4.0f ||
            v->mode || v->counters[0] || v->counters[1] || v->link_kind) {
            fprintf(stderr,"Native boundary failure: boundary=effect.kokuen.admission caller=bhEff002 stage=%u room=%u generation=%llu slot=%u type=%u model=%u flags=0x%x\n",
                stage,room_number,(unsigned long long)generation,slot,(unsigned)v->type,(unsigned)v->model_version,v->flags);
            unbind();return -2;
        }
        O_WRK *op=&eff[slot];memset(op,0,sizeof(*op));
        op->flg=v->flags;op->id=v->id;op->type=v->type;op->mdlver=v->model_version;op->flr_no=v->floor;
        memcpy(&op->px,v->position,12);memcpy(&op->sx,v->scale,12);memcpy(&op->sxb,v->base_scale,12);
        op->ax=v->angle[0];op->ay=v->angle[1];op->az=v->angle[2];
        op->pn=4;op->tvp=op->tv;op->pvp=op->pv;
        for(unsigned i=0;i<4u;++i)memcpy(&op->tv[i].x,v->quad_position[i],12);
        memcpy(op->mtx,identity,64);
        v->native_owner=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE;
    }
    /* Persistent source work owns velocity, saved emitter origin, UV selector
     * and lifetime. Event writes arrive through the existing scalar instance
     * view; publishing below keeps that view aligned without a second tick. */
    for(unsigned slot=0;slot<512;++slot) {
        RecvxEffectInstance *v=&pool->instances[slot];
        if(!(v->flags&1u) || !room_source_id(v->id,v->type))continue;
        O_WRK *op=&eff[slot];
        if((v->id==398u && v->type>10u) || (v->id==113u && v->type>2u) ||
           (v->id==114u && (v->type!=0u || v->model_version>=55u))) {
            fprintf(stderr,"Native boundary failure: boundary=effect.fragment.admission caller=bhControlEffect stage=%u room=%u generation=%llu slot=%u id=%u type=%u model=%u\n",
                stage,room_number,(unsigned long long)generation,slot,v->id,v->type,v->model_version);
            unbind();return -2;
        }
        if(v->native_owner==RECVX_EFFECT_NATIVE_OWNER_NONE) {
            if(v->mode || v->counters[0] || v->counters[1]){unbind();return -2;}
            memset(op,0,sizeof(*op));op->id=v->id;op->pn=4;op->tvp=op->tv;op->pvp=op->pv;
            op->flr_no=v->floor;
            memcpy(&op->sxb,v->base_scale,12);
            if(v->id==113u || v->id==114u) {
                memcpy(&op->lox,v->link_offset,12);
                op->ax=v->angle[0];op->ay=v->angle[1];op->az=v->angle[2];
                op->lkono=(int)v->link_node;
            }
            for(unsigned i=0;i<4;++i)memcpy(&op->tv[i].x,v->quad_position[i],12);
            memcpy(op->mtx,identity,64);
            v->native_owner=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE;
        } else if(v->native_owner!=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE || op->id!=v->id) {
            unbind();return -2;
        }
        op->flg=v->flags;op->stflg=v->status_flags;op->type=v->type;op->mode1=v->mode1;
        op->mode0=v->mode;op->ct0=v->counters[0];op->ct1=v->counters[1];
        op->mdlver=v->model_version;
        memcpy(&op->px,v->position,12);memcpy(&op->sx,v->scale,12);
        /* Fragment velocity is source-owned after allocation. Angles are
         * published below so later authored Event angle writes still apply. */
        if(op->id!=113u && op->id!=114u && op->id!=221u)memcpy(&op->lox,v->link_offset,12);
        op->lkono=(int)v->link_node;
        op->ax=v->angle[0];op->ay=v->angle[1];op->az=v->angle[2];
    }
    unsigned live=0,collision_live=0;
    for(unsigned i=0;i<512;++i)if((pool->instances[i].flags&1u) &&
        pool->instances[i].native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE &&
        !(pool->instances[i].status_flags&0x1000000u)) {
        const RecvxEffectInstance *v=&pool->instances[i];
        ++live;
        /* Neither the valve nor its droplets and splashes query geometry. */
        if(v->id==115u || (v->id==15u && v->type<=1u))continue;
        if(v->id==125 || v->id==126 || (!(v->id==2u && ((v->type==9u && v->model_version==1u) ||
            (v->type==1u && v->model_version==0u && v->floor==0))) && v->id!=113 && v->id!=114 && v->id!=123 && v->id!=230 && v->id!=398 && v->id!=27 && !room_detail_id(v->id) && (!room_explosion_id(v->id) ||
            (v->id==165 && (v->type || v->mode1 || v->counters[0])))))++collision_live;
    }
    if(!live){unbind();return 0;}
    float launcher_matrix[16];
    active_room=(RecvxRoomRuntimeView *)room;active_player=player;active_player_count=player_count;
    active_appearance=appearance;active_launcher_matrix=launcher_matrix;
    if(room->effect_texture_owner_map_valid) {
        if(!room->effect_textures){unbind();return -1;}
        /* Call-local ABI projection; live SYS remains the authoritative writer. */
        for(unsigned id=0;id<450u;++id) {
            sys->ef_tn[id]=room->effect_textures->ef_tn[id];
            sys->ef_pbkb[id]=room->effect_textures->ef_pbkb[id];
        }
    } else if(room->effect_texture_attempted){unbind();return -1;}
    active_sound=sound;active_sound_context=sound_context;
    active_weapon_sound=weapon_sound;active_hand_node_flags=hand_node_flags;
    sys->st_flg=system_flags;sys->gm_flg=game_flags;sys->stg_no=(int)stage;sys->rom_no=(int)room_number;
    sys->sp_flg=special;sys->cb_flg=callback_flags;
    sys->effect_slow=effect_slow; /* Read only at the original slow branches. */
    if(!camera_direction){unbind();return -2;}
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(camera_direction[axis])){unbind();return -2;}
    cam.vx=camera_direction[0];cam.vy=camera_direction[1];cam.vz=camera_direction[2];
    const unsigned wall_count=collision_live?room->collision.counts[0]:0u;
    const unsigned floor_count=collision_live?room->collision.counts[2]:0u;
    if(wall_count>65535u || floor_count>65535u || (wall_count && !room->collision.records[0]) ||
       (floor_count && !room->collision.records[2])){unbind();return -2;}
    /* Glints and indicators have no wall/collision service dependency. */
    ATR_WORK *walls=collision_live?calloc((size_t)wall_count+floor_count+64u,sizeof(*walls)):NULL;
    if(collision_live && !walls){unbind();return -1;}
    int result=0;for(unsigned i=0;!result && collision_live && i<wall_count;++i)result=wall_view(&walls[i],&room->collision.records[0][i]);
    for(unsigned i=0;!result && collision_live && i<floor_count;++i)result=wall_view(&walls[wall_count+i],&room->collision.records[2][i]);
    RecvxRoomCollisionRecord dynamic[64];size_t dynamic_count=0;char error[128];
    if(!result && collision_live && room->actor_graph_owner && recvx_room_actor_graph_dynamic_walls(room,dynamic,64,&dynamic_count,error,sizeof(error)))result=-1;
    for(unsigned i=0;!result && i<dynamic_count;++i)result=wall_view(&walls[wall_count+floor_count+i],&dynamic[i]);
    if(result){fprintf(stderr,"Native boundary failure: boundary=weapon.effect.collision-projection stage=%u room=%u result=%d walls=%u floors=%u dynamic=%zu\n",stage,room_number,result,wall_count,floor_count,dynamic_count);free(walls);unbind();return result;}
    rom->h=room->state.height;rom->wal_n=(int)wall_count;rom->walp=walls;
    rom->flr_n=(int)floor_count;rom->flrp=walls?walls+wall_count:NULL;
    sys->mwal_n=(int)dynamic_count;sys->mwalp=walls?walls+wall_count+floor_count:NULL;
    ATR_WORK dynamic_floors[64];
    if(collision_live && (system_flags&0x40u) && room->actor_graph_owner) {
        RecvxRoomCollisionRecord misc[64],floors[64];
        RecvxRoomCollisionView view;
        result=recvx_room_actor_graph_dynamic_floors(room,misc,floors,&view,error,sizeof(error));
        for(unsigned i=0;!result && i<view.counts[2];++i)
            result=wall_view(&dynamic_floors[i],&floors[i]);
        if(result) {
            fprintf(stderr,"Native boundary failure: boundary=weapon.effect.water-floors "
                "stage=%u room=%u generation=%llu result=%d\n",stage,room_number,
                (unsigned long long)generation,result);
            free(walls);unbind();return result;
        }
        sys->mflr_n=(int)view.counts[2];sys->mflrp=dynamic_floors;
    }
    state->count=0;
    for(unsigned slot=0;slot<512 && !failure;++slot) {
        RecvxEffectInstance *instance=&pool->instances[slot];O_WRK *op=&eff[slot];
        if(!(instance->flags&1u) || instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE ||
           (instance->status_flags&0x1000000u))continue;
        if(op->id!=instance->id || (!room_source_id(op->id,op->type) && op->id!=229 && op->id!=2 && op->id!=3 && op->id!=7 && op->id!=14 && op->id!=15 && op->id!=11 && op->id!=0 && op->id!=113 && op->id!=114 && op->id!=23 && op->id!=24 && op->id!=25 && op->id!=27)){fprintf(stderr,"Native boundary failure: boundary=weapon.effect.work-identity stage=%u room=%u slot=%u source=%u view=%u owner=%u\n",stage,room_number,slot,op->id,instance->id,instance->native_owner);failure=1;break;}
        if((op->id==7u || (op->id==0u && op->type==10u)) &&
           (op->mode0<0 || (op->id==7u ? op->type || op->mdlver<0 || op->mdlver>2 ||
             op->mode0>2 : op->mdlver || op->mode0>5) ||
            (op->mode0==0 && (!(op->flg&0x80u) || instance->link_kind!=1u ||
             instance->link_node!=9u || op->lkono!=9)))) {
            fprintf(stderr,"Native boundary failure: boundary=effect.reload.work "
                "stage=%u room=%u generation=%llu slot=%u id=%u type=%u model=%d mode=%d\n",
                stage,room_number,(unsigned long long)generation,slot,op->id,op->type,op->mdlver,op->mode0);
            failure=1;break;
        }
        if(op->id==14u) {
            static const int end_frame[4]={7,3,5,0};
            if(op->type>3u || op->mode0<0 || op->mode0>1 || op->ct0<0 ||
               op->ct0>end_frame[op->type] || (op->mode0 && !op->exp0)) {
                fprintf(stderr,"Native boundary failure: boundary=weapon.effect.shotgun-flash caller=bhEff014 "
                    "stage=%u room=%u generation=%llu slot=%u type=%u mode=%d tick=%d\n",
                    stage,room_number,(unsigned long long)generation,slot,(unsigned)op->type,op->mode0,op->ct0);
                failure=1;break;
            }
        }
        if(op->id==398 && (op->type>10 || op->mode0<0 || op->mode0>1 || op->ct0<0 || op->ct0>8 || op->ct1<0 ||
            op->ct1>(op->type==0?12:op->type<=2?8:op->type<=6?7:6))) {failure=1;break;}
        if(op->id==230 && (op->mode0<0 || op->mode0>1 || op->lkono<0 ||
            op->ct0<0 || op->ct0>=(op->lkono%4==3 ? 3 : 8))) {
            fprintf(stderr,"Native boundary failure: boundary=effect.room-indicator.source caller=bhEff230 stage=%u room=%u generation=%llu slot=%u mode=%d tick=%d selector=%d\n",
                stage,room_number,(unsigned long long)generation,slot,op->mode0,op->ct0,op->lkono);
            failure=1;break;
        }
        if(op->id==159 && (op->type>2 || op->mode0<0 || op->mode0>1 || op->ct0<0 ||
            op->ct0>(op->type==1 ? 26 : 24))) {
            fprintf(stderr,"Native boundary failure: boundary=effect.room-explosion.source caller=bhEff159 stage=%u room=%u generation=%llu slot=%u mode=%d tick=%d\n",
                stage,room_number,(unsigned long long)generation,slot,op->mode0,op->ct0);
            failure=1;break;
        }
        if(op->id>=23 && op->id<=25) {
            if(op->mode0<0 || op->mode0>1 || op->ct0<0 ||
               (op->id==23 && op->ct0>15) || (op->id==24 && op->ct0>47) ||
               (op->id==25 && op->ct0>14) ||
               (op->mode0 && op->id!=23 && extra_index(state,pool,op->exp0)<0)) {
                fprintf(stderr,"Native boundary failure: boundary=effect.explosion.source dependency=effect-work-owner caller=bhEff%03u stage=%u room=%u generation=%llu slot=%u mode=%d tick=%d\n",
                    op->id,stage,room_number,(unsigned long long)generation,slot,op->mode0,op->ct0);
                failure=1;break;
            }
        }
        if(op->id==27u && (op->type || op->mdlver || op->flr_no ||
            op->mode0<0 || op->mode0>1 || op->ct0<0 || op->ct0>8 ||
            (op->mode0 ? extra_index(state,pool,op->exp0)<0 || op->func!=bhDraw027 :
                         op->exp0!=NULL || op->ct0!=0))) {
            fprintf(stderr,"Native boundary failure: boundary=weapon.launcher.flash.work "
                "caller=bhEff027 stage=%u room=%u generation=%llu slot=%u mode=%d tick=%d\n",
                stage,room_number,(unsigned long long)generation,slot,op->mode0,op->ct0);
            failure=1;break;
        }
        if(room_detail_id(op->id)) {
            /* Admit the complete source UV/counter domains before indexing.
             * Producer type0 is the authored hidden/reenable state. */
            const unsigned type=op->type?op->type:(unsigned)op->mode1;
            int invalid=op->mode0<0 || op->mode0>1;
            /* ID122's reached UV guard owns mode1 and its static token.
             * The shipped RM4020 selector3 consumes the adjacent PS2 record. */
            if(op->id==122)invalid|=op->type>6;
            if(op->id==125)invalid|=op->mode1<0 || op->mode1>7;
            if(op->id==126)invalid|=op->type>6 || op->mdlver>3 || op->ct0<0 ||
                op->ct0>(op->type<4?18:op->type==4?19:15);
            if((op->id==220 || op->id==240) && type)invalid|=op->lkono<1;
            if(op->id==221)invalid|=op->mdlver>=55;
            if(op->id==245)invalid|=type>4 || op->ct0<0 || op->ct0==INT32_MAX;
            if(op->id==246)invalid=op->type>1 || op->mdlver>1 || op->mode0<0 ||
                op->mode0>(op->type==0?2:1) || op->ct0<0 ||
                (op->mode0 && op->ct0>(op->type==1?16:op->mode0==2?23:7));
            if(op->id==242)invalid=op->mode0<0 || op->mode0>1 ||
                (op->mode0 && (op->ani_ct<0 || op->ani_ct>1 || op->ct0<0 || op->ct0>=(op->ani_ct?31:37)));
            if(op->id==243)invalid|=op->lkono<0 || op->ct0<0 || op->ct0>3 || op->ct1<0 || op->ct1>12;
            if(op->id==244)invalid|=op->ct0<0 || op->ct0>=INT32_MAX/3 || !isfinite(op->sz) || op->sz>=2147483648.0f;
            if(op->id==248) {
                const uintptr_t begin=(uintptr_t)eff,address=(uintptr_t)op->exp0;
                invalid|=address<begin || address-begin>=512u*sizeof(*eff) || (address-begin)%sizeof(*eff) ||
                    op->ct0<0 || op->ct0>15 || !isfinite(op->sy) || fabsf(op->sy)>=2147483520.0f;
            }
            if(op->id==249)invalid|=op->ct0<0 || op->ct0==INT32_MAX || op->ct1<0 || op->ct1>15 ||
                (op->mode0 && (int64_t)(op->ct0+1)*16>INT32_MAX);
            if(invalid) {
                fprintf(stderr,"Native boundary failure: boundary=effect.room-detail.source caller=bhEff%03u "
                    "stage=%u room=%u generation=%llu slot=%u type=%u mode=%d counters=%d/%d selector=%d\n",
                    op->id,stage,room_number,(unsigned long long)generation,slot,type,op->mode0,op->ct0,op->ct1,op->lkono);
                failure=1;break;
            }
        }
        O_WORK nodes[256];ML_WORK model={nodes};O_WRK parent={0};parent.mlwP=&model;
        if(instance->flags&0x80u) {
            memset(nodes,0,sizeof(nodes));
            const float *matrix=parent_matrix(instance,room,player,player_count);
            if(!matrix || instance->link_node>=256){failure=1;break;}
            const int linked_reload=op->id==7u || (op->id==0u && op->type==10u);
            const int linked_casing_smoke=op->id==2u && op->type==3u && op->mdlver==11;
            /* Ordinary brass also reads its wrist once before detaching. */
            const int linked_weapon=op->id==0u || linked_reload ||
                op->id==2u || op->id==3u || op->id==14u || op->id==229u;
            float wrist[16];
            if(appearance && appearance->appearance_data && linked_weapon && instance->link_kind==1u &&
               (instance->link_node==9u || instance->link_node==13u)) {
                if(recvx_player_appearance_joint(appearance,player,player_count,instance->link_node,wrist)) {
                    fprintf(stderr,"Native boundary failure: boundary=effect.weapon-appearance.joint "
                        "stage=%u room=%u generation=%llu slot=%u node=%u\n",
                        stage,room_number,(unsigned long long)generation,slot,instance->link_node);
                    failure=1;break;
                }
                matrix=wrist;
            }
            if(linked_reload) {
                unsigned element=0;
                while(element<16u && isfinite(matrix[element]))++element;
                if(element!=16u) {
                    fprintf(stderr,"Native boundary failure: boundary=effect.reload.joint "
                        "stage=%u room=%u generation=%llu slot=%u node=%u\n",
                        stage,room_number,(unsigned long long)generation,slot,instance->link_node);
                    failure=1;break;
                }
            }
            memcpy(nodes[instance->link_node].mtx,matrix,64);
            op->lkwkp=&parent;
            if(linked_reload || op->id==14u || linked_casing_smoke || op->id==123 || room_detail_id(op->id)) {
                /* bhControlEffect updates linked position before the callback.
                 * Casing smoke emits its detached child from that position. */
                if(parent_live(instance,room)) {
                    NJS_POINT3 offset={op->lox,op->loy,op->loz},position;
                    njCalcPoint(matrix,&offset,&position);memcpy(&op->px,&position,12);
                }
            }
        }
        source_system.ef_fncn=source_system.ef_trsn=source_system.ef_poln=source_system.ef_pncn=0;
#ifndef RECVX_DISTRIBUTION
        const unsigned profile_id=op->id;
        const clock_t control_start=profiling?clock():0;
#endif
        if(op->id==229)bhEff229(op);else if(op->id==2)bhEff002(op);else if(op->id==3)bhEff003(op);
        else if(op->id==15)bhEff015(op);else if(op->id==11)bhEff011(op);else if(op->id==113)bhEff113(op);
        else if(op->id==115 && op->type==0)bhEff115(op);
        else if(op->id==7)bhEff007(op);else if(op->id==14)bhEff014(op);
        else if(op->id==398)bhEff_Sub398(op);else if(op->id==114)bhEff114(op);else if(op->id==123)bhEff123(op);else if(op->id==230)bhEff230(op);else if(op->id==23)bhEff023(op);
        else if(op->id==122)bhEff122(op);else if(op->id==125)bhEff125(op);else if(op->id==126)bhEff126(op);
        else if(op->id==24)bhEff024(op);else if(op->id==25)bhEff025(op);
        else if(op->id==27)bhEff027(op);
        else if(op->id==158)bhEff158(op);else if(op->id==159)bhEff159(op);
        else if(op->id==164)bhEff164(op);else if(op->id==165)bhEff165(op);
        else if(op->id==220)bhEff220(op);else if(op->id==221)bhEff221(op);else if(op->id==240)bhEff240(op);
        else if(op->id==241)bhEff241(op);else if(op->id==242)bhEff242(op);
        else if(op->id==243) {
            /* Only the orientation controller consumes view-space axes.
             * Draw callbacks produce world packets for the native camera. */
            memcpy(cam.mtx,room->camera.view_matrix,sizeof(cam.mtx));
            bhEff243(op);memcpy(cam.mtx,identity,sizeof(cam.mtx));
        }
        else if(op->id==244)bhEff244(op);else if(op->id==245)bhEff245(op);
        else if(op->id==246)bhEff246(op);else if(op->id==247)bhEff247(op);
        else if(op->id==248)bhEff248(op);else if(op->id==249)bhEff249(op);else bhEff000(op);
#ifndef RECVX_DISTRIBUTION
        const clock_t control_end=profiling?clock():0;
#endif
        if(!failure && source_system.ef_fncn) {
            const int end_frame=op->id==3u && op->type==5u?2:op->id==3u && op->type==3u?4:3;
            if(op->id!=114 && op->id!=24 && op->id!=25 && op->id!=27 && op->id!=243 && op->id!=221 &&
               (op->ct0<1 || op->ct0>end_frame)){failure=1;break;}
            const unsigned before=state->count;
            if(op->id==114 || op->id==243 || op->id==221) {
                /* bhDraw114 uses room ef_tn[31], never system slot0.
                 * Resolve on each draw so room retirement cannot retain a
                 * former room's texture owner. Original work remains live. */
                const unsigned registration=op->id==114?31u:op->id==243?423u:(unsigned)op->tex_id;
                unsigned stream=UINT32_MAX,first=0,slots=0;
                if(!room_texture_selector(room,registration,&stream,&first,&slots) ||
                   op->tex_id!=(int)registration || op->ani_ct!=0 ||
                   (op->id==221 && registration!=417u && registration!=421u)) {
                    fprintf(stderr,"Native boundary failure: boundary=effect.callback.room-texture caller=bhDraw%03u stage=%u room=%u generation=%llu slot=%u registration=%u stream=%u texture=%d palette=%d\n",
                        op->id,stage,room_number,(unsigned long long)generation,slot,registration,stream,op->tex_id,op->ani_ct);
                    failure=1;break;
                }
                sys->ef_tn[registration]=(int)first;
                njSetMatrix(NULL,identity);
                draw_id=op->id;op->func(op);
                for(unsigned i=before;i<state->count;++i) {
                    RecvxEffect3DDraw *draw=&state->draws[i];
                    if(draw->texture_slot<first || draw->texture_slot-first>=slots){failure=1;break;}
                    draw->texture_slot=(uint16_t)(draw->texture_slot-first);
                    draw->texture_stream=stream;
                }
                if(failure)break;
            } else {
                if(op->id==27u) {
                    const unsigned first=pool->manifest->effect_texture_first[18];
                    if(first>=pool->manifest->texture_slot_count){failure=1;break;}
                    sys->ef_tn[18]=(int)first;
                }
                draw_id=op->id;op->func(op);
                if(op->id==3u)
                    for(unsigned i=before;i<state->count;++i)state->draws[i].type=op->type;
            }
        }
        const int kokuen=op->id==2u && op->type==1u && op->mdlver==0u;
        if(!failure && kokuen && source_system.ef_trsn) {
            /* Keep bhEff002's persistent work in this owner. Publish its reached
             * token and the draw fields to the common bhDrawTrsEffect3D queue. */
            if(source_system.ef_trsn!=1 || source_system.ef_trs[0]!=op ||
               source_system.ef_pncn || pool->trs3d_generation!=generation ||
               pool->trs3d_count>=RECVX_EFFECT_INSTANCE_CAPACITY) {
                fprintf(stderr,"Native boundary failure: boundary=effect.kokuen.trs caller=bhEff002 "
                    "stage=%u room=%u generation=%llu slot=%u count=%u source_count=%d "
                    "queue_generation=%llu partial_writes=retained replay=refused\n",
                    stage,room_number,(unsigned long long)generation,slot,pool->trs3d_count,
                    source_system.ef_trsn,(unsigned long long)pool->trs3d_generation);
                failure=1;
            } else {
                instance->texture_id=op->tex_id;
                instance->texture_animation=op->ani_ct;
                instance->blend_source=(uint8_t)op->bl_src;
                instance->blend_destination=(uint8_t)op->bl_dst;
                instance->angle[2]=op->az;
                for(unsigned corner=0;corner<4u;++corner) {
                    memcpy(instance->quad_position[corner],&op->tv[corner].x,3u*sizeof(float));
                    instance->quad_uv[corner][0]=op->tv[corner].u;
                    instance->quad_uv[corner][1]=op->tv[corner].v;
                    instance->quad_color[corner]=op->tv[corner].col;
                }
                /* Earlier adapted producers already walked the shared pool.
                 * Insert at the original slot ordinal within that subset. */
                unsigned at=pool->trs3d_count;
                while(at && pool->trs3d_slots[at-1u]>slot)--at;
                memmove(pool->trs3d_slots+at+1u,pool->trs3d_slots+at,
                    (pool->trs3d_count-at)*sizeof(pool->trs3d_slots[0]));
                pool->trs3d_slots[at]=(uint16_t)slot;
                ++pool->trs3d_count;
            }
        }
        if(!failure && !kokuen && (source_system.ef_trsn || source_system.ef_pncn) && !(op->flg&0x1000000u)) {
            unsigned stream=UINT32_MAX-1u,slot_number=0;
            if(op->id==398 || op->id==159 || op->id==230 || room_detail_id(op->id)) {
                /* Source ani_ct is checked against the real accepted room list. */
                const unsigned registration=op->id==398 ? 30u : op->id==230 ? 414u : op->id==159 ? 54u :
                    op->id==122 ? 41u : op->id==126 ? 35u :
                    op->id==242 ? 422u : op->id==244 ? 424u : op->id==246 ? 425u : op->id==248 ? 426u : 427u;
                const int palette_max=op->id==398?0:op->id==122?6:op->id==126?2:op->id==230?5:op->id==159 || op->id==244?3:op->id==249 || op->id==248?0:1;
                if(op->tex_id!=(int)registration || op->ani_ct<0 || op->ani_ct>palette_max){failure=1;break;}
                unsigned first=0,slots=0;
                if(!room_texture_selector(room,registration,&stream,&first,&slots) ||
                   (unsigned)op->ani_ct>=slots){
                    fprintf(stderr,"Native boundary failure: boundary=effect.room-texture.source caller=bhEff%03u stage=%u room=%u generation=%llu slot=%u registration=%u palette=%d\n",
                        op->id,stage,room_number,(unsigned long long)generation,slot,registration,op->ani_ct);
                    failure=1;break;
                }
                slot_number=(unsigned)op->ani_ct;
            } else if(op->id==15u || (op->id==11u && op->mdlver==0u)) {
                /* Water/impact sprites use authored room registrations31/33/34/36,
                 * outside the twenty-entry common effect atlas. Keep palette
                 * selection local to that live room texture owner. */
                unsigned first=0,slots=0;
                if(op->tex_id<0 || op->ani_ct<0 ||
                   !room_texture_selector(room,(unsigned)op->tex_id,&stream,&first,&slots) ||
                   (unsigned)op->ani_ct>=slots) {
                    fprintf(stderr,"Native boundary failure: boundary=effect.water.room-texture caller=bhEff%03u stage=%u room=%u generation=%llu slot=%u registration=%d palette=%d\n",
                        op->id,stage,room_number,(unsigned long long)generation,slot,op->tex_id,op->ani_ct);
                    failure=1;break;
                }
                slot_number=(unsigned)op->ani_ct;
            } else {
                if(op->tex_id<0 || (unsigned)op->tex_id>=sizeof(pool->manifest->effect_texture_first)/sizeof(pool->manifest->effect_texture_first[0]) || op->ani_ct<0 ||
                   (unsigned)(pool->manifest->effect_texture_first[op->tex_id]+op->ani_ct)>=pool->manifest->texture_slot_count){failure=1;break;}
                slot_number=pool->manifest->effect_texture_first[op->tex_id]+op->ani_ct;
            }
            if(op->id==14u || op->id==398 || op->id==230 || room_detail_id(op->id)) {
                /* bhDrawTrsEffect3D preserves linked/world transforms and
                 * source 0x100000 billboard selection for each family. */
                njPushMatrixEx();
                if(!(op->flg&0x80u) || (op->flg&0x200000u)) {
                    njUnitMatrix(NULL);njTranslate(NULL,op->px,op->py,op->pz);
                } else {
                    njSetMatrix(NULL,nodes[op->lkono].mtx);
                    njTranslate(NULL,op->lox,op->loy,op->loz);
                }
                njRotateXYZ(NULL,op->ax,op->ay,op->az);njGetMatrix(op->mtx);
                if(op->flg&0x100000u) {njUnitRotPortion(NULL);njRotateZ(NULL,op->az);}
                njScale(NULL,op->sx,op->sy,op->sz);
                blend[0]=(unsigned)op->bl_src;blend[1]=(unsigned)op->bl_dst;
                texture=slot_number;draw_id=op->id;
                const unsigned before=state->count;
                njDrawTexture3DEx(op->tv,op->pn,1);
                if(state->count>before) {
                    state->draws[before].texture_stream=stream;
                    state->draws[before].type=op->type;
                }
                njPopMatrixEx();
            } else {
                RecvxEffect3DDraw *d=next_draw();if(!d)break;
                d->id=op->id;d->type=op->type;if(op->id==123)d->angle_z=op->az;
                d->texture_stream=stream;d->texture_slot=(uint16_t)slot_number;
                d->blend_source=(uint8_t)op->bl_src;d->blend_destination=(uint8_t)op->bl_dst;
                d->vertex_colors=1;memcpy(d->position,&op->px,12);d->scale[0]=op->sx;d->scale[1]=op->sy;d->scale[2]=op->sz;
                for(unsigned i=0;i<4;++i) {
                    d->local_position[i][0]=op->tv[i].x;d->local_position[i][1]=op->tv[i].y;
                    d->uv[i][0]=op->tv[i].u;d->uv[i][1]=op->tv[i].v;d->corner_color[i]=op->tv[i].col;
                }
            }
        }
        if(!failure && source_system.ef_poln && !(op->flg&0x1000000u))weapon_polygon_draw(op,instance);
#ifndef RECVX_DISTRIBUTION
        if(profiling && profile_id<231) {
            control_ms[profile_id]+=(control_end-control_start)*1000.0/CLOCKS_PER_SEC;
            draw_ms[profile_id]+=(clock()-control_end)*1000.0/CLOCKS_PER_SEC;
            ++calls[profile_id];
        }
#endif
        if(failure)fprintf(stderr,"Weapon effect tick required: slot=%u id=%u mode=%d counters=%d/%d queues=%d/%d/%d flags=0x%08x\n",
            slot,op->id,op->mode0,op->ct0,op->ct1,sys->ef_fncn,sys->ef_trsn,sys->ef_poln,op->flg);
        op->lkwkp=NULL;mirror(slot);
        if(kokuen) {
            memcpy(instance->scale,&op->sx,12); /* Derived only; no type1 reimport. */
        }
        if(room_source_id(op->id,op->type)) {
            /* Retain the emitter stop bit until Event retires the water. */
            if(op->id==115u)instance->status_flags=op->stflg;
            instance->type=op->type;
            instance->mode1=(uint8_t)op->mode1;instance->angle[2]=op->az;
            instance->mode=(uint8_t)op->mode0;instance->counters[0]=op->ct0;instance->counters[1]=op->ct1;
        }
        if(op->id==398u || op->id==113u || op->id==114u || room_explosion_id(op->id) || room_detail_id(op->id)) {
            instance->type=op->type;
            instance->angle[0]=op->ax;instance->angle[1]=op->ay;
            memcpy(instance->scale,&op->sx,12);
            if(room_detail_id(op->id)) {
                instance->angle[2]=op->az;
                memcpy(instance->base_scale,&op->sxb,12);
            }
        }
    }
#ifndef RECVX_DISTRIBUTION
    if(profiling && ++profile_frames==120u) {
        for(unsigned i=0;i<231;++i)if(calls[i])fprintf(stderr,
            "Weapon effect profile: id=%u frames=120 calls=%u control_ms=%.3f draw_ms=%.3f\n",
            i,calls[i],control_ms[i]/120.0,draw_ms[i]/120.0);
        memset(control_ms,0,sizeof(control_ms));memset(draw_ms,0,sizeof(draw_ms));
        memset(calls,0,sizeof(calls));profile_frames=0;
    }
#endif
    if(depth)failure=1;result=failure?-1:0;free(walls);unbind();return result;
}
unsigned recvx_weapon_fire_draws(const RecvxWeaponFireState *state,RecvxEffect3DDraw *draws,unsigned capacity) {
    if(!state || (!draws && capacity))return 0;
    const unsigned n=state->count<capacity?state->count:capacity;
    if(n)memcpy(draws,state->draws,n*sizeof(*draws));return state->count;
}


#include "versions/ps2/runtime/effect_work_image.h"
typedef struct RecvxWeaponEffectImage {
    const RecvxWeaponFireState *owner;
    uint64_t generation,materialization_revision;
    O_WRK works[512];
    ExtraPayload extra[512];
    RecvxEffect3DDraw draws[WEAPON_DRAWS];
    unsigned count;
} RecvxWeaponEffectImage;
size_t recvx_weapon_effect_image_size(void){return sizeof(RecvxWeaponEffectImage);}
int recvx_weapon_effect_image(RecvxWeaponFireState *s,void *image,size_t bytes,int operation)
{
    if(!s || !image || bytes!=sizeof(RecvxWeaponEffectImage) || active || active_pool ||
       emitter_jump_enabled || eff || sys || rom)return -1;
    RecvxWeaponEffectImage *v=image;
    if(operation==RECVX_EFFECT_IMAGE_SAVE_WORK) {
        v->owner=s;v->generation=s->generation;
        v->materialization_revision=s->materialization_revision;
        memcpy(v->works,s->works,sizeof(v->works));
        memcpy(v->extra,s->extra,sizeof(v->extra));return 0;
    }
    if(v->owner!=s || v->generation!=s->generation ||
       v->materialization_revision!=s->materialization_revision)return -1;
    switch(operation) {
    case RECVX_EFFECT_IMAGE_CHECK:return 0;
    case RECVX_EFFECT_IMAGE_SAVE_QUEUES:
        memcpy(v->draws,s->draws,sizeof(v->draws));v->count=s->count;return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_WORK:
        memcpy(s->works,v->works,sizeof(v->works));
        memcpy(s->extra,v->extra,sizeof(v->extra));return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_QUEUES:
        memcpy(s->draws,v->draws,sizeof(v->draws));s->count=v->count;return 0;
    default:return -1;
    }
}
