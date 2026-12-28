#ifndef RECVX_WEAPON_FIRE_SOURCE_HOST_H
#define RECVX_WEAPON_FIRE_SOURCE_HOST_H
/* Scalar host views only; never overlay PS2 BH_PWORK, O_WRK or disk bytes. */
#include <stdint.h>
#define bhSetGunFire recvx_weapon_source_set_fire
#define bhSetYakkyou recvx_weapon_source_casing
#define bhDeleteYakkyou recvx_weapon_source_delete_casings
#define bhEff000 recvx_weapon_source_case_tick
#define bhEff007 recvx_weapon_source_magazine_tick
#define bhCheckWallType recvx_weapon_wall_type
#define bhSetWallRefAngle recvx_weapon_wall_reflect
#define bhCheckWallRefAngle recvx_weapon_wall_check_reflect
#define setentry recvx_weapon_room_setentry
#define effinit recvx_weapon_room_effinit
#define effset recvx_weapon_room_effset
#define bhEff158 recvx_weapon_source_eff158
#define bhEff159 recvx_weapon_source_eff159
#define bhEff164 recvx_weapon_source_eff164
#define bhEff165 recvx_weapon_source_eff165
#define bhGetGroundPosition recvx_weapon_ground
#define bhCheckInnerTriangle3 recvx_weapon_triangle3
#define bhCheckBox recvx_weapon_box
#define bhCheckWater recvx_weapon_water
#define CallYakkyouSe recvx_weapon_case_sound
#define njSinCos recvx_weapon_sincos
#define PI_2 6.283185307179586f
#define bhEff002 recvx_weapon_source_smoke
#define bhEff003 recvx_weapon_source_muzzle
#define bhDrawWeaponEffect recvx_weapon_source_draw_muzzle
#define bhEff113 recvx_weapon_source_fragment_burst
#define bhEff114 recvx_weapon_source_fragment_tick
#define bhEff115 recvx_weapon_source_water_emitter
#define bhEff123 recvx_weapon_source_pickup_glint
#define bhEff122 recvx_room_source_decal
#define bhEff125 recvx_room_source_dust_emitter
#define bhEff126 recvx_room_source_dust_particle
#define bhEff230 recvx_weapon_source_room_indicator
#define bhEff220 recvx_room_source_fragment_emitter417
#define bhEff221 recvx_room_source_fragment
#define bhDrawEff221 recvx_room_source_draw_fragment
#define bhEff240 recvx_room_source_fragment_emitter
#define bhEff241 recvx_room_source_burst_emitter
#define bhEff242 recvx_room_source_burst_particle
#define bhEff243 recvx_room_source_oriented_animation
#define bhDrawEff243 recvx_room_source_draw_oriented_animation
#define bhEff244 recvx_room_source_detail_animation
#define bhEff245 recvx_room_source_water_emitter
#define bhEff246 recvx_room_source_water_particle
#define bhEff247 recvx_room_source_jet_emitter
#define bhEff248 recvx_room_source_jet_particle
#define bhEff249 recvx_room_source_detail_pulse
#define bhDraw114 recvx_weapon_source_fragment_draw
#define bhSetExplosionEffect recvx_weapon_source_explosion
#define bhEff023 recvx_weapon_source_burst
#define bhEff024 recvx_weapon_source_trail
#define bhDraw024 recvx_weapon_source_draw_trail
#define bhEff025 recvx_weapon_source_flame
#define bhDraw025 recvx_weapon_source_draw_flame
#define bhEff027 recvx_weapon_source_launcher_flash
#define bhDraw027 recvx_weapon_source_draw_launcher_flash
#define bhSetExtraEffectWork recvx_weapon_extra_allocate
#define njUnitRotPortion recvx_weapon_billboard
#define njControl3D recvx_weapon_control3d
#define bhEff011 recvx_weapon_source_debris
#define bhEff014 recvx_weapon_source_shotgun_flash
#define njSin recvx_weapon_sine
#define njCos recvx_weapon_cosine
#define bhEff229 recvx_weapon_source_flash
#define bhDrawWeaponEffect2 recvx_weapon_source_draw
#define WpnTab recvx_weapon_source_table
#define WpnEffTab recvx_weapon_source_effects
#define sys recvx_weapon_source_system
#define rom recvx_weapon_source_room
#define cam recvx_weapon_source_camera
#define eff recvx_weapon_source_instances
#define njPushMatrixEx recvx_weapon_push
#define njPopMatrixEx recvx_weapon_pop
#define njUnitMatrix recvx_weapon_unit
#define njSetMatrix recvx_weapon_matrix
#define njGetMatrix recvx_weapon_get_matrix
#define njTranslateEx recvx_weapon_translate_ex
#define njRotateEx recvx_weapon_rotate_ex
#define njScaleEx recvx_weapon_scale_ex
#define njDrawTexture3DHEx recvx_weapon_quad_h
#define njMultiMatrix recvx_weapon_multiply
#define njTranslate recvx_weapon_translate
#define njRotateXYZ recvx_weapon_rotate_xyz
#define njRotateX recvx_weapon_rotate_x
#define njRotateY recvx_weapon_rotate_y
#define njRotateZ recvx_weapon_rotate_z
#define njScale recvx_weapon_scale
#define njCalcPoint recvx_weapon_point
#define njCalcVector recvx_weapon_vector
#define bhObj006 recvx_object_source_spotlight
#define njGetPlaneNormal2 recvx_object_plane_normal
#define npClrTranslate recvx_object_clear_translation
#define njTransposeMatrix recvx_object_transpose
#define njSetTexture recvx_weapon_texture
#define njSetTextureNum recvx_weapon_texture_num
#define njTextureFilterMode recvx_weapon_filter
#define njColorBlendingMode recvx_weapon_blend
#define njDrawTexture3DEx recvx_weapon_quad
#define bhSetEffectTb recvx_weapon_set_table
#define bhCheckL2Wall recvx_weapon_wall
#define bhCheckWallAttrB89 recvx_weapon_wall_effect
#define bhSetEffGunSpark recvx_weapon_spark
#define StartVibrationEx recvx_weapon_vibration
#define rand recvx_weapon_random
#define bhCheckInnerTriangle recvx_weapon_triangle
typedef struct { float x,y,z; } NJS_POINT3;
typedef NJS_POINT3 NJS_VECTOR;
typedef struct { float px,py,pz,vx,vy,vz; } NJS_LINE;
typedef struct { float x,y,z,u,v; uint32_t col; } NJS_TEXTURE_VTX;
typedef struct { float x,y,z,u,v; uint32_t bcol,ocol; } NJS_TEXTUREH_VTX;
typedef struct { float x,y,z; uint32_t col; } NJS_POLYGON_VTX;
typedef struct { float u,v,xs,ys; } UV_WORK;
typedef struct {
    unsigned char flg,type,id; signed char flr_no; uint32_t attr;
    float px,py,pz,w,h,d; unsigned char prm0,prm1,prm2,prm3;
} ATR_WORK;
typedef struct { float mtx[16]; } O_WORK;
typedef struct { int ang[3]; } NJS_CNK_OBJECT;
typedef struct { O_WORK *owP; NJS_CNK_OBJECT *objP; } ML_WORK;
typedef struct { uint32_t stflg,at_flg; int idx_ct,ay; ML_WORK *mlwP; } BH_PWORK;
/* Same tag and member types as the pinned actor EF_WORK. This scalar C
 * type is compatible across translation units; no foreign layout cast. */
