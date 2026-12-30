/* Player firearm and boom share the live, mutable PS2 wall set. This query
 * borrows only bhCheckL2Wall's scratch. It never advances the effect pool. */
static float actor_wall_distance(RecvxActorSourceState *s,
    const float from[3],const float delta[3],float length,unsigned mask)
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
    const int hit=recvx_actor_player_line_wall(&line,mask,&distance);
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

static int actor_wall_fraction(RecvxActorSourceState *s,const float from[3],unsigned mask,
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
        *fraction=actor_wall_distance(s,from,delta,length,mask)/length;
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

int recvx_actor_shoulder_wall(RecvxActorSourceState *s,const float from[3],
    const float delta[3],float *fraction)
{
    return actor_wall_fraction(s,from,0x400u,delta,fraction);
}

int recvx_actor_pickup_clear(RecvxActorSourceState *s,const float from[3],const float delta[3])
{
    /* Include movement barriers that allow bullets through. */
    float fraction=0.0f;
    return !actor_wall_fraction(s,from,0u,delta,&fraction) && fraction>=1.0f;
}

/* Keep the full center-ray interval. If the front surface is already
 * behind the muzzle, the exit still bounds a forward convergence point. */
typedef struct ShoulderContact {
    float enter,exit;
    NJS_CAPSULE shape;
    int slot,joint;
} ShoulderContact;

static void shoulder_roots(float a,float b,float c,float offset,float slope,
    float height,float *first,float *last)
{
    const float disc=b*b-a*c;
    if(a<=0.000001f || disc<0.0f)return;
    const float root=sqrtf(disc);
    for(int side=-1;side<=1;side+=2) {
        const float t=(-b+(float)side*root)/a;
        const float axial=offset+t*slope;
        if(axial>=0.0f && axial<=height) {
            *first=fminf(*first,t);
            *last=fmaxf(*last,t);
        }
    }
}

static void shoulder_capsule(const RecvxShoulderCommand *aim,const NJS_CAPSULE *body,
    int slot,int joint,ShoulderContact *hit)
{
    if(!(body->r>0.0f))return;
    const float *ray=aim->direction;
    const float axis[3]={body->c2.x-body->c1.x,body->c2.y-body->c1.y,body->c2.z-body->c1.z};
    float offset[3]={aim->origin[0]-body->c1.x,aim->origin[1]-body->c1.y,aim->origin[2]-body->c1.z};
    const float rr=body->r*body->r,aa=shoulder_dot(axis,axis);
    float first=FLT_MAX,last=-FLT_MAX;
    if(aa>0.00001f) {
        const float ar=shoulder_dot(axis,ray),ao=shoulder_dot(axis,offset);
        /* Perpendicular components avoid cancellation along long axes. */
        float p[3],v[3];
        for(unsigned k=0;k<3u;++k) {
            p[k]=offset[k]-axis[k]*(ao/aa);
            v[k]=ray[k]-axis[k]*(ar/aa);
        }
        shoulder_roots(shoulder_dot(v,v),shoulder_dot(p,v),shoulder_dot(p,p)-rr,
            ao,ar,aa,&first,&last);
    }
    for(unsigned cap=0;cap<2u;++cap) {
        shoulder_roots(1.0f,shoulder_dot(offset,ray),shoulder_dot(offset,offset)-rr,
            0.0f,0.0f,0.0f,&first,&last);
        for(unsigned k=0;k<3u;++k)offset[k]-=axis[k];
    }
    /* The shoulder camera clips at one world unit. */
    if(last<1.0f || fmaxf(first,1.0f)>=hit->enter || !isfinite(first) || !isfinite(last))return;
    hit->enter=first;
    hit->exit=last;
    hit->shape=*body;
    hit->slot=slot;
    hit->joint=joint;
}

/* Read the same CPCL rows and current matrices as bhCheckCapCol2Capsule,
 * without running a second attack or publishing cpcl_no. Only adopt a
 * complete table. Missing optional pose data leaves the original body
 * available; the actual gun pass retains its own required checks. */
static int shoulder_parts(RecvxActorSourceState *s,const BH_PWORK *target,
    int slot,ShoulderContact *hit)
{
    const ML_WORK *model=target->mlwP;
    const CPCL *row=target->cpcl;
    if(target->id==11u || !row || !model_descriptor_owned(s,model) ||
       !model->owP || !model->obj_num || model->obj_num>64u ||
       !parent_joint_owned(s,target,(int)model->obj_num-1))return 0;
    ShoulderContact best=*hit;
    while(recvx_actor_cpcl_row_owned(target->cpcl,row)) {
        if(!row->cap_r) {
            if(row==target->cpcl)return 0;
            *hit=best;
            return 1;
        }
        const int a=row->jnt_a,b=row->jnt_b;
        if(row->cap_r<0 || (unsigned)a>=model->obj_num || (unsigned)b>=model->obj_num)return 0;
        const O_WORK *joints=model->owP;
        NJS_CAPSULE part;
        part.r=0.1f*(float)row->cap_r;
        if(a==b) {
            ++row;
            if(!recvx_actor_cpcl_row_owned(target->cpcl,row))return 0;
            const NJS_POINT3 local={0.1f*(float)row->jnt_a,0.1f*(float)row->jnt_b,0.1f*(float)row->cap_r};
            njCalcPoint(&joints[a].mtx,&local,&part.c1);
            part.c2=part.c1;
        } else {
            const float *p=joints[a].mtx+12,*q=joints[b].mtx+12;
            part.c1=(NJS_POINT3){p[0],p[1],p[2]};
            part.c2=(NJS_POINT3){q[0],q[1],q[2]};
        }
        if(!isfinite(part.c1.x) || !isfinite(part.c1.y) || !isfinite(part.c1.z) ||
           !isfinite(part.c2.x) || !isfinite(part.c2.y) || !isfinite(part.c2.z))return 0;
        shoulder_capsule(s->shoulder_aim,&part,slot,a,&best);
        ++row;
    }
    return 0;
}

static float shoulder_muzzle_vector(RecvxActorSourceState *s,float x,float y,float z,
    float range,float vector[3],GA_WORK *shot,int node)
{
    const RecvxShoulderCommand *aim=s->shoulder_aim;
    const float *d=aim->direction;
    float muzzle[3]={x,y,z};
    for(unsigned k=0;k<3u;++k)vector[k]=muzzle[k]-aim->origin[k];
    float depth=shoulder_dot(vector,d);
    if(!isfinite(depth))recvx_actor_source_invalid("player.shoulder.muzzle");
    /* Account for the boom without extending the actual weapon range. */
    const float length=range+fmaxf(depth,0.0f);
    const float delta[3]={d[0]*length,d[1]*length,d[2]*length};
    const float wall=actor_wall_distance(s,aim->origin,delta,length,0x400u);
    ShoulderContact hit={0};
    hit.enter=wall;
    hit.slot=hit.joint=-1;
    if(s->system.ewk_n>128u)recvx_actor_source_invalid("player.shoulder.targets");
    for(unsigned i=0;i<s->system.ewk_n;++i) {
        const BH_PWORK *target=&s->actors[i];
        if((target->flg&0x21u)!=0x21u || (target->flg&6u) || recvx_actor_terminal(s,target) ||
           (target->stflg&0x1000000u))continue;
        if((target->flg&0x80u) && (recvx_actor_parent_status(target)&0x1000000u))continue;
        if(!shoulder_parts(s,target,(int)i,&hit))
            shoulder_capsule(aim,&target->watr,(int)i,-1,&hit);
    }
    /* The PS2 ray starts at a partial wrist offset. Resolve the visible
     * muzzle with bhSetGunFire's full local offset and hand convention.
     * Never move the start through cover or past a near contact. */
    float extension=0.0f;
    if(shot) {
        const unsigned weapon=(shot->wpn_no==3 && (shot->at_flg&0x100u)) ?
            6u : (unsigned)shot->wpn_no;
        NJS_POINT3 local=recvx_actor_muzzle_offset(weapon),world;
        if(node==13)local.x=-local.x;
        NJS_MATRIX matrix;
        njCalcPoint(recvx_actor_player_weapon_joint(&s->player,node,&matrix),&local,&world);
        const float barrel[3]={world.x-x,world.y-y,world.z-z};
        const float size=sqrtf(shoulder_dot(barrel,barrel));
        const float tip_depth=depth+shoulder_dot(barrel,d);
        if(!isfinite(size) || !isfinite(tip_depth))recvx_actor_source_invalid("player.shoulder.barrel");
        /* Ease back over one barrel length as the visible tip approaches
         * the contact. A blocked barrel retains the original start. */
        if(size>0.001f && tip_depth<hit.enter && tip_depth>1.0f &&
           actor_wall_distance(s,muzzle,barrel,size,0x400u)>=size) {
            extension=fminf(1.0f,(hit.enter-tip_depth)/size);
            for(unsigned k=0;k<3u;++k) {
                muzzle[k]+=extension*barrel[k];
                vector[k]=muzzle[k]-aim->origin[k];
            }
            shot->gx=muzzle[0];shot->gy=muzzle[1];shot->gz=muzzle[2];
            depth=shoulder_dot(vector,d);
        }
    }
    float distance=wall;
    if(hit.slot>=0) {
        const float front=fmaxf(1.0f,hit.enter);
        const float back=fminf(wall,hit.exit);
        distance=front;
        if(back>depth && front<depth+hit.shape.r) {
            /* Blend continuously into the remaining chord at point blank.
             * No fixed push through a tangent, a wall or another target. */
            const float blend=1.0f-fmaxf(0.0f,front-depth)/hit.shape.r;
            const float middle=0.5f*(fmaxf(depth,front)+back);
            distance+=blend*(middle-front);
        }
        distance=fminf(distance,wall);
    }
    for(unsigned k=0;k<3u;++k)vector[k]=d[k]*distance-vector[k];
    const float span=sqrtf(shoulder_dot(vector,vector));
    if(!isfinite(span))recvx_actor_source_invalid("player.shoulder.muzzle");
    const int forward=span>=0.001f && shoulder_dot(vector,d)>0.0f;
    if(forward) {
        for(unsigned k=0;k<3u;++k)vector[k]/=span;
    } else memcpy(vector,d,3*sizeof(float));
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(aim->trace) {
        RecvxShoulderTrace *trace=aim->trace;
        *trace=(RecvxShoulderTrace){0};
        trace->frame=aim->frame;
        trace->weapon=(unsigned)s->player.wpnr_no;
        memcpy(trace->eye,aim->origin,sizeof(trace->eye));
        memcpy(trace->muzzle,muzzle,sizeof(trace->muzzle));
        trace->radius=hit.shape.r;
        trace->from[0]=hit.shape.c1.x;trace->from[1]=hit.shape.c1.y;trace->from[2]=hit.shape.c1.z;
        trace->to[0]=hit.shape.c2.x;trace->to[1]=hit.shape.c2.y;trace->to[2]=hit.shape.c2.z;
        for(unsigned k=0;k<3u;++k) {
            trace->focus[k]=aim->origin[k]+d[k]*distance;
            trace->end[k]=muzzle[k]+vector[k]*(forward ? span : 5.0f);
        }
        fprintf(stderr,"Native aim ray: room=%d/%d generation=%llu frame=%u weapon=%u "
            "eye=(%.3f,%.3f,%.3f) muzzle=(%.3f,%.3f,%.3f) focus=(%.3f,%.3f,%.3f) "
            "slot=%d epoch=%llu joint=%d radius=%.3f entry=%.3f exit=%.3f wall=%.3f depth=%.3f forward=%d node=%d extension=%.3f\n",
            s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
            trace->frame,trace->weapon,trace->eye[0],trace->eye[1],trace->eye[2],muzzle[0],muzzle[1],muzzle[2],
            trace->focus[0],trace->focus[1],trace->focus[2],hit.slot,
            (unsigned long long)(hit.slot<0 ? 0u : s->slot_generation[hit.slot]),
            hit.joint,hit.shape.r,hit.enter,hit.exit,wall,depth,forward,node,extension);
    }
#endif
    /* A contact wholly behind the muzzle cannot guide a forward arc. */
    return forward ? span : 0.0f;
}

#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
void recvx_actor_trace_wall(const NJS_POINT3 *position)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxShoulderTrace *trace=s->shoulder_aim->trace;
    if(!trace || trace->frame!=s->shoulder_aim->frame ||
       trace->weapon!=(unsigned)s->player.wpnr_no)return;
    if(!trace->hits) {
        trace->hits=1u;
        trace->impact[0]=position->x;
        trace->impact[1]=position->y;
        trace->impact[2]=position->z;
    }
    fprintf(stderr,"Native aim wall: generation=%llu frame=%u weapon=%u position=(%.3f,%.3f,%.3f)\n",
        (unsigned long long)s->room_generation,trace->frame,trace->weapon,
        position->x,position->y,position->z);
}
#endif

