/* Player firearm and boom share the live, mutable PS2 wall set. This query
 * borrows only bhCheckL2Wall's scratch. It never advances the effect pool. */
static float shoulder_wall_distance(RecvxActorSourceState *s,
    const float from[3],const float delta[3],float length)
{
    if (!s->room_generation || s->wall_response_pending || !s->collision ||
        s->room.wal_n<0 || s->room.wal_n>65536 ||
        (unsigned)s->room.wal_n!=s->collision->counts[0] ||
        (s->room.wal_n && !s->room.walp) || s->system.mwal_n<0 ||
        s->system.mwal_n>64 || s->system.mwalp!=s->dynamic_wall_storage)
        recvx_actor_source_require("player.shoulder.wall-owner");
    NJS_LINE line={from[0],from[1],from[2],delta[0],delta[1],delta[2]};
    const NJS_POINT3 old_position=s->system.apos;
    ATR_WORK *old_wall=s->system.ahtp;
    float distance=length;
    const int hit=recvx_actor_player_line_wall(&line,0x400u,&distance);
    s->system.apos=old_position;
    s->system.ahtp=old_wall;
    if (!isfinite(distance) || distance<0.0f)
        recvx_actor_source_invalid("player.shoulder.wall-distance");
    return hit ? fminf(distance,length) : length;
}

static float shoulder_dot(const float a[3],const float b[3])
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

int recvx_actor_shoulder_wall(RecvxActorSourceState *s,const float from[3],
    const float delta[3],float *fraction)
{
    if (!s || !from || !delta || !fraction || s->model_borrow_count)
        return RECVX_ACTOR_SOURCE_INVALID;
    const float length=sqrtf(shoulder_dot(delta,delta));
    if (!isfinite(length) || length<0.0001f ||
        !isfinite(from[0]) || !isfinite(from[1]) || !isfinite(from[2]))
        return RECVX_ACTOR_SOURCE_INVALID;
    const int previous=s->result,slot=s->dispatch_slot;
    const char *failure=s->failure;
    const NJS_POINT3 position=s->system.apos;
    ATR_WORK *wall=s->system.ahtp;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape))
        *fraction=shoulder_wall_distance(s,from,delta,length)/length;
    const int result=s->result;
    s->system.apos=position;
    s->system.ahtp=wall;
    s->entered=0;
    recvx_actor_source_active=NULL;
    s->result=previous;
    s->dispatch_slot=slot;
    s->failure=failure;
    return result;
}

/* Nearest intersection of the *unexpanded* center ray with the authored
 * capsule. Its distance corrects parallax only. No target ID or damage is
 * supplied to bhCheckGunAtari. Test both end caps even for a zero axis. */
static float shoulder_capsule(const float origin[3],const float ray[3],
    const NJS_CAPSULE *body,float limit)
{
    const float axis[3]={body->c2.x-body->c1.x,body->c2.y-body->c1.y,body->c2.z-body->c1.z};
    float offset[3]={origin[0]-body->c1.x,origin[1]-body->c1.y,origin[2]-body->c1.z};
    const float rr=body->r*body->r;
    const float aa=shoulder_dot(axis,axis);
    if (body->r<=0.0f) return limit;
    if (aa>0.00001f) {
        const float ar=shoulder_dot(axis,ray),ao=shoulder_dot(axis,offset);
        const float a=aa-ar*ar;
        const float b=aa*shoulder_dot(offset,ray)-ao*ar;
        const float c=aa*(shoulder_dot(offset,offset)-rr)-ao*ao;
        const float disc=b*b-a*c;
        if (a>0.00001f && disc>=0.0f) {
            const float t=(-b-sqrtf(disc))/a;
            const float along=ao+t*ar;
            if (t>0.0f && t<limit && along>=0.0f && along<=aa) limit=t;
        }
    }
    for (int cap=0;cap<2;++cap) {
        const float b=shoulder_dot(offset,ray);
        const float disc=b*b-shoulder_dot(offset,offset)+rr;
        if (disc>=0.0f) {
            const float t=-b-sqrtf(disc);
            if (t>0.0f && t<limit) limit=t;
        }
        for (unsigned k=0;k<3;++k) offset[k]-=axis[k];
    }
    return limit;
}

static float shoulder_muzzle_vector(RecvxActorSourceState *s,float x,float y,float z,
    float range,float vector[3])
{
    const RecvxShoulderCommand *aim=s->shoulder_aim;
    const float *d=aim->direction;
    const float delta[3]={d[0]*range,d[1]*range,d[2]*range};
    float distance=shoulder_wall_distance(s,aim->origin,delta,range);
    const float wall=distance;
    float nearest=wall;
    if (s->system.ewk_n>128u) recvx_actor_source_invalid("player.shoulder.targets");
    for (unsigned i=0;i<s->system.ewk_n;++i) {
        const BH_PWORK *target=&s->actors[i];
        if ((target->flg&0x21u)!=0x21u || (target->flg&6u) ||
            (target->stflg&0x1000000u)) continue;
        if ((target->flg&0x80u) && (recvx_actor_parent_status(target)&0x1000000u)) continue;
        const float contact=shoulder_capsule(aim->origin,d,&target->watr,nearest);
        // Converge slightly inside the body instead of grazing the near
        // tangent from the off-axis muzzle. Never extend through a wall.
        if(contact<nearest) {
            nearest=contact;
            distance=fminf(wall,contact+0.55f*target->watr.r);
        }
    }
    vector[0]=aim->origin[0]-x;vector[1]=aim->origin[1]-y;vector[2]=aim->origin[2]-z;
    for (unsigned k=0;k<3;++k) vector[k]+=d[k]*distance;
    const float length=sqrtf(shoulder_dot(vector,vector));
    if (!isfinite(length)) recvx_actor_source_invalid("player.shoulder.muzzle");
    /* A wall behind or beside the muzzle must never turn the shot backwards. */
    if (length<0.001f || shoulder_dot(vector,d)<=0.0f)
        memcpy(vector,d,3*sizeof(float));
    else for (unsigned k=0;k<3;++k) vector[k]/=length;
    return length;
}

