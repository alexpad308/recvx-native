/* Portable services for bhObj005. The source O_WRK/SYS retain control and
 * retirement; host indices replace only guest pointers embedded in float X.
 * Animation samples use a finite edge extension; no arena padding is read. */
static unsigned water_object_index(RecvxActorSourceState *s,const O_WRK *object)
{
    if(s && object)for(unsigned i=4u;i<(unsigned)s->room.obj_n && i<128u;++i)
        if(object==&s->objects[i])return i;
    recvx_actor_source_require("object.water.source-identity");
}

int recvx_actor_object_water_int(float value)
{
    if(!isfinite(value) || value < -2147483648.0f || value >= 2147483520.0f)
        recvx_actor_source_invalid("object.water.signed-conversion");
    return (int)value;
}

void recvx_actor_object_water_extent(int x,int z)
{
    if(x<=0 || z<=0 || (int64_t)x*z>INT_MAX/4)
        recvx_actor_source_invalid("object.water.grid-extent");
}

int recvx_actor_object_water_index(int x,int z)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s)recvx_actor_source_require("object.water.grid-owner");
    const int64_t index=(int64_t)x*s->system.wt_zp+z;
    if(index<0 || index>=s->system.wt_nbpt)
        recvx_actor_source_require("object.water.grid-index-owner");
    return (int)index;
}

unsigned char *recvx_actor_object_water_allocate(int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->object_water_allocate || bytes<=0 || alignment!=64)
        recvx_actor_source_require("object.water.room-arena-owner");
    unsigned char *result=s->object_water_allocate(bytes,alignment);
    if(!result)recvx_actor_source_require("object.water.room-arena-exhausted");
    return result;
}

NJS_CNK_MODEL *recvx_actor_object_water_model(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=water_object_index(s,object);
    if(!s->object_water_model || s->water_model.vlist ||
       !s->object_water_model(s->service_context,index,&s->water_model) ||
       !s->water_model.vlist || s->water_model.vlist_size<72u ||
       s->water_model.vlist_size>INT_MAX)
        recvx_actor_source_require("object.water.mutable-vlist-owner");
    const unsigned char *bytes=(const unsigned char *)s->water_model.vlist;
    const unsigned count=(unsigned)bytes[6]|(unsigned)bytes[7]<<8;
    if(count<4u || s->water_model.vlist_size!=72u+count*32u)
        recvx_actor_source_require("object.water.point-normal32-layout");
    unsigned char *original=recvx_actor_object_water_allocate((int)s->water_model.vlist_size,64);
    memcpy(original,bytes,s->water_model.vlist_size);
    s->water_model.vlist=(int *)original;
    s->water_indices=(int32_t *)recvx_actor_object_water_allocate((int)(count*4u),64);
    s->water_index=index;s->water_count=count;
    return &s->water_model;
}

void recvx_actor_object_water_map(O_WRK *object,int vertex,const void *point,const float *cell)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(water_object_index(s,object)!=s->water_index || vertex<0 ||
       (unsigned)vertex>=s->water_count || !s->water_indices ||
       point!=object->exp1+64u+(size_t)vertex*32u)
        recvx_actor_source_require("object.water.guest-pointer-map");
    const ptrdiff_t index=cell-(const float *)s->system.wt_wvp;
    if(index<0 || index>=s->system.wt_nbpt)
        recvx_actor_source_require("object.water.guest-grid-pointer");
    s->water_indices[vertex]=(int32_t)index;
}

/* bhEff108 writes the exact bhObj005 height field. Validate at each original
 * write, so an unsupported later cell cannot roll back an accepted prefix. */
int recvx_actor_ripple_int(float value)
{
    if(!isfinite(value) || value < -32767.0f || value > 32767.0f)
        recvx_actor_source_invalid("water.ripple.integer-domain");
    return (int)value;
}

float *recvx_actor_ripple_cell(int x,int z)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->system.wt_wvp || s->system.wt_nbpt<=0 || s->system.wt_zp<=0)
        recvx_actor_source_require("water.ripple.shared-grid-owner");
    const int64_t index=(int64_t)x*s->system.wt_zp+z;
    if(index<0 || index>=s->system.wt_nbpt)
        recvx_actor_source_require("water.ripple.cell-owner");
    return (float *)s->system.wt_wvp+(size_t)index;
}

int recvx_actor_object_water_flag(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->ufo_borrow.state_flags)
        recvx_actor_source_require("object.water.live-sys-flags");
    return (*s->ufo_borrow.state_flags&0x40u)!=0u;
}

void recvx_actor_object_water_flag_set(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)recvx_actor_object_water_flag();
    *s->ufo_borrow.state_flags|=0x40u;s->system.st_flg|=0x40u;
}

void recvx_actor_object_water_clear(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->system.wt_wvp || s->system.wt_nbpt<=0)
        recvx_actor_source_require("object.water.shared-grid-reset-owner");
    memset(s->system.wt_wvp,0,(size_t)s->system.wt_nbpt*4u);
}

void recvx_actor_object_water_uv(O_WRK *object,int16_t u,int16_t v)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=water_object_index(s,object);
    if(!s->object_water_uv || !s->object_water_uv(s->service_context,index,u,v))
        recvx_actor_source_require("object.water.uv2-mutable-plist");
}

