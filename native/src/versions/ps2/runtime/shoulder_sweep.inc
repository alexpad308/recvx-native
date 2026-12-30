/* Camera clearance only. Keep firearm, player and flashlight queries thin.
 * The current actor wall owner and room mesh are borrowed for one sweep. */
typedef struct ShoulderSweep {
    float start[3],delta[3],low[3],high[3];
    float radius,limit;
    int stationary;
} ShoulderSweep;

static float boom_dot(const float a[3],const float b[3])
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

static void boom_point(float out[3],const float base[3],const float step[3],float t)
{
    for (unsigned k=0;k<3;++k) out[k]=base[k]+step[k]*t;
}

static int boom_overlap(const ShoulderSweep *sweep,const float low[3],const float high[3])
{
    for (unsigned k=0;k<3;++k)
        if (low[k]>sweep->high[k] || high[k]<sweep->low[k]) return 0;
    return 1;
}

/* Return point minus its closest point on the double-sided face. Work in
 * face-local coordinates, including all three edge and vertex regions. */
static void boom_face_gap(const ShoulderTriangle *face,const float point[3],float gap[3])
{
    const float *u=face->edge1,*v=face->edge2;
    float p[3];
    for (unsigned k=0;k<3;++k) p[k]=point[k]-face->start[k];
    const float normal[3]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const float area2=boom_dot(normal,normal);
    const float plane=boom_dot(normal,p);
    const float edges[3][3]={{u[0],u[1],u[2]},{v[0]-u[0],v[1]-u[1],v[2]-u[2]},{-v[0],-v[1],-v[2]}};
    float best=boom_dot(p,p);
    int inside=area2>0.00000001f;
    memcpy(gap,p,sizeof(p));
    for (unsigned i=0;i<3;++i) {
        const float *e=edges[i];
        const float n[3]={normal[1]*e[2]-normal[2]*e[1],normal[2]*e[0]-normal[0]*e[2],
            normal[0]*e[1]-normal[1]*e[0]};
        if (boom_dot(n,p)<0.0f) inside=0;
        const float length2=boom_dot(e,e);
        if (length2>0.0f) {
            const float t=fminf(1.0f,fmaxf(0.0f,boom_dot(p,e)/length2));
            float d[3];
            boom_point(d,p,e,-t);
            const float dist2=boom_dot(d,d);
            if (dist2<best) {
                best=dist2;
                memcpy(gap,d,sizeof(d));
            }
        }
        if (i<2u) {
            const float *next=i==0u ? u : v;
            for (unsigned k=0;k<3;++k) p[k]=point[k]-(face->start[k]+next[k]);
        }
    }
    if (inside) {
        const float scale=plane/area2;
        for (unsigned k=0;k<3;++k) gap[k]=normal[k]*scale;
    }
}

/* bhCheckL2Wall uses an XZ corner plus signed extents for type 4, and
 * a center and radius for type 2. Neither fills its entire bounding box. */
static void boom_wall_gap(const ATR_WORK *wall,const float low[3],const float high[3],
    const float point[3],float gap[3])
{
    for (unsigned k=0;k<3;++k) gap[k]=point[k]-fmaxf(low[k],fminf(high[k],point[k]));
    const float x=point[0]-wall->px,z=point[2]-wall->pz;
    if (wall->type==2) {
        const float length=sqrtf(x*x+z*z);
        const float scale=length>wall->w ? (length-wall->w)/length : 0.0f;
        gap[0]=x*scale;
        gap[2]=z*scale;
    } else if (wall->type==4 && wall->w!=0.0f && wall->d!=0.0f) {
        const float w=wall->w,d=wall->d;
        if ((x-gap[0])/w+(z-gap[2])/d>1.0f) {
            const float t=fmaxf(0.0f,fminf(1.0f,((w-x)*w+z*d)/(w*w+d*d)));
            gap[0]=x-w*(1.0f-t);
            gap[2]=z-d*t;
        }
    }
}

/* Distance to one convex primitive is convex along the path. The tangent
 * gives a safe lower bound on first contact, even at a corner. Exhaustion
 * keeps that bound. At initial overlap allow tangent or separating motion. */
static void boom_advance(ShoulderSweep *sweep,const ShoulderTriangle *face,
    const ATR_WORK *wall,const float low[3],const float high[3])
{
    float t=0.0f;
    for (unsigned i=0;i<10u;++i) {
        float point[3],gap[3];
        boom_point(point,sweep->start,sweep->delta,t);
        if (face) boom_face_gap(face,point,gap);
        else boom_wall_gap(wall,low,high,point,gap);
        if (sweep->stationary) {
            if (boom_dot(gap,gap)<sweep->radius*sweep->radius) sweep->limit=0.0f;
            return;
        }
        const float closing=-boom_dot(gap,sweep->delta);
        if (closing<=0.00001f) return;
        const float length=sqrtf(boom_dot(gap,gap));
        if (length<=sweep->radius+0.001f) break;
        t+=(length-sweep->radius)*length/closing;
        if (t>=sweep->limit) return;
    }
    sweep->limit=t;
}