static void shoulder_projectile(RecvxActorSourceState *s,EF_WORK *effect,NJS_POINT3 *step)
{
    const float speed=sqrtf(step->x*step->x+step->y*step->y+step->z*step->z);
    if(!isfinite(speed) || speed<0.001f)recvx_actor_source_invalid("player.shoulder.projectile");
    float ray[3];
    const float range=shoulder_muzzle_vector(s,effect->px,effect->py,effect->pz,300.0f,ray,NULL,0);
    // bhEff130 integrates position before subtracting 0.02 each tick.
    if(effect->id==130u && effect->type<4u && range>speed && range<160.0f) {
        const float flight=range/speed;
        ray[1]+=0.01f*(flight-1.0f)/speed;
        const float norm=sqrtf(shoulder_dot(ray,ray));
        if(norm>0.001f)for(unsigned k=0;k<3u;++k)ray[k]/=norm;
    }
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(s->shoulder_aim->trace && range>0.0f) {
        RecvxShoulderTrace *trace=s->shoulder_aim->trace;
        for(unsigned k=0;k<3u;++k)trace->end[k]=trace->muzzle[k]+ray[k]*range;
    }
#endif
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
        shoulder_muzzle_vector(s,origin.px,origin.py,origin.pz,300.0f,ray,NULL,0);
        center.x=3.0f*ray[0];center.y=3.0f*ray[1];center.z=3.0f*ray[2];
        origin.ax=(short)(atan2f(ray[1],sqrtf(ray[0]*ray[0]+ray[2]*ray[2]))*10430.378f);
        origin.ay=(short)(int)(atan2f(-ray[0],-ray[2])*10430.378f);
    }
    const int main_slot=bhSetEffectTb(&origin,&center,NULL,0);
    if(main_slot<0)return 0;
    s->effects[main_slot].mode2=1;
    int extras=0;
    for(int sign=-1;sign<=1;sign+=2) {
        const int turn=sign*1092; /* 6 degrees in a 65536-unit turn. */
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

void recvx_actor_shoulder_shot(GA_WORK *shot,int node)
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
    shoulder_muzzle_vector(s,shot->gx,shot->gy,shot->gz,shot->l,vector,shot,node);
    shot->px=shot->gx;shot->py=shot->gy;shot->pz=shot->gz;
    shot->vx=vector[0]*shot->l;shot->vy=vector[1]*shot->l;shot->vz=vector[2]*shot->l;
    shot->ax=(int)(atan2f(vector[1],sqrtf(vector[0]*vector[0]+vector[2]*vector[2]))*10430.378f);
    shot->ay=(int)(atan2f(-vector[0],-vector[2])*10430.378f);
}