static void shoulder_projectile(RecvxActorSourceState *s,EF_WORK *effect,NJS_POINT3 *step)
{
    const float speed=sqrtf(step->x*step->x+step->y*step->y+step->z*step->z);
    if(!isfinite(speed) || speed<0.001f)recvx_actor_source_invalid("player.shoulder.projectile");
    float ray[3];
    const float range=shoulder_muzzle_vector(s,effect->px,effect->py,effect->pz,300.0f,ray);
    // bhEff130 integrates position before subtracting 0.02 each tick.
    if(effect->id==130u && effect->type<4u && range>speed && range<160.0f) {
        const float flight=range/speed;
        ray[1]+=0.01f*(flight-1.0f)/speed;
        const float norm=sqrtf(shoulder_dot(ray,ray));
        if(norm>0.001f)for(unsigned k=0;k<3u;++k)ray[k]/=norm;
    }
    step->x=speed*ray[0];step->y=speed*ray[1];step->z=speed*ray[2];
    effect->ax=(short)(int)(atan2f(ray[1],hypotf(ray[0],ray[2]))*10430.378f);
    effect->ay=(short)(int)(atan2f(-ray[0],-ray[2])*10430.378f);
}

/* The source caller counts the central round. Return only extra bolts
 * actually allocated. Keep the shared weapon table and matrix untouched. */
int recvx_actor_bolt_fire(EF_WORK *request,NJS_POINT3 *velocity,int rounds)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->crossbow_triple || (rounds!=-1 && rounds<3)) {
        if(s->shoulder_aim) {
            EF_WORK center=*request;
            NJS_POINT3 step=*velocity;
            shoulder_projectile(s,&center,&step);
            bhSetEffectTb(&center,&step,NULL,0);
        } else bhSetEffectTb(request,velocity,NULL,0);
        return 0;
    }
    if(request->id!=13u || request->mdlver>1u)
        recvx_actor_source_invalid("player.crossbow.effect");
    EF_WORK origin=*request;
    NJS_POINT3 center=*velocity;
    if(s->shoulder_aim) {
        /* bhEff013 advances three units per tick, for at most 100 ticks. */
        float ray[3];
        shoulder_muzzle_vector(s,origin.px,origin.py,origin.pz,300.0f,ray);
        center.x=3.0f*ray[0];center.y=3.0f*ray[1];center.z=3.0f*ray[2];
        origin.ax=(short)(atan2f(ray[1],sqrtf(ray[0]*ray[0]+ray[2]*ray[2]))*10430.378f);
        origin.ay=(short)(int)(atan2f(-ray[0],-ray[2])*10430.378f);
    }
    const int main_slot=bhSetEffectTb(&origin,&center,NULL,0);
    if(main_slot<0)return 0;
    s->effects[main_slot].mode2=1;
    int extras=0;
    for(int sign=-1;sign<=1;sign+=2) {
        const int turn=sign*2185; /* 12 degrees */
        const float sn=njSin(turn),cs=njCos(turn);
        EF_WORK side=origin;
        side.ay=(short)(origin.ay+turn);
        NJS_POINT3 step={cs*center.x+sn*center.z,center.y,cs*center.z-sn*center.x};
        const int slot=bhSetEffectTb(&side,&step,NULL,0);
        if(slot<0)break;
        s->effects[slot].mode2=2;
        s->bolt_volley[slot]=1;
        ++extras;
    }
    s->bolt_volley[main_slot]=(uint8_t)(extras!=0);
    return extras;
}

void recvx_actor_shoulder_shot(GA_WORK *shot)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const RecvxShoulderCommand *aim=s->shoulder_aim;
    if (!aim || !shot || shot->wpn_no!=s->player.wpnr_no) return;
    unsigned flags=0;
    if (recvx_player_weapon_flags((unsigned)shot->wpn_no,&flags))
        recvx_actor_source_invalid("player.shoulder.weapon");
    if ((flags&0x30000000u)!=0x10000000u) return;
    if (!isfinite(shot->l) || shot->l<=0.0f)
        recvx_actor_source_invalid("player.shoulder.range");
    float vector[3];
    shoulder_muzzle_vector(s,shot->gx,shot->gy,shot->gz,shot->l,vector);
    shot->px=shot->gx;shot->py=shot->gy;shot->pz=shot->gz;
    shot->vx=vector[0]*shot->l;shot->vy=vector[1]*shot->l;shot->vz=vector[2]*shot->l;
    shot->ax=(int)(atan2f(vector[1],sqrtf(vector[0]*vector[0]+vector[2]*vector[2]))*10430.378f);
    shot->ay=(int)(atan2f(-vector[0],-vector[2])*10430.378f);
}
