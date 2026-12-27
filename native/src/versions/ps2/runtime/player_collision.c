#include "versions/ps2/runtime/player_collision.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

typedef struct { float px,py,pz,w,h,d; } PlayerBoxWork;
typedef struct { float x,y,z; } PlayerBoxPoint;
static void player_box_sincos(int angle, float *sine, float *cosine)
{
    const float radians=(float)((unsigned)angle&65535u)*0.00009587379924f;
    *sine=sinf(radians);*cosine=cosf(radians);
}
#include "player_box.inc"

int recvx_player_collision_box(const RecvxRoomCollisionRecord *box, float room_height,
    const float candidate[3], float radius, float height, uint32_t corner_mask,
    float output[3], int *hit)
{
    if(!box || !candidate || !output || !hit || !isfinite(room_height) ||
        !isfinite(radius) || radius<0 || !isfinite(height))
        return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(candidate[axis]) || !isfinite(box->position[axis]) ||
            !isfinite(box->extent[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    const float x=box->position[0],z=box->position[2],w=box->extent[0],d=box->extent[2];
    const float low_x=x-radius,low_z=z-radius,span_x=w+2*radius,span_z=d+2*radius;
    const float high_x=low_x+span_x,high_z=low_z+span_z;
    const float top=box->position[1]+(box->extent[1] ? box->extent[1] : room_height);
    if(!isfinite(low_x)||!isfinite(low_z)||!isfinite(span_x)||!isfinite(span_z)||
        !isfinite(high_x)||!isfinite(high_z)||!isfinite(top)||!isfinite(candidate[1]+height))
        return RECVX_ROOM_BAD_ARGUMENT;
    const PlayerBoxWork raw={box->position[0],box->position[1],box->position[2],
        box->extent[0],box->extent[1],box->extent[2]};
    PlayerBoxPoint staged={candidate[0],candidate[1],candidate[2]};
    const int collided=source_bhCheckBox(&raw,&staged,radius,height,corner_mask,room_height);
    if(collided<0 || !isfinite(staged.x) || !isfinite(staged.y) || !isfinite(staged.z))
        return RECVX_ROOM_BAD_ARGUMENT;
    output[0]=staged.x;output[1]=staged.y;output[2]=staged.z;
    *hit=collided;return RECVX_ROOM_OK;
}

int recvx_player_wall_height_crossing(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, int8_t floor, float room_height, const float previous[3],
    const float candidate[3], float radius, float height, float output[3], int *hit)
{
    if(!wall || !previous || !candidate || !output || !hit || !isfinite(radius) || radius<0 ||
        !isfinite(height) || !isfinite(room_height)) return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(previous[axis]) || !isfinite(candidate[axis]) || !isfinite(wall->position[axis]) ||
            !isfinite(wall->extent[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    float staged[3];memcpy(staged,candidate,sizeof(staged));int collided=0;
    if(!(wall->flags&1u)) goto publish;
    if(wall->type!=7) return RECVX_ROOM_REQUIRED;
    if((wall->attributes&1u) && wall->floor!=floor) goto publish;
    const float x=wall->position[0],z=wall->position[2],y=wall->position[1];
    const float w=wall->extent[0],d=wall->extent[2];
    const float top=y+(wall->extent[1] ? wall->extent[1] : room_height);
    const float low_x=x-radius,low_z=z-radius,span_x=w+2*radius,span_z=d+2*radius;
    const float high_x=low_x+span_x,high_z=low_z+span_z,head=candidate[1]+height;
    if(!isfinite(top)||!isfinite(low_x)||!isfinite(low_z)||!isfinite(span_x)||!isfinite(span_z)||
        !isfinite(high_x)||!isfinite(high_z)||!isfinite(head)) return RECVX_ROOM_BAD_ARGUMENT;
    if(candidate[0]-low_x>=0 && candidate[0]-low_x<span_x && candidate[2]-low_z>=0 &&
        candidate[2]-low_z<span_z && ((flags&0x100u) ? candidate[1]<top && head>top :
        head>=top && candidate[1]<y)) {
        collided=1;
        const float edge_x=previous[0]<x+0.5f*w ? low_x : high_x;
        const float edge_z=previous[2]<z+0.5f*d ? low_z : high_z;
        if(fabsf(candidate[0]-edge_x)>fabsf(candidate[2]-edge_z)) staged[2]=edge_z;
        else staged[0]=edge_x;
    }
publish:
    memcpy(output,staged,sizeof(staged));*hit=collided;return RECVX_ROOM_OK;
}

static int wall_cylinder(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float candidate[3], float radius, float height, float output[3], int *hit,
    const RecvxPlayerCollisionState *services, uint32_t *effect_flags)
{
    if (!wall || !candidate || !output || !hit || !isfinite(radius) || radius<0 ||
        !isfinite(height) || !isfinite(room_height)) return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(candidate[axis]) || !isfinite(wall->position[axis]) ||
            !isfinite(wall->extent[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    float staged[3];memcpy(staged,candidate,sizeof(staged));int collided=0;
    if(!(wall->flags&1u)) goto publish;
    if(wall->type!=2 && wall->type!=3) return RECVX_ROOM_REQUIRED;
    const uint32_t attr=wall->attributes;
    if(((wall->type&1u)&&(flags&0x400u)) || ((attr&1u)&&wall->floor!=floor) ||
        ((attr&2u)&&(flags&0x4000u)) || ((attr&4u)&&(status&0x40000000u)) ||
        ((attr&0x40u)&&(status&0x4000u))) goto publish;
    const float dx=wall->position[0]-candidate[0], dz=wall->position[2]-candidate[2];
    const float length=sqrtf(dx*dx+dz*dz), combined=radius+wall->extent[0];
    const float h=wall->extent[1] ? wall->extent[1] : room_height;
    if(!isfinite(length) || !isfinite(combined) || !isfinite(wall->position[1]+h) ||
        !isfinite(candidate[1]+height)) return RECVX_ROOM_BAD_ARGUMENT;
    if(length<combined && candidate[1]+height>=wall->position[1] && candidate[1]<=wall->position[1]+h) {
        if((attr&0x40u)&&(status&0x40000000u)) {
            if(!services || !services->cylinder_effect) return RECVX_ROOM_REQUIRED;
            const int result=services->cylinder_effect(services->effect_context,wall,candidate,effect_flags);
            if(result)return result;
        }
        collided=1;
        const int angle=(int)(10430.381f*atan2f(dx,dz));
        const float radians=(float)((unsigned)angle&65535u)*0.00009587379924f;
        staged[0]=wall->position[0]-sinf(radians)*combined;
        staged[2]=wall->position[2]-cosf(radians)*combined;
    }
publish:
    for(unsigned axis=0;axis<3;++axis) if(!isfinite(staged[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(output,staged,sizeof(staged));*hit=collided;return RECVX_ROOM_OK;
}

int recvx_player_wall_cylinder(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float candidate[3], float radius, float height, float output[3], int *hit)
{
    return wall_cylinder(wall,flags,status,floor,room_height,candidate,radius,height,
        output,hit,NULL,NULL);
}

int recvx_player_wall_rectangle(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float previous[3], const float candidate[3], float radius,
    float height, float output[3], int *hit)
{
    if (!wall || !previous || !candidate || !output || !hit ||
        !isfinite(radius) || radius < 0 || !isfinite(height) ||
        !isfinite(room_height)) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis=0;axis<3;++axis)
        if (!isfinite(previous[axis]) || !isfinite(candidate[axis]) ||
            !isfinite(wall->position[axis]) || !isfinite(wall->extent[axis]))
            return RECVX_ROOM_BAD_ARGUMENT;
    float staged[3]; memcpy(staged,candidate,sizeof(staged));
    int collided=0;
    const uint32_t attr=wall->attributes;
    if (!(wall->flags & 1u)) goto publish;
    if (wall->type > 1) return RECVX_ROOM_REQUIRED;
    if ((wall->type & 1u) && (flags & 0x400u)) goto publish;
    if ((attr & 1u) && wall->floor != floor) goto publish;
    if ((attr & 2u) && (flags & 0x4000u)) goto publish;
    if ((attr & 4u) && (status & 0x40000000u)) goto publish;
    const float x=wall->position[0], y=wall->position[1], z=wall->position[2];
    const float width=wall->extent[0], depth=wall->extent[2];
    const float wall_height=wall->extent[1] ? wall->extent[1] : room_height;
    const float low_x=x-radius, low_z=z-radius;
    const float span_x=width+2.0f*radius, span_z=depth+2.0f*radius;
    if (!isfinite(low_x) || !isfinite(low_z) || !isfinite(span_x) || !isfinite(span_z) ||
        !isfinite(low_x+span_x) || !isfinite(low_z+span_z) ||
        !isfinite(x+width) || !isfinite(z+depth) ||
        !isfinite(y+wall_height) || !isfinite(candidate[1]+height)) return RECVX_ROOM_BAD_ARGUMENT;
    if (!(candidate[0]-low_x>=0 && candidate[0]-low_x<span_x &&
          candidate[2]-low_z>=0 && candidate[2]-low_z<span_z &&
          candidate[1]+height>=y && candidate[1]<=y+wall_height)) goto publish;
    if ((attr & 0x10000u) || (status & 0x80u)) return RECVX_ROOM_REQUIRED;
    collided=1;
    const int right=previous[0]>=x+0.5f*width;
    const int upper=previous[2]>=z+0.5f*depth;
    const float edge_x=right ? low_x+span_x : low_x;
    const float edge_z=upper ? low_z+span_z : low_z;
    if (fabsf(candidate[0]-edge_x)<radius && fabsf(candidate[2]-edge_z)<radius) {
        const float corner_x=right ? x+width : x;
        const float corner_z=upper ? z+depth : z;
        const float dx=corner_x-candidate[0], dz=corner_z-candidate[2];
        const float length=sqrtf(dx*dx+dz*dz);
        if (!isfinite(length)) return RECVX_ROOM_BAD_ARGUMENT;
        if (length<=radius) {
            const int angle=(int)(10430.381f*atan2f(dx,dz));
            const float radians=(float)((unsigned)angle & 65535u)*0.00009587379924f;
            staged[0]=corner_x-sinf(radians)*radius;
            staged[2]=corner_z-cosf(radians)*radius;
        }
    } else if (fabsf(previous[0]-edge_x)>fabsf(previous[2]-edge_z)) {
        staged[2]=edge_z;
    } else {
        staged[0]=edge_x;
    }
publish:
    for(unsigned axis=0;axis<3;++axis) if(!isfinite(staged[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(output,staged,sizeof(staged)); *hit=collided;
    return RECVX_ROOM_OK;
}


/* Source-derived bhCheckInnerP4/bhCheckInnerTriangle, pinned PS2 hitchk.c.
 * Keep scanline ordering and floating division order, including zero divisors. */
typedef struct { float x,y; } TrianglePoint2;
typedef struct { float x,y,z; } TrianglePoint3;
typedef struct { float px,py,pz,w,h,d; unsigned id; } TriangleWall;
#include "player_triangle.inc"
int recvx_player_collision_triangle_contains(const RecvxRoomCollisionRecord *wall,
    float room_height, const float candidate[3], float radius, float height, int *hit)
{
    if(!wall || !candidate || !hit || !isfinite(room_height) ||
        !isfinite(radius) || radius<0 || !isfinite(height))
        return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(candidate[i]) || !isfinite(wall->position[i]) ||
            !isfinite(wall->extent[i])) return RECVX_ROOM_BAD_ARGUMENT;
    if(wall->type!=4 && wall->type!=5) return RECVX_ROOM_REQUIRED;
    if(wall->id>3) return RECVX_ROOM_REQUIRED;
    /* Bound intermediates without changing the source's IEEE edge divisions. */
    for(unsigned i=0;i<3;++i)
        if(fabsf(candidate[i])>1e10f || fabsf(wall->position[i])>1e10f ||
            fabsf(wall->extent[i])>1e10f) return RECVX_ROOM_BAD_ARGUMENT;
    if(fabsf(room_height)>1e10f || radius>1e10f || fabsf(height)>1e10f)
        return RECVX_ROOM_BAD_ARGUMENT;
    TriangleWall raw={wall->position[0],wall->position[1],wall->position[2],
        wall->extent[0],wall->extent[1],wall->extent[2],wall->id};
    TrianglePoint3 pos={candidate[0],candidate[1],candidate[2]};
    *hit=triangle_inner(&raw,&pos,radius,height,room_height);
    return RECVX_ROOM_OK;
}

int recvx_player_wall_triangle(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float candidate[3], float radius, float height, float output[3], int *hit)
{
    if(!output || !hit) return RECVX_ROOM_BAD_ARGUMENT;
    int inside;
    int result=recvx_player_collision_triangle_contains(wall,room_height,candidate,radius,height,&inside);
    if(result) return result;
    float staged[3];memcpy(staged,candidate,sizeof(staged));int count=0;
    const uint32_t attr=wall->attributes;
    if(!(wall->flags&1u) || ((wall->type&1u)&&(flags&0x400u)) ||
        ((attr&1u)&&wall->floor!=floor) || ((attr&2u)&&(flags&0x4000u)) ||
        ((attr&4u)&&(status&0x40000000u))) goto publish;
    if(inside) {
        /* njDistanceP2L normalizes direction before dot/project; no segment clamp. */
        const float px=wall->position[0]+(wall->id<2 ? radius : -radius);
        const float pz=(wall->position[2]+((wall->id&1u) ? -radius : radius))+wall->extent[2];
        float dx=wall->extent[0],dz=-wall->extent[2];
        const float length2=(dx*dx)+(dz*dz);
        if(length2==0) return RECVX_ROOM_REQUIRED;
        const float inverse=1.0f/sqrtf(length2);
        dx*=inverse;dz*=inverse;
        const float lx=candidate[0]-px,ly=candidate[1],lz=candidate[2]-pz;
        const float ll=(lx*lx)+(ly*ly)+(lz*lz);
        if(ll==0) { staged[0]=px;staged[2]=pz; }
        else {
            const float dot=(dx*lx)+(0.0f*ly)+(dz*lz);
            staged[0]=px+(dx*dot);staged[2]=pz+(dz*dot);
        }
        count=1;
    } else {
        RecvxRoomCollisionRecord edge=*wall;
        edge.extent[0]=0;
        if(wall->id&1u) {
            edge.position[2]=wall->position[2]+wall->extent[2];
            edge.extent[2]=-wall->extent[2];
        }
        int edge_hit;
        result=recvx_player_collision_box(&edge,room_height,staged,radius,height,
            wall->id<2 ? 12u : 3u,staged,&edge_hit);
        if(result) return result;
        count+=edge_hit;
        edge.position[2]=wall->position[2];edge.extent[2]=0;
        edge.extent[0]=wall->extent[0];
        if(wall->id>=2) {
            edge.position[0]=wall->position[0]+wall->extent[0];
            edge.extent[0]=-wall->extent[0];
        }
        result=recvx_player_collision_box(&edge,room_height,staged,radius,height,
            (wall->id&1u) ? 5u : 10u,staged,&edge_hit);
        if(result) return result;
        count+=edge_hit;
    }
publish:
    for(unsigned i=0;i<3;++i) if(!isfinite(staged[i])) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(output,staged,sizeof(staged));*hit=count;return RECVX_ROOM_OK;
}

int recvx_actor_collision_step(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const RecvxPlayerCollisionState *state, const float previous[3],
    const float candidate[3], float radius, float height,
    RecvxPlayerCollisionState *output_state, float output[3], int *hit)
{
    if(!state || !output_state || !previous || !candidate || !output || !hit ||
        (wall_count && !walls) || (dynamic_count && !dynamic_walls) ||
        !isfinite(room_height) || !isfinite(radius) || radius<0 ||
        !isfinite(height) || wall_count>65536 || dynamic_count>65536)
        return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(previous[i]) || !isfinite(candidate[i])) return RECVX_ROOM_BAD_ARGUMENT;
    if(state->status&0x20000u) return RECVX_ROOM_REQUIRED;
    RecvxPlayerCollisionState staged_state=*state;
    float staged[3];memcpy(staged,candidate,sizeof(staged));int collided=0;
    for(size_t i=0;i<wall_count+dynamic_count;++i) {
        const RecvxRoomCollisionRecord *wall=i<wall_count ? &walls[i] : &dynamic_walls[i-wall_count];
        if(!(wall->flags&1u)) continue;
        const float before[3]={staged[0],staged[1],staged[2]};
        int local_hit=0,result;
        switch(wall->type) {
        case 0:case 1:
            result=recvx_player_wall_rectangle(wall,state->flags,state->status,state->floor,
                room_height,previous,staged,radius,height,staged,&local_hit);
            if(!result && local_hit) {
                /* Each source rounded-corner branch clears psh_ct, even when
                 * outside its circle and position remains unchanged. */
                const float x=wall->position[0],z=wall->position[2];
                const float w=wall->extent[0],d=wall->extent[2];
                const float ex=previous[0]<x+0.5f*w ? x-radius : (x-radius)+(w+2.0f*radius);
                const float ez=previous[2]<z+0.5f*d ? z-radius : (z-radius)+(d+2.0f*radius);
                if(fabsf(before[0]-ex)<radius && fabsf(before[2]-ez)<radius)
                    staged_state.push_count=0;
            }
            break;
        case 2:case 3:
            result=wall_cylinder(wall,state->flags,state->status,state->floor,
                room_height,staged,radius,height,staged,&local_hit,state,&staged_state.flags);break;
        case 4:case 5:
            result=recvx_player_wall_triangle(wall,state->flags,state->status,state->floor,
                room_height,staged,radius,height,staged,&local_hit);break;
        case 7:
            result=recvx_player_wall_height_crossing(wall,state->flags,state->floor,
                room_height,previous,staged,radius,height,staged,&local_hit);break;
        case 6:
            /* bhCheckWallEx has no type6 case. Its switch ignores this
               record; slope response belongs to bhCheckWall/Wall2Box. */
            result=RECVX_ROOM_OK;break;
        default:result=RECVX_ROOM_REQUIRED;break;
        }
        if(result) {
            fprintf(stderr,"Player collision wall rejected: owner=%s index=%zu type=%u id=%u "
                "attributes=0x%08x flags=0x%08x status=0x%08x position=%.3f,%.3f,%.3f result=%d\n",
                i<wall_count?"static":"dynamic",i<wall_count?i:i-wall_count,
                wall->type,wall->id,wall->attributes,state->flags,state->status,
                staged[0],staged[1],staged[2],result);
            return result;
        }
        collided|=local_hit!=0;
    }
    if(collided) staged_state.status|=1u;
    else if(state->flags&0x100u) {
        const int index=(int)state->floor+2;
        if(!ground || index<0 || (size_t)index>=ground_count || !isfinite(ground[index]))
            return RECVX_ROOM_BAD_ARGUMENT;
        staged[1]=ground[index];
    }
    *output_state=staged_state;memcpy(output,staged,sizeof(staged));*hit=collided;
    return RECVX_ROOM_OK;
}

/* Gameplay body/probe dimensions keep their nonnegative contract. Enemy
 * source callers also pass signed animated-joint offsets to bhCheckWallEx. */
int recvx_player_collision_step(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const RecvxPlayerCollisionState *state, const float previous[3],
    const float candidate[3], float radius, float height,
    RecvxPlayerCollisionState *output_state, float output[3], int *hit)
{
    if (height<0) return RECVX_ROOM_BAD_ARGUMENT;
    return recvx_actor_collision_step(walls,wall_count,dynamic_walls,dynamic_count,
        room_height,ground,ground_count,state,previous,candidate,radius,height,
        output_state,output,hit);
}

int recvx_player_collision_pair(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    RecvxPlayerCollisionState *state, RecvxPlayerCollisionProbe *probe,
    const float previous[3], const float candidate[3], int32_t angle_y,
    float radius, float height, float output[3], char *error, size_t error_size)
{
    (void)error;(void)error_size;
    if(!state || !probe || !previous || !candidate || !output ||
        !isfinite(probe->radius_current) || !isfinite(probe->radius_target)) return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(candidate[i]) || !isfinite(previous[i]) ||
            !isfinite(probe->previous_probe[i]) || !isfinite(probe->stop_position[i]))return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerCollisionState staged=*state;RecvxPlayerCollisionProbe work=*probe;
    float pos[3];memcpy(pos,candidate,sizeof(pos));
    if(work.radius_current!=work.radius_target)
        work.radius_current+=0.5f*(work.radius_target-work.radius_current);
    const float radians=(float)((uint32_t)angle_y&65535u)*0.00009587379924f;
    const float front_x=pos[0]-sinf(radians)*work.radius_current;
    const float front_z=pos[2]-cosf(radians)*work.radius_current;
    work.forward_position[0]=front_x;work.forward_position[1]=pos[1];work.forward_position[2]=front_z;
    work.probe[0]=front_x;work.probe[1]=12.5f+pos[1];work.probe[2]=front_z;
    if(state->flags&0x10u) {
        RecvxPlayerCollisionState temporary=staged;
        temporary.flags&=~0x100u;temporary.status&=~0x20001u;
        float projected[3]={front_x,work.mode0==3 ? pos[1] : work.probe[1],front_z};
        int front_hit;
        int result=recvx_player_collision_step(walls,wall_count,dynamic_walls,dynamic_count,
            room_height,ground,ground_count,&temporary,work.previous_probe,projected,radius,1,
            &temporary,projected,&front_hit);
        if(result)return result;
        if(front_hit) {
            work.stop_position[0]=projected[0];work.stop_position[1]=pos[1];work.stop_position[2]=projected[2];
        }
        pos[0]+=projected[0]-front_x;pos[2]+=projected[2]-front_z;
        memcpy(work.probe,projected,sizeof(projected));
        staged.flags=state->flags;staged.status=state->status&~1u;
        staged.push_count=temporary.push_count;
        int body_hit;
        result=recvx_player_collision_step(walls,wall_count,dynamic_walls,dynamic_count,
            room_height,ground,ground_count,&staged,previous,pos,radius,height,&staged,pos,&body_hit);
        if(result)return result;
        if(!front_hit) {
            work.stop_position[0]=work.probe[0];work.stop_position[1]=pos[1];work.stop_position[2]=work.probe[2];
        }
    }
    for(unsigned i=0;i<3;++i)
        if(!isfinite(pos[i]) || !isfinite(work.probe[i]))return RECVX_ROOM_BAD_ARGUMENT;
    *state=staged;*probe=work;memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
}

int recvx_player_floor_sound(const RecvxRoomCollisionRecord *floors, size_t count,
    const RecvxRoomCollisionRecord *dynamic_floors, size_t dynamic_count,
    uint32_t status, int8_t floor, float x, float z, int *sound)
{
    if(!sound || (count && !floors) || (dynamic_count && !dynamic_floors) ||
        !isfinite(x) || !isfinite(z) || count>65536 || dynamic_count>65536)return RECVX_ROOM_BAD_ARGUMENT;
    int selected=0;
    for(size_t i=0;i<count+dynamic_count;++i){
        const RecvxRoomCollisionRecord *record=i<count ? &floors[i] : &dynamic_floors[i-count];
        if(!(record->flags&1u) || record->type!=1)continue;
        if(!isfinite(record->position[0]) || !isfinite(record->position[2]) ||
            !isfinite(record->extent[0]) || !isfinite(record->extent[2]) ||
            !isfinite(record->position[0]+record->extent[0]) ||
            !isfinite(record->position[2]+record->extent[2]))return RECVX_ROOM_BAD_ARGUMENT;
        if(record->floor!=floor || x<record->position[0] || x>record->position[0]+record->extent[0] ||
            z<record->position[2] || z>record->position[2]+record->extent[2])continue;
        if((record->attributes&1u) && (status&0x10u)){selected=record->parameters[0];break;}
        if(!(record->attributes&1u))selected=record->parameters[0];
    }
    *sound=selected;return RECVX_ROOM_OK;
}

int recvx_player_step_region(const RecvxRoomCollisionRecord *misc, size_t count,
    const RecvxRoomCollisionRecord *dynamic_misc, size_t dynamic_count,
    int8_t floor, float x, float z, size_t *index)
{
    if(!index || (count && !misc) || (dynamic_count && !dynamic_misc) ||
        !isfinite(x) || !isfinite(z) || count>65536 || dynamic_count>65536)return RECVX_ROOM_BAD_ARGUMENT;
    size_t selected=SIZE_MAX;
    for(size_t i=0;i<count+dynamic_count;++i){
        const RecvxRoomCollisionRecord *record=i<count ? &misc[i] : &dynamic_misc[i-count];
        if(!(record->flags&1u) || record->type!=2 || !record->parameters[0])continue;
        if(!isfinite(record->position[0]) || !isfinite(record->position[2]) ||
            !isfinite(record->extent[0]) || !isfinite(record->extent[2]) ||
            !isfinite(record->position[0]+record->extent[0]) ||
            !isfinite(record->position[2]+record->extent[2]))return RECVX_ROOM_BAD_ARGUMENT;
        if(record->floor==floor && record->position[0]<=x && record->position[0]+record->extent[0]>=x &&
            record->position[2]<=z && record->position[2]+record->extent[2]>=z){selected=i;break;}
    }
    *index=selected;return RECVX_ROOM_OK;
}

int recvx_player_step_status(const RecvxRoomCollisionRecord *misc, size_t count,
    const RecvxRoomCollisionRecord *dynamic_misc, size_t dynamic_count,
    int8_t floor, float x, float z, float radius, uint32_t *status)
{
    if(!status || !isfinite(radius) || radius<0 || !isfinite(x) || !isfinite(z))
        return RECVX_ROOM_BAD_ARGUMENT;
    const float points[5][2]={{x,z},{x,z-radius},{x+radius,z},{x,z+radius},{x-radius,z}};
    uint32_t staged=*status&~0x20000u;
    for(unsigned i=0;i<5;++i){
        size_t index;
        int result=recvx_player_step_region(misc,count,dynamic_misc,dynamic_count,floor,
            points[i][0],points[i][1],&index);
        if(result)return result;
        if(index!=SIZE_MAX){staged|=0x20000u;break;}
    }
    *status=staged;return RECVX_ROOM_OK;
}

/* Original floor controller reads this borrowed record only after flg1. */
static int player_floor_record_valid(const RecvxRoomCollisionRecord *record)
{
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(record->position[axis]) || !isfinite(record->extent[axis]) ||
           !isfinite(record->position[axis]+record->extent[axis]))return 0;
    return 1;
}

/* Preserve the public atomic error contract while the original body retains
 * its authored five early-return probes. A rejected query prevents further
 * queries, and the caller discards this call-local staged output. */
static int player_floor_step(const RecvxRoomCollisionView *room,
    const RecvxRoomCollisionView *dynamic, int8_t floor, float x, float z, int *result)
{
    if(*result)return 0;
    size_t index;
    *result=recvx_player_step_region(room->records[1],room->counts[1],
        dynamic->records[1],dynamic->counts[1],floor,x,z,&index);
    return !*result && index!=SIZE_MAX;
}
#include "player_floor.inc"

int recvx_player_floor_control_prefix(const RecvxRoomCollisionView *static_records,
    const RecvxRoomCollisionView *dynamic_records, int8_t floor,
    const float position[3], int32_t angle_y, float radius,
    float forward_x, float forward_z, float radius_current, RecvxPlayerFloorState *state)
{
    if(!static_records || !dynamic_records || !position || !state || !isfinite(radius) || radius<0 ||
        !isfinite(forward_x) || !isfinite(forward_z) || !isfinite(radius_current))return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]))return RECVX_ROOM_BAD_ARGUMENT;
    const size_t count=static_records->counts[2],dynamic_count=dynamic_records->counts[2];
    if(count>65536 || dynamic_count>65536 || (count && !static_records->records[2]) ||
        (dynamic_count && !dynamic_records->records[2]))return RECVX_ROOM_BAD_ARGUMENT;
    return source_bhCheckFloorP(static_records,dynamic_records,floor,
        position,angle_y,radius,forward_x,forward_z,radius_current,state);
}

int recvx_player_floor_control(const RecvxRoomCollisionView *static_records,
    const RecvxRoomCollisionView *dynamic_records, int8_t floor,
    const float position[3], int32_t angle_y, float radius,
    float forward_x, float forward_z, float radius_current, RecvxPlayerFloorState *state)
{
    if(!state)return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerFloorState staged=*state;
    const int result=recvx_player_floor_control_prefix(static_records,dynamic_records,floor,
        position,angle_y,radius,forward_x,forward_z,radius_current,&staged);
    if(result)return result;
    *state=staged;return RECVX_ROOM_OK;
}
