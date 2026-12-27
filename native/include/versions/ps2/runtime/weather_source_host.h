#ifndef RECVX_WEATHER_SOURCE_HOST_H
#define RECVX_WEATHER_SOURCE_HOST_H
/* Host projections only. Never overlay PS2 O_WRK/SYS_WORK or on-disc data.
 * Only fields used by the pinned weather/smoke family are exposed here. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "versions/ps2/runtime/effect_runtime.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#define setentry recvx_weather_setentry
#define effinit recvx_weather_effinit
#define effset recvx_weather_effset
#define getuv recvx_weather_getuv
#define bhEffBG recvx_weather_effbg
#define bhEff2D recvx_weather_eff2d
#define bhDrawTrsEffect2D recvx_weather_draw_trs2d
#define njDrawTexture recvx_weather_draw_texture2d
#define njDrawTextureSub recvx_weather_draw_texture2d_sub
#define Ps2GlobalIndexTexLoad recvx_weather_stored_gidx
#define Ps2AddPrim2D recvx_weather_prim2d
#define bhGetGidx recvx_weather_get_gidx
#define bhEff008 recvx_weather_eff008
#define bhEff026 recvx_weather_eff026
#define bhEff010 recvx_weather_eff010
#define bhEff103 recvx_weather_eff103
#define bhEff119 recvx_weather_eff119
#define bhEff100 recvx_weather_eff100
#define bhEff101 recvx_weather_eff101
#define bhEff102 recvx_weather_eff102
#define bhEff105 recvx_weather_eff105
#define bhEff106 recvx_weather_eff106
#define bhEff107 recvx_weather_eff107
#define bhDraw107 recvx_weather_draw107
#define bhEff145 recvx_weather_eff145
#define bhEff146_Init recvx_weather_eff146_init
#define bhEff_Sub146 recvx_weather_eff146
#define bhEff154 recvx_weather_eff154
#define bhEff155 recvx_weather_eff155
#define bhEff162 recvx_weather_eff162
#define bhEff163 recvx_weather_eff163
#define bhEff176 recvx_weather_eff176
#define bhEff177 recvx_weather_eff177
#define bhEff178 recvx_weather_eff178
#define bhEff179 recvx_weather_eff179
#define bhEff180 recvx_weather_eff180
#define bhEff181 recvx_weather_eff181
#define bhEff201 recvx_weather_eff201
#define bhEff218 recvx_weather_eff218
#define bhEff222 recvx_weather_eff222
#define bhEff223 recvx_weather_eff223
#define bhEff231 recvx_weather_eff231
#define bhEff232 recvx_weather_eff232
#define bhEff233 recvx_weather_eff233
#define bhEff234 recvx_weather_eff234
#define bhEff182 recvx_weather_eff182
#define bhEff187 recvx_weather_eff187
#define bhEff188 recvx_weather_eff188
#define njSin recvx_weather_sin
#define njCos recvx_weather_cos
#define njFraction recvx_weather_fraction
#define bhSetEffectTb recvx_weather_set_table
#define bhSetExtraEffectWork recvx_weather_extra
#define bhCheckFloorEffect recvx_weather_floor
#define njPushMatrixEx recvx_weather_push
#define njPopMatrixEx recvx_weather_pop
#define njColorBlendingMode recvx_weather_blend
#define njSetMatrix recvx_weather_matrix
#define njUnitMatrix recvx_weather_unit
#define njTranslateEx recvx_weather_translate
#define njRotateEx recvx_weather_rotate
#define njRotateXYZ recvx_weather_rotate_xyz
#define njCalcVector recvx_weather_vector
#define njUnitRotPortion recvx_weather_unit_rot
#define njDrawLine3D recvx_weather_line
#define njDrawTexture3DEx recvx_weather_texture_draw
#define njSetTexture recvx_weather_texture
#define njSetTextureNum recvx_weather_texture_num
#define njTextureFilterMode recvx_weather_filter
typedef struct { float x,y,z; } NJS_POINT3;
typedef NJS_POINT3 NJS_VECTOR;
typedef uint32_t NJS_COLOR;
typedef struct { float x,y,z,u,v; uint32_t col; } NJS_TEXTURE_VTX;
typedef struct { float u,v,xs,ys; } UV_WORK;
typedef struct { float px,py,pz; short ax,ay; } ER_WORK;
typedef struct { NJS_POINT3 *p; NJS_COLOR *col; void *tex; int num; } NJS_POINT3COL;
typedef struct { int type,prm0; } ATR_WORK;
typedef struct O_WRK {
    uint32_t flg,stflg,gidx,mdflg;
    unsigned short id,type;
    unsigned char mode0,mode1,mode2,mode3;
    float mtx[1][16]; /* Eye emitter retains its original joint matrix. */
    int ct0,ct1,ct2,ct3,tex_id,bl_src,bl_dst,bank,ani_ct,lkono,flr_no,mdlver;
    float px,py,pz,sx,sy,sz,sxb,syb,spd,xn,yn,zn,gpy;
    int ax,ay,az;
    unsigned char *exp0;
    void (*func)(struct O_WRK *);
    NJS_TEXTURE_VTX tv[4];
    NJS_TEXTURE_VTX *tvp; /* Borrow of this projection's inline quad only. */
    int pn;
} O_WRK;
/* Same tag/member types/order as the original actor SYS.ef. This is a
 * compatible cross-translation-unit C type, never an O_WRK or disk overlay. */