static void boom_face(ShoulderSweep *sweep,const ShoulderTriangle *face)
{
    for (unsigned k=0;k<3;++k) {
        const float a=face->start[k],b=a+face->edge1[k],c=a+face->edge2[k];
        if ((a<sweep->low[k] && b<sweep->low[k] && c<sweep->low[k]) ||
            (a>sweep->high[k] && b>sweep->high[k] && c>sweep->high[k])) return;
    }
    boom_advance(sweep,face,NULL,NULL,NULL);
}

static void boom_wall(ShoulderSweep *sweep,const ATR_WORK *wall,float room_height)
{
    if (!(wall->flg&1u)) return;
    const float x=wall->px,y=wall->py,z=wall->pz;
    const float w=wall->w,h=wall->h!=0.0f ? wall->h : room_height,d=wall->d;
    const float top=wall->type==7 ? y-0.1f : y;
    float low[3]={fminf(x,x+w),fminf(top,y+h),fminf(z,z+d)};
    float high[3]={fmaxf(x,x+w),fmaxf(top,y+h),fmaxf(z,z+d)};
    switch (wall->type) {
    case 0: case 4: case 7:
        break;
    case 2:
        if (w<=0.0f) return;
        low[0]=x-w;low[2]=z-w;high[2]=z+w;
        break;
    case 6: {
        if (!boom_overlap(sweep,low,high) || wall->id>3u) return;
        const float dx=wall->id==0 ? h : wall->id==3 ? -h : 0.0f;
        const float dz=wall->id==2 ? h : wall->id==1 ? -h : 0.0f;
        const float base=wall->id==1 || wall->id==3 ? y+h : y;
        const ShoulderTriangle first={{x,base,z},{w,dx,0.0f},{0.0f,dz,d}};
        const ShoulderTriangle second={{x+w,base+dx+dz,z+d},{-w,-dx,0.0f},{0.0f,-dz,-d}};
        boom_face(sweep,&first);
        boom_face(sweep,&second);
        return;
    }
    default:
        return; /* The camera's 0x400 line excludes types 1, 3 and 5. */
    }
    if (boom_overlap(sweep,low,high)) boom_advance(sweep,NULL,wall,low,high);
}

static void boom_geometry(const RecvxActorSourceState *owner,ShoulderSweep *sweep)
{
    for (int i=0;i<owner->room.wal_n && sweep->limit>0.0f;++i)
        boom_wall(sweep,&owner->room.walp[i],owner->room.h);
    for (int i=0;i<owner->system.mwal_n && sweep->limit>0.0f;++i)
        boom_wall(sweep,&owner->system.mwalp[i],owner->room.h);
    if (sys->pt_flg&0x20u) {
        for (unsigned n=0;n<shoulder_mesh.count && sweep->limit>0.0f;++n) {
            const unsigned count=shoulder_mesh.nodes[n].triangles;
            for (unsigned first=0;first<count && sweep->limit>0.0f;first+=32u) {
                const ShoulderBlock *block=&shoulder_mesh.nodes[n].blocks[first/32u];
                if (!boom_overlap(sweep,block->low,block->high)) continue;
                for (unsigned i=0;i<32u && first+i<count && sweep->limit>0.0f;++i)
                    boom_face(sweep,&block->faces[i]);
            }
        }
    }
}

/* Only queried after the live wall owner has accepted the nonzero boom
 * line on this same tick. Never pass a zero-length line to bhCheckL2Wall. */
static int boom_occupied(const RecvxActorSourceState *owner,const float point[3],float radius)
{
    ShoulderSweep sweep={0};
    sweep.stationary=1;
    sweep.limit=1.0f;
    sweep.radius=radius;
    for (unsigned k=0;k<3;++k) {
        sweep.start[k]=point[k];
        sweep.low[k]=point[k]-radius;
        sweep.high[k]=point[k]+radius;
    }
    boom_geometry(owner,&sweep);
    return sweep.limit==0.0f;
}

static int shoulder_sweep(RecvxActorSourceState *owner,const float from[3],
    const float delta[3],float radius,float *fraction)
{
    ShoulderSweep sweep;
    const float length2=boom_dot(delta,delta);
    *fraction=1.0f;
    if (!isfinite(radius) || radius<=0.0f || !isfinite(length2)) return -1;
    if (length2<0.00000001f) return 0;
    /* Keep source ownership checks, scratch restoration and the original
     * center line as an upper bound. No mutable wall pointers survive. */
    if (recvx_actor_shoulder_wall(owner,from,delta,&sweep.limit)) return -1;
    sweep.stationary=0;
    sweep.radius=radius;
    for (unsigned k=0;k<3;++k) {
        sweep.start[k]=from[k];
        sweep.delta[k]=delta[k];
        const float end=from[k]+delta[k]*sweep.limit;
        sweep.low[k]=fminf(from[k],end)-radius;
        sweep.high[k]=fmaxf(from[k],end)+radius;
    }
    boom_geometry(owner,&sweep);
    *fraction=sweep.limit;
    return 0;
}
