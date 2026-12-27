#include "versions/ps2/runtime/player_knife_wall.h"
#include "versions/ps2/runtime/player_collision.h"
#include <math.h>
#include <string.h>

/* Axis-plane njDistanceL2PL projection, including its 0.025 parallel gate.
 * Host sqrtf is the current math boundary; this is not a PS2 math claim. */
static int knife_plane(const float grip[3], const float unit[3],
    unsigned axis, float plane, float point[3]) {
    memcpy(point,grip,3*sizeof(float));
    if(fabsf(unit[axis])>0.025f) {
        const float distance=-(grip[axis]-plane)/unit[axis];
        for(unsigned a=0;a<3u;++a)point[a]=grip[a]+unit[a]*distance;
        return 1;
    }
    point[axis]=plane;
    return fabsf(grip[axis]-plane)==0.0f;
}
int recvx_player_knife_wall_rectangle(const RecvxRoomCollisionRecord *wall,
    float room_height,const float tip[3],const float grip[3],int broad_phase,
    uint32_t system_flags,uint32_t camera_cut,RecvxPlayerKnifeWallHit *hit) {
    if(!wall || !tip || !grip || !hit || (broad_phase!=0 && broad_phase!=1) ||
       !isfinite(room_height) || room_height<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    float delta[3],unit[3],extent[3];
    for(unsigned a=0;a<3u;++a) {
        if(!isfinite(tip[a]) || !isfinite(grip[a]) ||
           !isfinite(wall->position[a]) || !isfinite(wall->extent[a]))return RECVX_ROOM_BAD_ARGUMENT;
        delta[a]=tip[a]-grip[a];extent[a]=wall->extent[a];
    }
    const float length=sqrtf(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
    if(!isfinite(length) || length<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerKnifeWallHit staged={0};staged.length=length;
    if(!(wall->flags&1u) || wall->type==1u || !broad_phase)goto publish;
    if(wall->type!=0u)return RECVX_ROOM_REQUIRED;
    if(extent[1]==0.0f)extent[1]=room_height;
    for(unsigned a=0;a<3u;++a) {
        if(extent[a]<0.0f)return RECVX_ROOM_REQUIRED;
        if(!isfinite(wall->position[a]+extent[a]))return RECVX_ROOM_BAD_ARGUMENT;
        unit[a]=delta[a]*(1.0f/length);
    }
    /* Preserve source order: top, bottom, left, right, near, far. Source
     * njDistanceL2PL tests the infinite line: do not invent a t>=0 gate. */
    const unsigned axes[6]={1,1,0,0,2,2};
    const unsigned high[6]={1,0,0,1,0,1};
    for(unsigned face=0;face<6u;++face) {
        const unsigned axis=axes[face];
        const float plane=high[face]?(wall->position[axis]+extent[axis])-0.1f:
            0.1f+wall->position[axis];
        float point[3];if(!knife_plane(grip,unit,axis,plane,point))continue;
        float offset[3];for(unsigned a=0;a<3u;++a)offset[a]=point[a]-grip[a];
        const float distance=sqrtf(offset[0]*offset[0]+offset[1]*offset[1]+offset[2]*offset[2]);
        int inside=1;
        for(unsigned a=0;a<3u;++a) {
            const float relative=point[a]-wall->position[a];
            if(!(relative>=0.0f && relative<=extent[a]))inside=0;
        }
        if(!inside || !(distance<staged.length))continue;
        memcpy(staged.point,point,sizeof(point));staged.length=distance;staged.hit=1;
    }
    if(staged.hit) {
        staged.effect_allowed=1;
        if((wall->attributes&0x100u) && !(system_flags&1u)) {
            staged.effect_allowed=(wall->attributes&0x200u)?1u:0u;
            if(staged.effect_allowed)for(unsigned i=1;i<4u;++i)
                if(wall->parameters[i]==(uint8_t)camera_cut)staged.effect_allowed=0;
        }
    }
publish:
    *hit=staged;return RECVX_ROOM_OK;
}

static int knife_triangle_plane(const float grip[3], const float delta[3],
    const float plane_point[3], const float plane_normal[3], float point[3],
    float *distance) {
    float pn[3],ln[3],plane_length=0.0f,line_length=0.0f;
    for(unsigned a=0;a<3u;++a) {
        plane_length+=plane_normal[a]*plane_normal[a];
        line_length+=delta[a]*delta[a];
    }
    if(!(plane_length>0.0f) || !(line_length>0.0f))return 0;
    plane_length=1.0f/sqrtf(plane_length);line_length=1.0f/sqrtf(line_length);
    for(unsigned a=0;a<3u;++a){pn[a]=plane_normal[a]*plane_length;ln[a]=delta[a]*line_length;}
    const float dot=pn[0]*ln[0]+pn[1]*ln[1]+pn[2]*ln[2];
    float t;
    if(fabsf(dot)>0.025f) {
        const float offset=pn[0]*(grip[0]-plane_point[0])+pn[1]*(grip[1]-plane_point[1])+pn[2]*(grip[2]-plane_point[2]);
        t=-offset/dot;
        for(unsigned a=0;a<3u;++a)point[a]=grip[a]+ln[a]*t;
        *distance=fabsf(t);
        return 1;
    }
    const float offset=pn[0]*(grip[0]-plane_point[0])+pn[1]*(grip[1]-plane_point[1])+pn[2]*(grip[2]-plane_point[2]);
    for(unsigned a=0;a<3u;++a)point[a]=grip[a]-pn[a]*offset;
    *distance=fabsf(offset);
    return *distance==0.0f;
}

static void knife_triangle_effect(const RecvxRoomCollisionRecord *wall,
    uint32_t system_flags,uint32_t camera_cut,RecvxPlayerKnifeWallHit *hit) {
    hit->effect_allowed=1;
    if((wall->attributes&0x100u) && !(system_flags&1u)) {
        hit->effect_allowed=(wall->attributes&0x200u)?1u:0u;
        if(hit->effect_allowed)for(unsigned i=1;i<4u;++i)
            if(wall->parameters[i]==(uint8_t)camera_cut)hit->effect_allowed=0;
    }
}

static int knife_triangle_broad(const RecvxRoomCollisionRecord *wall,
    const float tip[3],const float grip[3]) {
    for(unsigned a=0;a<3u;++a) {
        const float first=fminf(tip[a],grip[a])-0.01f;
        const float last=fmaxf(tip[a],grip[a])+0.01f;
        const float end=wall->position[a]+wall->extent[a];
        const float lo=fminf(wall->position[a],end),hi=fmaxf(wall->position[a],end);
        if(last<lo || first>hi)return 0;
    }
    return 1;
}

int recvx_player_knife_wall_triangle(const RecvxRoomCollisionRecord *wall,
    float room_height,const float tip[3],const float grip[3],
    uint32_t system_flags,uint32_t camera_cut,RecvxPlayerKnifeWallHit *hit) {
    if(!wall || !tip || !grip || !hit || !isfinite(room_height) || room_height<=0.0f)
        return RECVX_ROOM_BAD_ARGUMENT;
    float delta[3],length;
    for(unsigned a=0;a<3u;++a) {
        if(!isfinite(tip[a]) || !isfinite(grip[a]) ||
           !isfinite(wall->position[a]) || !isfinite(wall->extent[a]))
            return RECVX_ROOM_BAD_ARGUMENT;
        delta[a]=tip[a]-grip[a];
    }
    length=sqrtf(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
    if(!isfinite(length) || length<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerKnifeWallHit staged={0};staged.length=length;
    if(!(wall->flags&1u) || wall->type==5u)goto publish;
    if(wall->type!=4u)return RECVX_ROOM_REQUIRED;
    if(!knife_triangle_broad(wall,tip,grip))goto publish;
    if(wall->id>3u)return RECVX_ROOM_REQUIRED;
    float h=wall->extent[1];if(h==0.0f)h=room_height;
    if(!isfinite(wall->position[1]+h))return RECVX_ROOM_BAD_ARGUMENT;
    float best=length,point[3],distance;
    const float px=wall->position[0],py=wall->position[1],pz=wall->position[2];
    const float w=wall->extent[0],d=wall->extent[2];
    float planes[5][6]={
        {px,py+h-0.1f,pz,0,1,0},{px,py+0.1f,pz,0,-1,0},
        {px,py,(d>=0.0f)?pz+0.1f:pz-0.1f,0,0,1},
        {(w>=0.0f)?px+0.1f:px-0.1f,py,pz,1,0,0},
        {px+w,py,pz,0,0,0}};
    switch(wall->id) {
    case 0u:planes[4][3]=d;planes[4][5]=w;break;
    case 1u:planes[4][3]=-d;planes[4][5]=-w;break;
    case 2u:planes[4][3]=-d;planes[4][5]=-w;break;
    case 3u:planes[4][3]=d;planes[4][5]=w;break;
    }
    for(unsigned i=0;i<5u;++i) {
        if(i==4u && planes[i][3]==0.0f && planes[i][5]==0.0f)continue;
        const float normal[3]={planes[i][3],planes[i][4],planes[i][5]};
        if(!knife_triangle_plane(grip,delta,planes[i],normal,point,&distance))continue;
        int inside=0;
        if(i<2u) {
            if(recvx_player_collision_triangle_contains(wall,room_height,point,0.0f,0.0f,&inside))
                return RECVX_ROOM_REQUIRED;
        } else {
            if(recvx_player_collision_triangle_contains(wall,room_height,point,0.0f,0.0f,&inside))
                return RECVX_ROOM_REQUIRED;
        }
        if(!inside || !(distance<best))continue;
        best=distance;memcpy(staged.point,point,sizeof(point));staged.length=distance;staged.hit=1;
    }
    if(staged.hit)knife_triangle_effect(wall,system_flags,camera_cut,&staged);
publish:
    *hit=staged;return RECVX_ROOM_OK;
}

int recvx_player_knife_wall_scan(const RecvxRoomCollisionRecord *walls,size_t count,
    const RecvxRoomCollisionRecord *dynamic_walls,size_t dynamic_count,
    float room_height,const float tip[3],const float grip[3],
    uint32_t system_flags,uint32_t camera_cut,RecvxPlayerKnifeWallRequest *request) {
    if(!request || !tip || !grip || count>65535u || dynamic_count>65535u ||
       (count && !walls) || (dynamic_count && !dynamic_walls) ||
       !isfinite(room_height) || room_height<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    float delta[3];
    for(unsigned a=0;a<3u;++a) {
        if(!isfinite(tip[a]) || !isfinite(grip[a]))return RECVX_ROOM_BAD_ARGUMENT;
        delta[a]=tip[a]-grip[a];
    }
    const float length=sqrtf(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
    if(!isfinite(length) || length<=0.0f)return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerKnifeWallRequest staged={0};staged.index=UINT32_MAX;
    staged.contact.length=length;memcpy(staged.contact.point,tip,sizeof(staged.contact.point));
    float shortened_tip[3];memcpy(shortened_tip,tip,sizeof(shortened_tip));
    for(unsigned table=0;table<2u;++table) {
        const RecvxRoomCollisionRecord *records=table?dynamic_walls:walls;
        const size_t n=table?dynamic_count:count;
        for(size_t i=0;i<n;++i) {
            const RecvxRoomCollisionRecord *wall=&records[i];
            if(!(wall->flags&1u) || (wall->type<=5u && (wall->type&1u)))continue;
            int overlap=0;
            if(wall->type!=4u) {
                const int broad=recvx_player_knife_box_capsule(wall,room_height,
                    shortened_tip,grip,&overlap);
                if(broad)return broad;
            }
            RecvxPlayerKnifeWallHit hit;
            /* Planes always use the original infinite line. Only the broad
             * phase capsule endpoint is shortened by a previous hit. */
            int result;
            if(wall->type==4u)
                result=recvx_player_knife_wall_triangle(wall,room_height,tip,grip,
                    system_flags,camera_cut,&hit);
            else
                result=recvx_player_knife_wall_rectangle(wall,room_height,tip,grip,
                    overlap,system_flags,camera_cut,&hit);
            if(result)return result;
            if(!hit.hit || !(hit.length<staged.contact.length))continue;
            staged.contact=hit;staged.index=(uint32_t)i;
            staged.attributes=wall->attributes;staged.dynamic=(uint8_t)table;
            memcpy(shortened_tip,hit.point,sizeof(shortened_tip));
        }
    }
    *request=staged;return RECVX_ROOM_OK;
}