typedef struct EF_WORK {
    unsigned int flg; unsigned short id,type; short flr_no; unsigned short mdlver;
    float px,py,pz,sx,sy,sz; short ay,ax;
} EF_WORK;
typedef struct {
    uint32_t sp_flg,gm_flg;
    RecvxWindState *wind; /* Call-scoped SYS borrow, no private wind copy. */
    int ef_pbkb[450],ef_tn[512],ef_tlist;
    O_WRK *ef_fnc[512],*ef_trs[512],*ef_trs2d[512],*ef_opq[512];
    int ef_fncn,ef_trsn,ef_trs2dn,ef_opqn;
} RecvxWeatherSourceSystem;
typedef struct { float wpx,wpy,wpz,vx,vy,vz,mtx[16]; } RecvxWeatherSourceCamera;
extern RecvxWeatherSourceSystem *recvx_weather_sys;
extern RecvxWeatherSourceCamera recvx_weather_cam;
#define sys recvx_weather_sys
#define cam recvx_weather_cam
#define rand recvx_weather_rand
int recvx_weather_rand(void);
float njSin(int angle);
float njCos(int angle);
float njFraction(float value);
/* NULL latches required at the reached source request; borrow ends on return. */
EF_WORK *recvx_weather_effect_request(void);
short recvx_weather_request_angle(int value);
int bhSetEffectTb(EF_WORK *,void *,void *,int);
void *bhSetExtraEffectWork(void);
ATR_WORK *bhCheckFloorEffect(int,float,float);
void njPushMatrixEx(void);
void njPopMatrixEx(void);
void njColorBlendingMode(int,int);
void njSetMatrix(void *,const float *);
void njUnitMatrix(void *);
void njTranslateEx(NJS_VECTOR *);
void njRotateEx(int *,int);
void njRotateXYZ(void *,int,int,int);
void njCalcVector(void *,NJS_POINT3 *,NJS_POINT3 *);
void njUnitRotPortion(void *);
void njDrawLine3D(NJS_POINT3COL *,int,int);
void njDrawTexture3DEx(NJS_TEXTURE_VTX *,int,int);
void njSetTexture(void *);
void njSetTextureNum(int);
void njTextureFilterMode(int);
void bhEffBG(O_WRK *);
int recvx_weather_bg_queue_admit(const O_WRK *);
void bhEff2D(O_WRK *);
void bhDrawTrsEffect2D(O_WRK *const *,int);
void njDrawTexture(NJS_TEXTURE_VTX *,int,uint32_t,int);
void njDrawTextureSub(NJS_TEXTURE_VTX *,int,int);
void Ps2GlobalIndexTexLoad(uint32_t);
void Ps2AddPrim2D(uint64_t,float [][4],int);
void recvx_weather_packet_word(float *,uint32_t);
int recvx_weather_2d_mirror_admit(const O_WRK *);
int recvx_weather_2d_polygon_admit(const NJS_TEXTURE_VTX *,int,int);
unsigned int bhGetGidx(O_WRK *);
int recvx_weather_2d_queue_admit(const O_WRK *);
void bhEff008(O_WRK *);
void bhEff026(O_WRK *);
int recvx_weather_gas_spawn(void);
void bhEff100(O_WRK *);
void bhEff101(O_WRK *);
void bhEff102(O_WRK *);
void bhEff106(O_WRK *);
void bhEff107(O_WRK *);
/* Host fields from pinned effsub5.h, with native pointers. */
typedef struct EFF5SNOWGRP {
    NJS_POINT3 *pPointTop;
    int lPointMax;
} EFF5SNOWGRP;
typedef struct EFF5SNOWRECT {
    unsigned flg,ulFrame;
    NJS_POINT3 AreaCenter;
    float fAreaSizeX,fAreaSizeY,fAreaSizeZ;
    float fAreaMinX,fAreaMaxX,fAreaMinY,fAreaMaxY,fAreaMinZ,fAreaMaxZ;
    int lSnowTotalMax;
    EFF5SNOWGRP SnowGrp[20];
    int lSnowGrpMax;
    NJS_VECTOR *pSnowVector;
    int lSnowExistPrev,lSnowExistCrnt,lSnowExistNext,lSnowTimerCnt,lSnowTimerMax;
    int *pSnowTexList;
    unsigned ulSnowTexNum;
    NJS_TEXTURE_VTX SnowModel[4];
} EFF5SNOWRECT;
void bhEff219(O_WRK *);
void DeleteEff5SnowRect(struct EFF5SNOWRECT *);
void DrawEff5SnowRect(O_WRK *);
EFF5SNOWRECT *recvx_weather_snow_header(void);
NJS_POINT3 *recvx_weather_snow_points(void);
void recvx_weather_snow_release(const void *);
void recvx_weather_snow_texture(const int *,unsigned);
void recvx_weather_snow_view_vector(NJS_VECTOR *);
int recvx_weather_snow_turn(const NJS_POINT3 *,float);
void recvx_weather_snow_quad(const NJS_TEXTURE_VTX *,const NJS_POINT3 *,int,int);
void bhDraw107(O_WRK *);
void bhEff105(O_WRK *);
int recvx_weather_thunder_sound(unsigned slot,int number);
int recvx_weather_thunder_random(void);
int recvx_weather_thunder_add(int value,int increment);
void recvx_weather_thunder_write(float value);
void bhEff145(O_WRK *);
void bhEff146_Init(O_WRK *);
void bhEff_Sub146(O_WRK *);
int recvx_eye_parent_matrix(O_WRK *);
void recvx_eye_point(const float *,const NJS_POINT3 *,float *);
RecvxEffectInstance *recvx_eye_child(int);
void bhEff154(O_WRK *);
void bhEff155(O_WRK *);
void getuv(unsigned char,O_WRK *);
void bhEff162(O_WRK *);
void bhEff163(O_WRK *);
void bhEff176(O_WRK *);
void bhEff177(O_WRK *);
void bhEff178(O_WRK *);
RecvxEffectInstance *recvx_plane_child(int);
int recvx_weather_trs_queue_admit(const O_WRK *);
void bhEff179(O_WRK *);
void bhEff180(O_WRK *);
int recvx_weather_uv_admit(const O_WRK *, const UV_WORK *, size_t);
int recvx_weather_random_available(void);
int recvx_weather_cadence_admit(float);
int recvx_weather_source_failed(void);
void recvx_weather_source_reject(void);
void bhEff201(O_WRK *);
void bhEff218(O_WRK *);
void bhEff010(O_WRK *);
void bhEff103(O_WRK *);
void bhEff119(O_WRK *);
RecvxRoomEquipmentEffectFields *recvx_steam_fields(void);
int recvx_steam_allocate(const RecvxRoomEquipmentEffectFields *);
int recvx_steam_angle_y(int,int);
int recvx_steam_i32_add(int,int);
int recvx_steam_uv_admit(const O_WRK *,const UV_WORK *,size_t);
void bhEff222(O_WRK *);
void bhEff223(O_WRK *);
RecvxRoomEquipmentEffectFields *recvx_particle_fields(void);
int recvx_particle_allocate(const RecvxRoomEquipmentEffectFields *);
int recvx_particle_assign_int(float,int *);
int recvx_particle_alpha_admit(const O_WRK *);
void recvx_particle_push(void);
void recvx_particle_unit(void);
void recvx_particle_rotate_x(int);
void recvx_particle_rotate_z(int);
void recvx_particle_point(O_WRK *);
void recvx_particle_pop(void);
void bhEff181(O_WRK *);
void bhEff182(O_WRK *);
void bhEff187(O_WRK *);
void bhEff188(O_WRK *);
void bhEff231(O_WRK *);
void bhEff232(O_WRK *);
void bhEff233(O_WRK *);
void bhEff234(O_WRK *);
#endif