static void water_buffers(O_WRK *object,int count,RecvxActorSourceState **owner,
    const unsigned char **original,unsigned char **destination,float **grid)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(water_object_index(s,object)!=s->water_index || count<4 ||
       (unsigned)count!=s->water_count || !s->water_indices ||
       !object->exp1 || object->exp2!=(unsigned char *)s->water_model.vlist ||
       !s->system.wt_wvp || object->exp0!=s->system.wt_wvp ||
       s->system.wt_xp<=0 || s->system.wt_zp<=0 ||
       (int64_t)s->system.wt_xp*s->system.wt_zp!=s->system.wt_nbpt)
        recvx_actor_source_require("object.water.continuous-work-owner");
    *owner=s;*original=object->exp1+64u;*destination=object->exp2+64u;
    *grid=(float *)s->system.wt_wvp;
}

static float water_cell(RecvxActorSourceState *s,const float *grid,int64_t index)
{
    if(index<0 || index>=s->system.wt_nbpt)
        recvx_actor_source_require("object.water.neighbor-arena-byte-owner");
    const float result=grid[(size_t)index];
    if(!isfinite(result))recvx_actor_source_invalid("object.water.nonfinite-grid");
    return result;
}

/* Native completion: a water surface has no adjacent row outside its grid.
 * Extend the nearest edge cell for normal sampling (zero outward slope).
 * Interior reads keep the source order; invalid centers/owners remain required.
 * This also removes the original linear row wrap at Z edges. It is an explicit
 * native boundary rule, not a reconstruction of PS2 out-of-arena bytes. */
static float water_neighbor(RecvxActorSourceState *s,const float *grid,int64_t cell,int dx,int dz)
{
    if(cell<0 || cell>=s->system.wt_nbpt)
        recvx_actor_source_require("object.water.neighbor-center-owner");
    const int64_t x=cell/s->system.wt_zp,z=cell%s->system.wt_zp;
    const int64_t nx=x+dx,nz=z+dz;
    if(nx<0 || nx>=s->system.wt_xp || nz<0 || nz>=s->system.wt_zp)
        return water_cell(s,grid,cell);
    return water_cell(s,grid,nx*s->system.wt_zp+nz);
}

static void water_height(const unsigned char *original,unsigned char *destination,
    unsigned vertex,float height)
{
    float y;memcpy(&y,original+(size_t)vertex*32u+4u,4u);y+=height;
    memcpy(destination+(size_t)vertex*32u+4u,&y,4u);
}

void recvx_actor_object_water_wave(O_WRK *object,int count,int parity)
{
    RecvxActorSourceState *s;const unsigned char *original;unsigned char *destination;float *grid;
    water_buffers(object,count,&s,&original,&destination,&grid);
    /* Original EE loop: alternate normals and Y, with a special Y0 prefix
     * on even gfrm_ct. Odd counts intentionally leave the authored tail. */
    int iterations=count/2;
    unsigned vertex=parity?0u:1u;
    if(!parity) {
        water_height(original,destination,0u,water_cell(s,grid,s->water_indices[0]));
        --iterations;
    }
    for(int i=0;i<iterations;++i,vertex+=2u) {
        const int64_t cell=s->water_indices[vertex];
        const float minusz=water_neighbor(s,grid,cell,0,-1);
        const float plusx=water_neighbor(s,grid,cell,1,0);
        const float plusz=water_neighbor(s,grid,cell,0,1);
        const float minusx=water_neighbor(s,grid,cell,-1,0);
        /* VU0_WAVE_INIT/CALC: y=-2, x=-(+x--x), z=-(-z++z),
         * normalized by the L1 norm (not Euclidean length). */
        float n[4]={-(plusx-minusx),-2.0f,-(-minusz+plusz),0.0f};
        const float norm=(fabsf(n[0])+fabsf(n[1]))+fabsf(n[2]);
        const float q=1.0f/norm;
        n[0]*=q;n[1]*=q;n[2]*=q;
        water_height(original,destination,vertex+1u,
            water_cell(s,grid,s->water_indices[vertex+1u]));
        memcpy(destination+(size_t)vertex*32u+16u,n,16u);
    }
    /* The EE speculative next pointer is in the validated original copy;
     * it is not dereferenced after the last iteration. */
}

void recvx_actor_object_water_decay(O_WRK *object)
{
    RecvxActorSourceState *s;const unsigned char *original;unsigned char *destination;float *grid;
    water_buffers(object,object->ct2,&s,&original,&destination,&grid);
    (void)original;(void)destination;
    const int blocks=s->system.wt_nbpt/16;
    if(blocks<=0)recvx_actor_source_require("object.water.decay-loop-extent");
    /* Retail ELF delay-slot evidence: vf6 retains the initial second quad
     * across blocks. The trailing path has no stores, including remainder0. */
    float retained[4];memcpy(retained,grid+4u,sizeof(retained));
    for(int block=0;block<blocks;++block)for(unsigned lane=0;lane<16u;++lane) {
        const float value=lane>=4u && lane<8u?retained[lane-4u]:grid[(size_t)block*16u+lane];
        const float decayed=value-0.2f;
        grid[(size_t)block*16u+lane]=decayed>0.0f?decayed:0.0f;
    }
}

void recvx_actor_object_water_publish(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=water_object_index(s,object);
    if(index!=s->water_index || !object->exp2 || !s->object_water_publish ||
       !s->object_water_publish(s->service_context,index,object->exp2,s->water_model.vlist_size))
        recvx_actor_source_require("object.water.geometry-consumer-owner");
}
