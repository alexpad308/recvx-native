/* Included by camera.c: one authoritative CAM_WORK, call-scoped disk projection. */
#include "versions/ps2/runtime/player_resource.h"
#include "actor_source_types.h"
#include "active_camera_source.inc"

/* Same scalar work as the actor graph. Camera borrows it only during a source
 * call; the SYS startup owner allocates 124 bytes and retires after graphs. */
_Static_assert(sizeof(EXP_WORK)==0x7c && _Alignof(EXP_WORK)==4,
    "camera borrows the source EXP_WORK scalar extent/alignment");
_Static_assert(offsetof(EXP_WORK,plx)==0x60 && offsetof(EXP_WORK,ply)==0x64 &&
    offsetof(EXP_WORK,plz)==0x68, "camera source target fields");

static int camera_expansion_owner(EXP_WORK **owner,char *error,size_t error_size)
{
    if(!sys || !sys->plexwp) {
        if(error&&error_size)snprintf(error,error_size,"camera.expansion: live SYS.plexwp owner required");
        return -1;
    }
    if((uintptr_t)sys->plexwp % _Alignof(EXP_WORK)) {
        if(error&&error_size)snprintf(error,error_size,"camera.expansion: native EXP_WORK alignment malformed");
        return -2;
    }
    *owner=(EXP_WORK *)sys->plexwp;
    return 0;
}

_Static_assert(sizeof(CAM_WRK)==0xc4 && sizeof(CUT_WRK)==0x20,"PS2 camera disk scalars");
_Static_assert(sizeof(CUT_WORK)==0x2b0 && offsetof(CUT_WORK,cam)==0x28,
    "x64 CUT pointer projection, never a disk overlay (PS2 0x2a8/cam+0x20)");

static int camera_decode_cut(const RecvxRoomResourceView *resource,unsigned index,
    CUT_WORK *cut,CUT_WRK areas[255],int require_area_bounds,char *error,size_t error_size)
{
    if(!resource || !resource->data || resource->root_offset>resource->size ||
        resource->size-resource->root_offset<4 || index>=resource->counts[0])return -2;
    uint32_t table;memcpy(&table,resource->data+resource->root_offset,4);
    const uint64_t offset=(uint64_t)table+(uint64_t)index*0x2a8u;
    if(offset>resource->size || resource->size-(size_t)offset<0x2a8u)return -2;
    const unsigned char *raw=resource->data+(size_t)offset;
    uint32_t area;memcpy(&area,raw+4,4);
    if(area>resource->size || resource->size-area<(size_t)raw[3]*0x20u)return -2;
    memset(cut,0,sizeof(*cut));
    cut->flg=raw[0];cut->type=raw[1];cut->flr_no=(char)raw[2];cut->ctab_n=raw[3];
    if(resource->cut_enabled_override && index<resource->cut_override_count) {
        if(resource->cut_enabled_override[index]==1u)cut->flg&=~1u;
        if(resource->cut_enabled_override[index]==2u)cut->flg|=1u;
    }
    cut->cuttp=areas;
    memcpy(&cut->cx,raw+8,24);memcpy(cut->cam,raw+0x20,sizeof(cut->cam));
    memcpy(areas,resource->data+area,(size_t)cut->ctab_n*sizeof(*areas));
    /* bhInitActiveCamera/bhControlActiveCamera preserve signed cw/cd.
     * Match the room snapshot: reject zero divisors, not negative extents. */
    const CAM_WRK *base=cut->cam;
    const int fixed_no_area=!cut->ctab_n && !base->w && !base->d && !(base->flg&0x20u) &&
        !base->y0 && !base->y1 && !base->y2 && !base->y3 &&
        !base->laz0 && !base->laz1 && !base->laz2 && !base->laz3;
    if(!isfinite(cut->cx) || !isfinite(cut->cz) || !isfinite(cut->cw) ||
        !isfinite(cut->cd) || (require_area_bounds && !fixed_no_area && (cut->cw==0 || cut->cd==0))) {
        if(error&&error_size)snprintf(error,error_size,"CUT area bounds malformed for camera caller");
        return -2;
    }
    for(unsigned i=0;i<cut->ctab_n;++i) {
        CUT_WRK *a=areas+i;
        if(!isfinite(a->minx)||!isfinite(a->maxx)||!isfinite(a->minz)||!isfinite(a->maxz))return -2;
    }
    {
        CAM_WRK *ci=cut->cam;
        const unsigned char *bytes=(const unsigned char *)ci;
        for(unsigned off=4;off<=0x30;off+=4){float f;memcpy(&f,bytes+off,4);if(!isfinite(f))return -2;}
        if(!isfinite(ci->fog_nr)||!isfinite(ci->fog_fr))return -2;
        if((ci->flg&2u) && ci->spd<0) {
            if(error&&error_size)snprintf(error,error_size,"active CUT transition speed malformed");return -2;
        }
    }
    return 0;
}

