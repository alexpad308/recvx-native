/* Concrete Ninja services for generated DrawSubItem/MakeTag. The context is
 * call-scoped; accepted menu/SYS writes are never rolled back on failure. */
typedef struct ItemDrawPoint {float x,y,z;} ItemDrawPoint;
typedef union ItemDrawColor {uint32_t word;struct {unsigned char b,g,r,a;} argb;} ItemDrawColor;
_Static_assert(sizeof(ItemDrawColor)==4u,"MakeTag NJS_COLOR projection size");
_Static_assert(sizeof(ItemDrawPoint)==12u,"MakeTag NJS_POINT3 projection size");
typedef struct ItemDrawPolygon {ItemDrawPoint *p;ItemDrawColor *col;void *tex;int num;} ItemDrawPolygon;
typedef struct ItemDrawContext {
    RecvxItemDisplayResource *resource;
    float matrix[16],stack[260][16];
    unsigned depth,folders[3],visited_count,object_mode,node;
    unsigned char visited[256];
    int failure;
    uint64_t scissor;
    unsigned clip_writes;
    /* Original CPU light work, alive only through this DrawSubItem call. */
    ItemDrawSourceLight lights[6];
    ItemDrawSourceColor ambient_function,ambient_material,ambient;
    int light_count;
} ItemDrawContext;
static void file_draw_identity(float *m) {
    memset(m,0,16*sizeof(*m));m[0]=m[5]=m[10]=m[15]=1;
}
static void file_draw_finite(ItemDrawContext *ctx) {
    for(unsigned i=0;i<16u;++i)if(!isfinite(ctx->matrix[i]))ctx->failure=RECVX_ROOM_BAD_MODEL;
}
static int file_draw_push(ItemDrawContext *ctx) {
    if(ctx->failure)return 0;
    if(ctx->depth>=260u) {ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    memcpy(ctx->stack[ctx->depth++],ctx->matrix,sizeof(ctx->matrix));return 1;
}
static void file_draw_pop(ItemDrawContext *ctx) {
    /* njPopMatrix returns FALSE at stack root; original caller ignores it. */
    if(ctx->depth)memcpy(ctx->matrix,ctx->stack[--ctx->depth],sizeof(ctx->matrix));
}
static void file_draw_set(ItemDrawContext *ctx,const float *m) {memcpy(ctx->matrix,m,sizeof(ctx->matrix));file_draw_finite(ctx);}
static void file_draw_get(ItemDrawContext *ctx,float *m) {memcpy(m,ctx->matrix,sizeof(ctx->matrix));}
static void file_draw_unit(ItemDrawContext *ctx) {file_draw_identity(ctx->matrix);}
static void file_draw_clear(ItemDrawContext *ctx) {
    /* njSetView's PS2 view is diag(1,-1,-1); source light coordinates use it. */
    ctx->depth=0;file_draw_identity(ctx->matrix);ctx->matrix[5]=ctx->matrix[10]=-1;
}
static void file_draw_transpose(ItemDrawContext *ctx) {
    /* PS2 njTransposeMatrix transposes only the three basis vectors. */
    for(unsigned a=0;a<3u;++a)for(unsigned b=a+1;b<3u;++b) {
        float t=ctx->matrix[a*4+b];ctx->matrix[a*4+b]=ctx->matrix[b*4+a];ctx->matrix[b*4+a]=t;
    }
}
static void file_draw_translate(ItemDrawContext *ctx,float x,float y,float z) {
    for(unsigned a=0;a<3u;++a)ctx->matrix[12+a]+=x*ctx->matrix[a]+y*ctx->matrix[4+a]+z*ctx->matrix[8+a];
    file_draw_finite(ctx);
}
static void file_draw_rotate(ItemDrawContext *ctx,unsigned a,unsigned b,int angle) {
    /* njRotateX/Y/Z mask before njSinCos; share its quarter-table/sign
     * evaluation with actor and light callers instead of full-circle libm. */
    float s,c;
    if(recvx_player_sincos((int32_t)((uint32_t)angle&65535u),&s,&c)) {
        ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return;
    }
    for(unsigned axis=0;axis<3u;++axis) {
        const float left=ctx->matrix[a*4+axis],right=ctx->matrix[b*4+axis];
        ctx->matrix[a*4+axis]=left*c+right*s;ctx->matrix[b*4+axis]=right*c-left*s;
    }
    file_draw_finite(ctx);
}
static void file_draw_scale(ItemDrawContext *ctx,float x,float y,float z) {
    const float scale[3]={x,y,z};
    for(unsigned a=0;a<3u;++a)for(unsigned b=0;b<3u;++b)ctx->matrix[a*4+b]*=scale[a];
    file_draw_finite(ctx);
}
static void file_draw_multi(ItemDrawContext *ctx,const float *m) {
    recvx_player_matrix_multiply(ctx->matrix,m,ctx->matrix);
    file_draw_finite(ctx);
}
static void file_draw_point(ItemDrawContext *ctx,const float *p,ItemDrawPoint *out) {
    out->x=p[0]*ctx->matrix[0]+p[1]*ctx->matrix[4]+p[2]*ctx->matrix[8]+ctx->matrix[12];
    out->y=p[0]*ctx->matrix[1]+p[1]*ctx->matrix[5]+p[2]*ctx->matrix[9]+ctx->matrix[13];
    out->z=p[0]*ctx->matrix[2]+p[1]*ctx->matrix[6]+p[2]*ctx->matrix[10]+ctx->matrix[14];
    if(!isfinite(out->x)||!isfinite(out->y)||!isfinite(out->z))ctx->failure=RECVX_ROOM_BAD_MODEL;
}
static int file_draw_angle(ItemDrawContext *ctx,float angle) {
    if(!isfinite(angle) || angle < -2147483648.0f || angle >= 2147483648.0f) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    return (int)angle;
}
static RecvxItemDisplayDraw *file_draw_append(ItemDrawContext *ctx,unsigned kind) {
    RecvxItemDisplayDrawView *view=&ctx->resource->draw_view;
    if(ctx->failure)return NULL;
    if(view->count>=RECVX_ITEM_DISPLAY_MAX_DRAWS) {ctx->failure=RECVX_ROOM_BAD_MODEL;return NULL;}
    RecvxItemDisplayDraw *draw=&view->draws[view->count++];
    memset(draw,0,sizeof(*draw));draw->kind=kind;memcpy(draw->matrix,ctx->matrix,sizeof(draw->matrix));return draw;
}
static int file_draw_model(ItemDrawContext *ctx,unsigned node) {
    RecvxMldObjectView object;
    if(ctx->failure)return 0;
    if(node>=ctx->resource->model.object_count ||
       recvx_effect_mld_object(&ctx->resource->model,node,&object) || object.model_offset==UINT32_MAX) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    RecvxItemDisplayDraw *draw=file_draw_append(ctx,0);if(!draw)return 0;draw->node=node;return 1;
}
static int file_draw_folders(ItemDrawContext *ctx) {
    const RecvxItemDisplayResource *r=ctx->resource;
    unsigned node=r->pose[0].child;
    for(unsigned i=0;i<3u;++i) {
        if(node>=r->model.object_count) {ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
        ctx->folders[i]=node;node=r->pose[node].sibling;
    }
    return !ctx->failure;
}
static int file_draw_node_admit(ItemDrawContext *ctx,unsigned node) {
    ctx->node=node;
    if(ctx->failure)return 0;
    if(node>=ctx->resource->model.object_count || ctx->visited[node] || ++ctx->visited_count>256u) {ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    ctx->visited[node]=1;return 1;
}
static void file_draw_object_mode(ItemDrawContext *ctx,int mode) {
    if(mode!=1)ctx->failure=RECVX_ROOM_REQUIRED;else ctx->object_mode=1;
}
static void file_draw_object_begin(ItemDrawContext *ctx) {
    memset(ctx->visited,0,sizeof(ctx->visited));ctx->visited_count=0;
    ++ctx->resource->draw_view.object_instances;
}
static void fv_njRotateEx(ItemDrawContext *ctx,const int32_t *ang,int lv);
static void file_draw_node_scale(ItemDrawContext *ctx,unsigned node) {
    const RecvxMldBlockView *block=&ctx->resource->model;
    const size_t at=16u+(size_t)block->object_offset+(size_t)node*52u+32u;
    if(at>block->size || block->size-at<12u) {ctx->failure=RECVX_ROOM_TRUNCATED;return;}
    float scale[3];memcpy(scale,block->data+at,sizeof(scale));file_draw_scale(ctx,scale[0],scale[1],scale[2]);
}
static int file_draw_model_result(ItemDrawContext *ctx,unsigned node,uint32_t flags) {
    /* The source only consumes this result when bit100 gates a child. Reject
     * that caller without inventing njCnkDrawModelLocal's clipping result. */
    if((flags&0x100u) && !(flags&0x10u) && ctx->resource->pose[node].child!=UINT32_MAX) {ctx->failure=RECVX_ROOM_REQUIRED;return 0;}
    RecvxMldObjectView object;
    if(recvx_effect_mld_object(&ctx->resource->model,node,&object)) {ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    /* The source dereferences pModel; a visible model-less node is malformed,
     * rather than an invisible result that silently advances the traversal. */
    if(object.model_offset==UINT32_MAX) {ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    if(!file_draw_model(ctx,node))return 0;
    return 0; /* Unconsumed: source short-circuits without conditional child. */
}
static int file_draw_texture(ItemDrawContext *ctx) {
    if(!ctx->resource->textures || !ctx->resource->texture_count) {ctx->failure=RECVX_ROOM_REQUIRED;return 0;}return !ctx->failure;
}
static int file_draw_polygon(ItemDrawContext *ctx,const ItemDrawPolygon *p,int count,int flags) {
    if(!p || !p->p || !p->col || p->tex || p->num!=4 || count!=4 || flags!=32) {ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return 0;}
    RecvxItemDisplayDraw *draw=file_draw_append(ctx,1);if(!draw)return 0;
    for(unsigned i=0;i<4u;++i) {
        memcpy(draw->points[i],&p->p[i],sizeof(draw->points[i]));draw->colors[i]=p->col[i].word;
        for(unsigned a=0;a<3u;++a)if(!isfinite(draw->points[i][a]))ctx->failure=RECVX_ROOM_BAD_MODEL;
    }
    return !ctx->failure;
}
_Static_assert(sizeof(ItemDrawSourceLight)==64u,"Original CNK_LIGHT pointer-free size");
_Static_assert(sizeof(ItemDrawSourceColor)==16u,"Original VU1_COLOR pointer-free size");
_Static_assert(offsetof(ItemDrawSourceLight,fWx)==32u && offsetof(ItemDrawSourceLight,fCx)==48u,
    "Original CNK_LIGHT world/camera positions");
static void file_draw_unit_translation(ItemDrawContext *ctx) {
    /* Original sqc2 vf0 stores (0,0,0,1), preserving the basis. */
    ctx->matrix[12]=ctx->matrix[13]=ctx->matrix[14]=0;ctx->matrix[15]=1;
}
static void file_draw_light_point_matrix(ItemDrawContext *ctx,ItemDrawSourceLight *light) {
    const float point[3]={light->fWx,light->fWy,light->fWz};
    ItemDrawPoint out;file_draw_point(ctx,point,&out);
    light->fCx=out.x;light->fCy=out.y;light->fCz=out.z;
}
static int file_draw_light_publish(ItemDrawContext *ctx) {
    RecvxItemDisplayDrawView *view=&ctx->resource->draw_view;
    if(ctx->failure)return 0;
    /* Concrete caller sets exactly one enabled point light; other source
     * modes retain explicit required rejection at this backend boundary. */
    if(ctx->light_count!=1 || !ctx->lights[0].ulState || ctx->lights[0].ulMode!=1u) {
        ctx->failure=RECVX_ROOM_REQUIRED;return 0;
    }
    const ItemDrawSourceLight *light=&ctx->lights[0];
    const float captured[]={ctx->ambient.fR,ctx->ambient.fG,ctx->ambient.fB,
        light->fCx,light->fCy,light->fCz,light->fR,light->fG,light->fB,light->fNearRR,light->fFarRR};
    for(unsigned i=0;i<sizeof(captured)/sizeof(captured[0]);++i)if(!isfinite(captured[i])) {
        ctx->failure=RECVX_ROOM_BAD_ARGUMENT;return 0;
    }
    view->ambient[0]=ctx->ambient.fR;view->ambient[1]=ctx->ambient.fG;view->ambient[2]=ctx->ambient.fB;
    /* PS2 njSetView basis is diag(1,-1,-1). Convert only the derived view
     * to existing native positive-forward coordinates after original math. */
    view->light_point[0]=light->fCx;view->light_point[1]=-light->fCy;view->light_point[2]=-light->fCz;
    view->light_color[0]=light->fR;view->light_color[1]=light->fG;view->light_color[2]=light->fB;
    view->light_near_squared=light->fNearRR;view->light_far_squared=light->fFarRR;
    view->light_count=1;return 1;
}

/* njUserClipping's packet replacement is call-local. Draw capture consumes the
 * committed register before mode0 resets it; no persistent parallel GS state. */
static int file_clip_ftoi(ItemDrawContext *ctx,int32_t out[4],const float in[4]) {
    for(unsigned i=0;i<4u;++i) {
        /* Accepted coordinates fit VU FTOI0 and both source +32 operations.
         * Out-of-range VU saturation is an explicit unimplemented boundary. */
        if(!isfinite(in[i]) || in[i]<-2147483648.0f || in[i]>=2147483520.0f) {
            ctx->failure=RECVX_ROOM_REQUIRED;return 0;
        }
        out[i]=(int32_t)in[i];
    }
    return 1;
}
static uint64_t file_clip_pack(int32_t x0,int32_t x1,int32_t y0,int32_t y1) {
    /* Match source unmasked OR packing, including sign extension. */
    return (uint64_t)(int64_t)x0 | ((uint64_t)(int64_t)x1<<16) |
        ((uint64_t)(int64_t)y0<<32) | ((uint64_t)(int64_t)y1<<48);
}
static int file_clip_commit(ItemDrawContext *ctx,uint64_t value) {
    if(ctx->failure)return 0;
    ctx->scissor=value;++ctx->clip_writes;return 1;
}
static int file_clip_capture(ItemDrawContext *ctx) {
    if(ctx->failure || ctx->clip_writes!=1u) {
        ctx->failure=RECVX_ROOM_REQUIRED;return 0;
    }
    RecvxItemDisplayDrawView *view=&ctx->resource->draw_view;
    view->source_scissor=ctx->scissor;
    view->scissor[0]=(int32_t)(ctx->scissor&2047u);
    view->scissor[1]=(int32_t)((ctx->scissor>>32)&2047u);
    view->scissor[2]=(int32_t)((ctx->scissor>>16)&2047u)+1;
    view->scissor[3]=(int32_t)((ctx->scissor>>48)&2047u)+1;
    view->scissor_ready=1;return 1;
}