typedef struct EF_WORK {
    unsigned int flg; unsigned short id,type; short flr_no; unsigned short mdlver;
    float px,py,pz,sx,sy,sz; short ay,ax;
} EF_WORK;
typedef struct {
    uint32_t flg,atack_ct,fend_ct,at_cct;
    short ef_yct,act_ct0,act_ct1,act_ct2;
    float r,l,rn,rmax; NJS_POINT3 wp_fps1,wp_fps2,wp_cps;
    unsigned char ltp,lr,lg,lb; unsigned short lnr,lfr;
    float hrate,ef_scale; short snd_wpno,hiteff;
    unsigned short seno0,seno1; signed char vib_tp,vib_ct,reserve1,reserve2;
} WPN_TAB;
typedef struct O_WRK {
    uint32_t flg,stflg,mdflg; unsigned short id,type;
    int flr_no,mdlver,mode0,mode1,ct0,ct1,ct2,ct3,tex_id,bl_src,bl_dst,ani_ct,lkono,pn;
    float px,py,pz,sx,sy,sz,sxb,syb,szb,spd,xn,yn,zn,lox,loy,loz;
    int ax,ay,az,axp,ayp,azp,aspd,bank;
    float aox,aoy,aoz,gpx,gpy,gpz;
    float mtx[16]; void *lkwkp,*pvp; unsigned char *exp0; ML_WORK *mlwP;
    void (*func)(struct O_WRK *);
    NJS_TEXTURE_VTX tv[4],*tvp;
    /* Source overlays pv/tv scratch for four H vertices; retain typed host
     * storage large enough for that view without PS2 pointer/layout overlays. */
    union { NJS_POLYGON_VTX pv[4]; NJS_TEXTUREH_VTX hv[4]; float pellet_angles[16]; }; char jno[16];
} O_WRK;
typedef struct {
    /* Host scalar projection, not the PS2 0xe0 disk layout. Lamp fields are
     * borrowed for one source call; RecvxRoomLightView retains state. */
    uint32_t flg,type; int aspd,lkflg,lkno,lkono,mode,lsrc;
    float r,g,b,nr,fr,lx,ly,lz; void *light;
    float px,py,pz;
    int wax,way,waz,ct0;
    float spc,dif,amb;
} LGT_WORK;
typedef struct {
    int32_t *casing_cursor; /* Call-scoped shared effect-pool borrow. */
    int ply_id,ef_tlist,ef_tn[512],ef_pbkb[512],ef_fncn,ef_trsn,ef_pncn;
    NJS_POINT3 apos; ATR_WORK *ahtp;
    O_WRK *ef_fnc[512],*ef_trs[512],*ef_pnc[512];
    uint32_t sp_flg,cb_flg;
    uint32_t st_flg,gm_flg; int mwal_n; ATR_WORK *mwalp;
    int stg_no,rom_no;
    const int32_t *effect_slow; /* Call-scoped live SYS borrow; no scalar copy. */
    int mflr_n,ef_poln; ATR_WORK *mflrp,*htp; O_WRK *ef_pol[512];
} RecvxWeaponSourceSystem;
/* NULL latches required; generated reached guards return to normal cleanup. */
EF_WORK *recvx_weapon_effect_request(void);
int recvx_weapon_effect_slow(int *value);
int recvx_weapon_effect_slow_divisor(int numerator,int divisor);
typedef struct { LGT_WORK *lgtp; float h; int wal_n; ATR_WORK *walp; int flr_n; ATR_WORK *flrp; LGT_WORK *evlp; } RecvxWeaponSourceRoom;
typedef struct { float mtx[16]; int ncut; float vx,vy,vz; float wpx,wpy,wpz; } RecvxWeaponSourceCamera;
void bhObj006(O_WRK *);
/* Reached original event-light read, after the spotlight node write. */
LGT_WORK *recvx_spotlight_event_light(int index);
void recvx_spotlight_rotate_node(O_WRK *object,unsigned node);
void recvx_spotlight_write_node2(O_WRK *object,int angle);
void bhEff220(O_WRK *);
void bhEff221(O_WRK *);
void bhDrawEff221(O_WRK *);
void bhEff240(O_WRK *);
void bhEff241(O_WRK *);
void bhEff242(O_WRK *);
void bhEff243(O_WRK *);
void bhDrawEff243(O_WRK *);
void bhEff244(O_WRK *);
void bhEff245(O_WRK *);
void bhEff246(O_WRK *);
void bhEff247(O_WRK *);
void bhEff248(O_WRK *);
void bhEff249(O_WRK *);
void recvx_room_detail_child_plane(int,int);
void recvx_room_detail_invalid_selector(void);
void recvx_room_detail_parent_matrix(O_WRK *);
const float *recvx_weapon_emitter_matrix(BH_PWORK *,int);
void recvx_room_source_lamp_tick(LGT_WORK *,float color[3],float direction[3],uint32_t thunder);
void npClrTranslate(void);
void njTransposeMatrix(void *);
void njGetPlaneNormal2(NJS_POINT3 *,NJS_POINT3 *,NJS_POINT3 *,NJS_VECTOR *);
extern const WPN_TAB WpnTab[23];
extern EF_WORK WpnEffTab[23][4];
extern RecvxWeaponSourceSystem *sys;
extern RecvxWeaponSourceRoom *rom;
extern RecvxWeaponSourceCamera cam;
extern O_WRK *eff;
void bhSetGunFire(BH_PWORK *,int,int,int,int);
void bhSetYakkyou(BH_PWORK *,int,int,int,int);
void bhDeleteYakkyou(void);
void bhEff000(O_WRK *);
void bhEff007(O_WRK *);
int recvx_weapon_hide_magazine_hand_node(void);
int recvx_weapon_magazine_sound(const NJS_POINT3 *position);
ATR_WORK *bhCheckWallType(NJS_POINT3 *,unsigned,float,float);
void bhSetWallRefAngle(ATR_WORK *,NJS_POINT3 *,float,float,int *);
ATR_WORK *bhCheckWallRefAngle(NJS_POINT3 *,unsigned,float,float,int *);
int setentry(unsigned short,unsigned short,O_WRK *);
void effinit(O_WRK *);
void effset(O_WRK *,UV_WORK *,unsigned short);
void bhEff158(O_WRK *);
void bhEff159(O_WRK *);
void bhEff164(O_WRK *);
void bhEff165(O_WRK *);
float bhGetGroundPosition(NJS_POINT3 *);
int bhCheckInnerTriangle3(ATR_WORK *,NJS_POINT3 *);
int bhCheckBox(ATR_WORK *,NJS_POINT3 *,float,float,unsigned);
ATR_WORK *bhCheckWater(NJS_POINT3 *);
void CallYakkyouSe(NJS_POINT3 *,int);
void njSinCos(int,float *,float *);
void bhEff002(O_WRK *);
void bhEff003(O_WRK *);
void bhDrawWeaponEffect(O_WRK *);
void bhEff113(O_WRK *);
void bhEff114(O_WRK *);
void bhEff115(O_WRK *);
void bhEff123(O_WRK *);
void bhEff_Sub398(O_WRK *);
void bhEff122(O_WRK *);
void bhEff125(O_WRK *);
void bhEff126(O_WRK *);
void bhEff230(O_WRK *);
void recvx_item_source_highlight_tick(O_WRK *);
void recvx_item_source_light_vector(int,int,int,NJS_VECTOR *);
void bhDraw114(O_WRK *);
void bhSetExplosionEffect(NJS_POINT3 *);
void bhEff023(O_WRK *);
void bhEff024(O_WRK *);
void bhDraw024(O_WRK *);
void bhEff025(O_WRK *);
void bhDraw025(O_WRK *);
void bhEff027(O_WRK *);
void bhDraw027(O_WRK *);
const float *recvx_weapon_launcher_joint(void);
void *bhSetExtraEffectWork(void);
void recvx_weapon_extra_release(unsigned char *);
void njUnitRotPortion(void *);
void njControl3D(unsigned);
void bhEff011(O_WRK *);
void bhEff014(O_WRK *);
void bhEff015(O_WRK *);
float njSin(int);
float njCos(int);
void bhEff229(O_WRK *);
void bhDrawWeaponEffect2(O_WRK *);
void njPushMatrixEx(void);
void njPopMatrixEx(void);
void njUnitMatrix(void *);
void njSetMatrix(void *,const void *);
void njGetMatrix(void *);
void njMultiMatrix(void *,const void *);
void njTranslate(void *,float,float,float);
void njRotateXYZ(void *,int,int,int);
void njRotateX(void *,int);
void njRotateY(void *,int);
void njRotateZ(void *,int);
void njScale(void *,float,float,float);
void njCalcPoint(const void *,const NJS_POINT3 *,NJS_POINT3 *);
void njCalcVector(const void *,const NJS_POINT3 *,NJS_POINT3 *);
void njSetTexture(void *);
void njSetTextureNum(int);
void njTextureFilterMode(int);
void njColorBlendingMode(int,int);
void njDrawTexture3DEx(NJS_TEXTURE_VTX *,int,int);
void njDrawTexture3DHEx(NJS_TEXTUREH_VTX *,int,int);
void njTranslateEx(NJS_VECTOR *);
void njRotateEx(int *,int);
void njScaleEx(NJS_VECTOR *);
int bhSetEffectTb(EF_WORK *,NJS_POINT3 *,unsigned char *,int);
int bhCheckL2Wall(NJS_LINE *,int,float *);
int bhCheckWallAttrB89(ATR_WORK *);
int recvx_weapon_wall_source(NJS_LINE *,unsigned,float *);
int recvx_weapon_wall_attr_source(ATR_WORK *);
int bhCheckInnerTriangle(ATR_WORK *,NJS_POINT3 *,float,float);
void bhSetEffGunSpark(NJS_POINT3 *,NJS_POINT3 *,uint32_t,uint32_t,int);
void StartVibrationEx(int,int);
int rand(void);
#endif
