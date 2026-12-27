#include "versions/ps2/runtime/gun_spark.h"
#include "versions/ps2/runtime/player_control.h"
#include <math.h>
#include <string.h>

_Static_assert(sizeof(RecvxGunSparkParameters)==0x24,"Eff308PRM_WORK scalar size");

int recvx_gun_spark_create(RecvxEffectInstancePool *pool,const float position[3],
    const float direction[3],uint32_t source_color,uint32_t destination_color,
    unsigned type,RecvxGunSparkCreation *creation) {
    static const RecvxGunSparkParameters parameters[4]={
        {8,0.5f,0.9800000190734863f,1.0f,5,55.0f,0.800000011920929f,4,-0.03266666829586029f},
        {10,0.6000000238418579f,0.9800000190734863f,2.0f,7,50.0f,0.800000011920929f,4,-0.03266666829586029f},
        {12,0.699999988079071f,0.9800000190734863f,3.0f,9,45.0f,0.800000011920929f,4,-0.03266666829586029f},
        {12,1.0f,0.9800000190734863f,3.0f,12,20.0f,0.800000011920929f,4,-0.03266666829586029f}
    };
    if(!pool || !position || !direction || !creation || type>=4u)return -2;
    for(unsigned a=0;a<3u;++a)
        if(!isfinite(position[a]) || !isfinite(direction[a]))return -2;
    const float length2=direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2];
    if(!isfinite(length2) || length2<=0.0f)return -2;
    unsigned slot;
    for(slot=0;slot<RECVX_EFFECT_INSTANCE_CAPACITY;++slot)
        if(!(pool->instances[slot].flags&3u))break;
    if(slot==RECVX_EFFECT_INSTANCE_CAPACITY)return -1;
    RecvxGunSparkCreation staged={0};staged.parameters=parameters[type];
    memcpy(staged.position,position,sizeof(staged.position));
    memcpy(staged.direction,direction,sizeof(staged.direction));
    staged.source_color=source_color;staged.destination_color=destination_color;
    staged.ground_height=position[1]-100.0f;staged.slot=slot;
    RecvxEffectInstance instance={0};instance.flags=1;instance.id=308;
    /* Allocation clears old host mirrors. Parameters stay in the independent
     * retained owner rather than being folded into model/texture fields. */
    pool->instances[slot]=instance;*creation=staged;return (int)slot;
}

static float spark_random(uint32_t *state) {
    *state=*state*1103515245u+12345u;
    return (float)(*state&0x7fffffffu)/2147483648.0f;
}
int recvx_gun_spark_tick(RecvxGunSparkWork *work,RecvxEffectInstance *instance,
    uint32_t *random_state,float wind_strength,int32_t wind_angle) {
    if(!work || !instance || !random_state || !isfinite(wind_strength) ||
       !work->active || instance->id!=308u || !(instance->flags&1u))return -2;
    RecvxGunSparkWork next=*work;RecvxEffectInstance effect=*instance;
    uint32_t seed=*random_state;
    const RecvxGunSparkParameters *p=&next.creation.parameters;
    if(p->count<1 || p->count>RECVX_GUN_SPARK_MAX_PARTICLES || p->time<1 ||
       p->time_random<0 || p->time_random>64 || !isfinite(p->speed) ||
       !isfinite(p->acceleration) || !isfinite(p->angle_random) ||
       p->angle_random<0 || p->angle_random>360 || !isfinite(p->speed_random) ||
       !isfinite(p->gravity) || !isfinite(next.creation.ground_height))return -2;
    if(!next.initialized) {
        float *direction=next.creation.direction;
        const float len=sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
        if(!isfinite(len) || len<=0)return -2;
        for(unsigned axis=0;axis<3;++axis)direction[axis]*=1.0f/len;
        for(int i=0;i<p->count;++i) {
            const int32_t ax=(int32_t)(182.04445f*(p->angle_random*(spark_random(&seed)-0.5f)));
            const int32_t ay=(int32_t)(182.04445f*(p->angle_random*(spark_random(&seed)-0.5f)));
            const float speed=p->speed+p->speed_random*(spark_random(&seed)-0.5f);
            float sx,cx,sy,cy;
            if(recvx_player_sincos(ax,&sx,&cx) || recvx_player_sincos(ay,&sy,&cy))return -2;
            /* njRotateY then njRotateX: column vector Y * X * direction. */
            const float y=cx*direction[1]-sx*direction[2];
            const float z=sx*direction[1]+cx*direction[2];
            next.velocity[i][0]=(cy*direction[0]+sy*z)*speed;
            next.velocity[i][1]=y*speed;
            next.velocity[i][2]=(-sy*direction[0]+cy*z)*speed;
            memcpy(next.vertices[i][0],next.creation.position,sizeof(next.vertices[i][0]));
            next.colors[i][0]=next.creation.source_color;
            next.colors[i][1]=next.creation.destination_color&0xffffffu;
        }
        for(int i=0;i<p->count;++i) {
            const int time=p->time+(int)(p->time_random*spark_random(&seed));
            next.time[i]=time;next.color_add[i]=next.color_sub[i]=0;
            /* Retain packed integer add/sub, including source ~negative
             * rounding. This is not a float color interpolation. */
            for(unsigned channel=0;channel<4;++channel) {
                const unsigned shift=channel==3?8:channel*8;
                const uint32_t mask=255u<<shift;
                const uint32_t src=channel==3?next.creation.source_color>>16:next.creation.source_color;
                const uint32_t dst=channel==3?next.creation.destination_color>>16:next.creation.destination_color;
                const int32_t delta=((int32_t)(dst&mask)-(int32_t)(src&mask))/time;
                const uint32_t step=(delta<0?~(uint32_t)delta:(uint32_t)delta)&mask;
                if(delta<0)next.color_sub[i]|=channel==3?step<<16:step;
                else next.color_add[i]|=channel==3?step<<16:step;
            }
        }
        next.wind_speed=0;next.wind_acceleration=0.01f*wind_strength;next.initialized=1;
    }
    float sine,cosine;
    if(recvx_player_sincos(wind_angle,&sine,&cosine))return -2;
    const float wind[3]={-next.wind_speed*sine,0,-next.wind_speed*cosine};
    next.wind_speed+=next.wind_acceleration;next.draw_count=0;
    if(!isfinite(next.wind_speed))return -2;
    for(int i=0;i<p->count;++i) {
        if(next.time[i]<0)return -2;
        if(!next.time[i])continue;
        --next.time[i];++next.draw_count;
        memcpy(next.vertices[i][1],next.vertices[i][0],sizeof(next.vertices[i][1]));
        for(unsigned axis=0;axis<3;++axis) {
            next.vertices[i][0][axis]+=next.velocity[i][axis];
            next.vertices[i][0][axis]+=wind[axis];
            next.velocity[i][axis]*=p->acceleration;
        }
        next.velocity[i][1]+=p->gravity;
        next.colors[i][0]+=next.color_add[i];next.colors[i][0]-=next.color_sub[i];
        if(next.vertices[i][0][1]<next.creation.ground_height) {
            next.velocity[i][1]*=-0.5f;next.vertices[i][0][1]=next.creation.ground_height;
        }
        for(unsigned axis=0;axis<3;++axis)
            if(!isfinite(next.vertices[i][0][axis]) || !isfinite(next.velocity[i][axis]))return -2;
    }
    if(!next.draw_count){effect.flags=0;next.active=0;}
    *work=next;*instance=effect;*random_state=seed;return 0;
}