static int camera_decode_active(const RecvxRoomResourceView *resource,unsigned index,
    CUT_WORK *cut,CUT_WRK areas[255],char *error,size_t error_size)
{
    return camera_decode_cut(resource,index,cut,areas,1,error,error_size);
}

static int camera_validate_active_init(CUT_WORK *cut,const float position[3],int floor,unsigned attr,
    char *error,size_t error_size)
{
    CAM_WRK *ci=cut->cam;
    /* bhCheckCutAttribute retains cam.attr when no enabled area matches. */
    for(unsigned i=0;(cut->flg&1u) && i<cut->ctab_n;++i) {
        CUT_WRK *a=cut->cuttp+i;
        if(a->flr_no==floor && position[0]>=a->minx && position[0]<a->maxx &&
            position[2]>=a->minz && position[2]<a->maxz){attr=a->attr;break;}
    }
    if(attr&0x8000u)return -1;
    unsigned needed=(ci->w?32u:0u)|(ci->d?8u:0u)|
        ((ci->y0||ci->y1||ci->y2||ci->y3)?16u:0u)|
        ((ci->laz0||ci->laz1||ci->laz2||ci->laz3)?1u:0u)|
        ((ci->flg&0x20u)?64u:0u)|(((ci->flg&4u)||ci->lax)?4u:0u)|
        (((ci->flg&4u)||ci->lay)?2u:0u);
    for(unsigned mask=1;mask<=64;mask<<=1)if(attr&needed&mask) {
        int found=0;
        for(unsigned i=0;i<cut->ctab_n;++i) {
            CUT_WRK *a=cut->cuttp+i;
            if(a->atr_tp || (a->attr&mask))continue;
            const float x=(a->minx+a->maxx)*0.5f,z=(a->minz+a->maxz)*0.5f;
            const float edges[4][2]={{x,a->minz},{a->minx,z},{a->maxx,z},{x,a->maxz}};
            for(unsigned j=0;j<4;++j) {
                float dx=position[0]-edges[j][0],dz=position[2]-edges[j][1];
                if(sqrtf(dx*dx+dz*dz)<10000.0f)found=1;
            }
        }
        if(!found){if(error&&error_size)snprintf(error,error_size,"active CUT nearest-edge source return required");return -1;}
    }
    return 0;
}

static void camera_unbind_active(void)
{
    active_cut=NULL;active_player.exp0=NULL;active_player.mlwP=NULL;
}

/* bhSetCut(flg=1) initialization: authoritative source scalars and helpers. */
static void camera_init_active(CUT_WORK *cut,const float position[3],int floor,int flag,
    EXP_WORK *expansion,RecvxPlayerActionWork *player_work)
{
    active_player.gpx=position[0];active_player.gpy=position[1];active_player.gpz=position[2];
    active_player.flr_no=floor;active_player.exp0=expansion;active_cut=cut;
    bhInitActiveCamera(flag);
    /* bhInitActiveCamera writes EXP_WORK plx/plz before applying CUT masks
     * to cam.plx/plz. Write the actual source EXP fields to their owner,
     * including when a later camera projection rejects after source writes. */
    if(player_work) {
        player_work->camera_target_x=expansion->plx;
        player_work->camera_target_z=expansion->plz;
        player_work->camera_target_valid=1;
    }
    bhMakeCameraVector();bhGetCameraPosition();
    camera_unbind_active();
}

static int camera_publish_active(RecvxRoomRuntimeView *room)
{
    if(!isfinite(cam.fog_nr)||!isfinite(cam.fog_fr)||!isfinite(cam.plx)||!isfinite(cam.ply)||
        !isfinite(cam.plz)||!isfinite(cam.pxp)||!isfinite(cam.pyp)||!isfinite(cam.pzp))return -2;
    RecvxRoomCameraView view=room->static_camera;
    view.px=cam.px;view.py=cam.py;view.pz=cam.pz;view.ax=cam.ax;view.ay=cam.ay;view.az=cam.az;
    view.lens=cam.ln;view.perspective=cam.pers;view.area_attributes=cam.attr;
    view.fog_color=cam.fog_col;view.fog_near=cam.fog_nr;view.fog_far=cam.fog_fr;
    return recvx_room_camera_project_pose(&view,&room->camera)?-2:0;
}

int recvx_camera_start_active(RecvxRoomRuntimeView *room,const float position[3],int floor,
    RecvxPlayerActionWork *player_work,char *error,size_t error_size)
{
    if(error&&error_size)*error=0;
    if(!room || !room->camera.valid || !position || floor< -2 || floor>29)return -2;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]))return -2;
    EXP_WORK *expansion=NULL;
    const int owner_result=camera_expansion_owner(&expansion,error,error_size);
    if(owner_result)return owner_result;
    CUT_WORK cut;CUT_WRK areas[255];
    const RecvxRoomResourceView resource=recvx_room_camera_resource(room);
    int result=camera_decode_active(&resource,room->camera.cut_index,&cut,areas,error,error_size);
    if(result)return result;
    result=camera_validate_active_init(&cut,position,floor,room->camera.area_attributes,error,error_size);if(result)return result;
    const CAM_WRK *ci=cut.cam;
    cam.ncut=(int)room->camera.cut_index;cam.camver=0;cam.attr=room->camera.area_attributes;
    cam.flg&=~1u;cam.hct=0;
    cam.px=cam.pxp=ci->px;cam.py=cam.pyp=ci->py;cam.pz=cam.pzp=ci->pz;
    cam.ax=cam.axp=ci->ax;cam.ay=cam.ayp=ci->ay;cam.az=cam.azp=ci->az;
    cam.ln=ci->ln;cam.pers=cam.ppers=ci->pers;
    cam.fog_col=ci->fog_col;cam.fog_nr=ci->fog_nr;cam.fog_fr=ci->fog_fr;
    camera_init_active(&cut,position,floor,1,expansion,player_work);
    return camera_publish_active(room);
}

/* No persistent borrowed pointers: the authoritative cam survives, decoded
 * room/player scratch is rebound for each original source call. */
static int camera_bind_active(RecvxRoomRuntimeView *room,CUT_WORK *cut,CUT_WRK areas[255],
    const float position[3],const float model_position[3],int floor,
    unsigned mode0,unsigned mode1,unsigned mode2,uint32_t flags,uint32_t status,
    const float target[3],ACTIVE_OBJECT *object,ACTIVE_MODEL *model,
    char *error,size_t error_size)
{
    const RecvxRoomResourceView resource=recvx_room_camera_resource(room);
    int result=camera_decode_active(&resource,room->camera.cut_index,cut,areas,error,error_size);
    if(result)return result;
    if(floor< -2 || floor>29 || !position || !target ||
        (((status&0x30u)||mode0==7u) && !model_position))return -1;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]) || !isfinite(target[i]) ||
        (model_position&&!isfinite(model_position[i])))return -2;
    if(cam.camver!=0){if(error&&error_size)snprintf(error,error_size,"active CUT alternate version owner required");return -1;}
    for(unsigned i=0;i<32;++i)if(!isfinite(room->state.grand[i]))return -2;
    if(cam.hct<0 || cam.hct==INT_MAX || ((cam.flg&1u)&&cut->cam[0].spd<0))return -2;
    EXP_WORK *expansion=NULL;
    result=camera_expansion_owner(&expansion,error,error_size);
    if(result)return result;
    /* Explicit remaining native action writer: publish only plx/plz. Source
     * camera initialization owns ply; the controller uses grand for target Y. */
    expansion->plx=target[0];expansion->plz=target[2];
    memset(object,0,sizeof(*object));if(model_position)memcpy(object->mtx+12,model_position,12);
    model->owP=object;
    active_player.mode0=mode0;active_player.mode1=mode1;active_player.mode2=mode2;
    active_player.flg=flags;active_player.stflg=status;
    active_player.gpx=position[0];active_player.gpy=position[1];active_player.gpz=position[2];
    active_player.flr_no=floor;active_player.exp0=expansion;active_player.mlwP=model;
    memcpy(active_room.grand,room->state.grand,sizeof(active_room.grand));active_cut=cut;
    return 0;
}

int recvx_camera_step_active(RecvxRoomRuntimeView *room,const float position[3],
    const float model_position[3],int floor,unsigned mode0,unsigned mode1,unsigned mode2,
    uint32_t player_flags,uint32_t status,const float target[3],char *error,size_t error_size)
{
    if(error&&error_size)*error=0;
    if(!sys || !room || !room->resource || !room->camera.valid)return -2;
    if(!(sys->sp_flg&0x40u) || room->event_camera_active || (sys->state_flags&1u) ||
        (cam.flg&0x80000000u) || (sys->gm_flg&(0x40u|0x1000u|0x2000u)))return 0;
    CUT_WORK cut;CUT_WRK areas[255];ACTIVE_OBJECT object;ACTIVE_MODEL model;
    int result=camera_bind_active(room,&cut,areas,position,model_position,floor,mode0,mode1,mode2,
        player_flags,status,target,&object,&model,error,error_size);
    if(result)return result;
    const unsigned was_transition=cam.flg&1u;
    bhControlActiveCamera();
    bhMakeCameraVector();bhGetCameraPosition();
    camera_unbind_active();
    if(camera_publish_active(room)) {
        if(error&&error_size)snprintf(error,error_size,"active CUT source pose malformed after writes");return -2;
    }
    if(was_transition)fprintf(stderr,"Monitor source CUT transition: cut=%d hct=%d active=%u position=%.4f,%.4f,%.4f\n",
        cam.ncut,cam.hct,(cam.flg&1u)!=0,cam.px,cam.py,cam.pz);
    return 0;
}
