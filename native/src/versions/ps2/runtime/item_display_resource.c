#include "versions/ps2/runtime/item_display_resource.h"
#include "versions/ps2/runtime/item_tables.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stddef.h>
_Static_assert(sizeof(RecvxItemDisplayCamera)==0xc0u,"STCAM semantic layout size");
_Static_assert(offsetof(RecvxItemDisplayCamera,rotmat)==0x40u,"STCAM rotation matrix offset");
_Static_assert(offsetof(RecvxItemDisplayCamera,pos_0)==0x80u,"STCAM position offset");
_Static_assert(offsetof(RecvxItemDisplayCamera,cax)==0xa4u,"STCAM rotation delta offset");
_Static_assert(offsetof(RecvxItemDisplayCamera,dis)==0xb0u,"STCAM distance offset");
int recvx_item_display_projection(float panel_x,float output[16]) {
    if(!output || !isfinite(panel_x))return RECVX_ROOM_BAD_ARGUMENT;
    /* njPers adds dist*y/z to screen Y. D3D viewport Y descends from +1,
       so only the clip-space Y scale is negated; source rotations stay intact. */
    const float screen[5]={500.0f,352.0f,184.0f,235.0f+panel_x,224.0f};
    return recvx_item_display_projection_screen(screen,output);
}
int recvx_item_display_projection_screen(const float screen[5],float output[16]) {
    if(!screen || !output)return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<5u;++i)if(!isfinite(screen[i]))return RECVX_ROOM_BAD_ARGUMENT;
    if(screen[0]<=0 || screen[1]<=0 || screen[2]<=0)return RECVX_ROOM_BAD_ARGUMENT;
    /* Isolated tool compatibility profile; production captures source state. */
    const float clip_depth[4]={1.0f,99.0f,-65536.0f/98.0f,-6488064.0f/98.0f};
    return recvx_item_display_projection_state(screen,clip_depth,output);
}
int recvx_item_display_projection_state(const float screen[5],const float clip_depth[4],float output[16]) {
    if(!screen || !clip_depth || !output)return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<5u;++i)if(!isfinite(screen[i]))return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<4u;++i)if(!isfinite(clip_depth[i]))return RECVX_ROOM_BAD_ARGUMENT;
    if(screen[0]<=0 || screen[1]<=0 || screen[2]<=0 || clip_depth[0]<1.0f ||
       clip_depth[1]<=clip_depth[0] || clip_depth[1]>65535.0f)return RECVX_ROOM_BAD_ARGUMENT;
    /* CalcPs2ZbuffAB uses negative view Z (both a and b are negative).
     * This display adapter uses positive camera Z, so GS reverse depth is
     * (a - b/Z) / 65536. D3D clips homogeneous Z against [0,W]. */
    const float projection[16]={
        screen[0]/320.0f,0,0,0, 0,-screen[0]/240.0f,0,0,
        screen[3]/320.0f-1.0f,1.0f-screen[4]/240.0f,clip_depth[2]/65536.0f,1,
        0,0,-clip_depth[3]/65536.0f,0};
    memcpy(output,projection,sizeof(projection));
    return RECVX_ROOM_OK;
}
static void display_rotate(float matrix[16],unsigned a,unsigned b,int angle) {
    const int signed_angle=(int16_t)(uint16_t)angle;
    const float radians=(float)signed_angle*0.00009587379924f;
    const float sine=sinf(radians),cosine=cosf(radians);
    for(unsigned axis=0;axis<3;++axis){
        const float left=matrix[a*4+axis],right=matrix[b*4+axis];
        matrix[a*4+axis]=left*cosine+right*sine;
        matrix[b*4+axis]=right*cosine-left*sine;
    }
}
static void display_matrix_identity(float matrix[16]) {
    memset(matrix,0,16*sizeof(*matrix));
    matrix[0]=matrix[5]=matrix[10]=matrix[15]=1;
}
static void display_matrix_translate(float matrix[16],float x,float y,float z) {
    for(unsigned axis=0;axis<3u;++axis)
        matrix[12+axis]+=x*matrix[axis]+y*matrix[4+axis]+z*matrix[8+axis];
}
#include "item_camera.inc"
int recvx_item_display_resource_id(uint16_t item_id,uint16_t *resource_id) {
    if(!resource_id || !item_id || item_id>=160u)return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned hide=recvx_source_dsptbl[item_id].hide;
    if(hide>=41u || recvx_source_itemflg[hide][6]>=16u)return RECVX_ROOM_BAD_MODEL;
    unsigned id=recvx_source_itemidtbl[recvx_source_itemflg[hide][6]];
    if(!id)id=item_id;
    if(id==131u)id=5u;
    if(id==136u)id=33u;
    *resource_id=(uint16_t)id;return RECVX_ROOM_OK;
}
/* Call-local ABI view; the resource or explicit tool transaction owns data. */
typedef struct ItemDisplayProfileContext {
    RecvxRoomObjectPose *pose;
    uint32_t *flags;
    unsigned count;
    uint8_t visited[256];
    int failure;
} ItemDisplayProfileContext;
static int display_profile_enter(ItemDisplayProfileContext *ctx,unsigned node) {
    if(node>=ctx->count || ctx->visited[node]) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    ctx->visited[node]=1;return 1;
}
static int display_profile_angle(ItemDisplayProfileContext *ctx,unsigned node,
    unsigned siblings,unsigned axis,int angle) {
    if(node>=ctx->count){ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    for(unsigned i=0;i<siblings;++i) {
        node=ctx->pose[node].sibling;
        if(node>=ctx->count){ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;}
    }
    ctx->pose[node].angles[axis]=angle;return 1;
}
#include "item_display_profile.inc"
static ItemDisplayProfileContext display_profile_context(RecvxRoomObjectPose *pose,
    uint32_t *flags,unsigned count) {
    ItemDisplayProfileContext ctx={0};ctx.pose=pose;ctx.flags=flags;ctx.count=count;return ctx;
}
static int display_profile_lighter(ItemDisplayProfileContext *ctx) {
    const unsigned child=ctx->pose[0].child;
    if(child>=ctx->count || ctx->pose[child].child>=ctx->count)return RECVX_ROOM_BAD_MODEL;
    ids_LighterOpen(ctx,ctx->pose[child].child);return ctx->failure;
}
/* Isolated decoded-geometry fixtures only. Production measures source vlist. */
static int display_measure(const RecvxItemDisplayResource *r, RecvxRoomObjectPose *pose,
    const uint32_t *flags, int normalize, RecvxRoomObjectWork *nodes,
    float extent[3], float *length) {
    const unsigned count=r->model.object_count;
    if(normalize) {
        memset(pose[0].position,0,sizeof(pose[0].position));
        if(pose[0].child>=count)return RECVX_ROOM_BAD_MODEL;
        memset(pose[pose[0].child].position,0,sizeof(pose[0].position));
    }
    memset(nodes,0,count*sizeof(*nodes));memset(extent,0,3*sizeof(*extent));
    if(recvx_room_calc_tree(pose,count,nodes,NULL,NULL,0))return RECVX_ROOM_BAD_MODEL;
    for(unsigned node=0;node<count;++node){
        if(flags[node]&8u)continue;
        const RecvxRoomGeometry *g=&r->geometry[node];
        if(g->vertex_count>RECVX_ROOM_GEOMETRY_MAX_VERTICES)return RECVX_ROOM_BAD_MODEL;
        for(unsigned v=0;v<g->vertex_count;++v){
            const RecvxRoomGeometryVertex *p=&g->vertices[v];const float *m=nodes[node].matrix;
            for(unsigned axis=0;axis<3;++axis){
                const float value=fabsf(p->x*m[axis]+p->y*m[4+axis]+p->z*m[8+axis]+m[12+axis]);
                if(!isfinite(value))return RECVX_ROOM_BAD_MODEL;
                if(value>extent[axis])extent[axis]=value;
            }
        }
    }
    *length=sqrtf(extent[0]*extent[0]+extent[1]*extent[1]+extent[2]*extent[2]);
    return !isfinite(*length) || *length<=0 ? RECVX_ROOM_BAD_MODEL : RECVX_ROOM_OK;
}
static float display_scale(unsigned resource_id,float length) {
    const int large=resource_id==1u || resource_id==2u || resource_id==3u ||
        resource_id==4u || resource_id==6u || resource_id==10u || resource_id==11u || resource_id==103u;
    return resource_id==139u ? 0.58f : (large?1.84f:1.52f)/length;
}
typedef struct ItemDisplayPoint {float x,y,z;} ItemDisplayPoint;
typedef struct ItemDisplayHeader {size_t data;uint8_t type;uint16_t count;} ItemDisplayHeader;
typedef struct ItemDisplayMeasure {
    RecvxItemDisplayResource *resource;
    RecvxRoomObjectPose *pose;
    const uint32_t *flags;
    float matrix[16],stack[256][16];
    uint8_t visited[256];
    unsigned depth,visits,resource_id;
    size_t stream_start,stream_end;
    ItemDisplayPoint extent;
    int failure;
} ItemDisplayMeasure;
static uint16_t display_measure_u16(const unsigned char *p) {
    return (uint16_t)((unsigned)p[0]|(unsigned)p[1]<<8);
}
static void display_measure_identity(ItemDisplayMeasure *ctx) {
    memset(ctx->matrix,0,sizeof(ctx->matrix));
    ctx->matrix[0]=ctx->matrix[5]=ctx->matrix[10]=ctx->matrix[15]=1;
}
static int display_measure_enter(ItemDisplayMeasure *ctx,unsigned node) {
    if(node>=ctx->resource->model.object_count || ctx->depth>=256u || ctx->visited[node]) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    ctx->visited[node]=1;++ctx->visits;
    memcpy(ctx->stack[ctx->depth++],ctx->matrix,sizeof(ctx->matrix));return 1;
}
static void display_measure_translate(ItemDisplayMeasure *ctx,const float p[3]) {
    for(unsigned a=0;a<3u;++a)ctx->matrix[12+a]+=
        p[0]*ctx->matrix[a]+p[1]*ctx->matrix[4+a]+p[2]*ctx->matrix[8+a];
}
static void display_measure_rotate_xyz(ItemDisplayMeasure *ctx,const int angles[3]) {
    /* PS2 njRotateXYZ delegates Z, Y, X; its name is not call order. */
    display_rotate(ctx->matrix,0,1,angles[2]);display_rotate(ctx->matrix,2,0,angles[1]);
    display_rotate(ctx->matrix,1,2,angles[0]);
    for(unsigned i=0;i<16u;++i)if(!isfinite(ctx->matrix[i]))ctx->failure=RECVX_ROOM_BAD_MODEL;
}
static void display_measure_leave(ItemDisplayMeasure *ctx) {
    memcpy(ctx->matrix,ctx->stack[--ctx->depth],sizeof(ctx->matrix));
}
static int display_measure_has_model(ItemDisplayMeasure *ctx,unsigned node) {
    RecvxMldObjectView object;
    if(recvx_effect_mld_object(&ctx->resource->model,node,&object)) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    return object.model_offset!=UINT32_MAX;
}
static int display_measure_header(ItemDisplayMeasure *ctx,unsigned node,ItemDisplayHeader *header) {
    const RecvxMldBlockView *block=&ctx->resource->model;
    RecvxMldObjectView object;RecvxCnkModelView model;RecvxCnkChunkView chunk;size_t next;
    if(ctx->failure || recvx_effect_mld_object(block,node,&object) ||
        recvx_effect_mld_model(block,&object,&model) || !model.relative_data ||
        model.vlist_offset==UINT32_MAX || block->size<16u || model.vlist_offset>block->size-16u) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    const size_t offset=16u+(size_t)model.vlist_offset;
    if(block->size-offset<8u || recvx_effect_walk_cnk(block->data,block->size,offset,&chunk,&next) ||
        chunk.terminator) {
        ctx->failure=RECVX_ROOM_BAD_CHUNK;return 0;
    }
    const uint16_t count=display_measure_u16(block->data+offset+6u);
    const size_t prefix=chunk.opcode==0x33u?64u:8u,stride=chunk.opcode==0x33u?32u:24u;
    if(chunk.step_bytes<prefix || count>(chunk.step_bytes-prefix)/stride) {
        ctx->failure=RECVX_ROOM_TRUNCATED;return 0;
    }
    header->data=offset;header->type=chunk.opcode;header->count=count;
    ctx->stream_start=offset+prefix;ctx->stream_end=next;return 1;
}
static int display_measure_point(ItemDisplayMeasure *ctx,size_t offset,size_t bytes,ItemDisplayPoint *point) {
    if(ctx->failure || offset<ctx->stream_start || offset>ctx->stream_end || bytes>ctx->stream_end-offset) {
        if(!ctx->failure)ctx->failure=RECVX_ROOM_TRUNCATED;
        return 0;
    }
    float position[3];memcpy(position,ctx->resource->model.data+offset,sizeof(position));
    /* njCalcPoint4's VU code uses vf0.w (1), not source position.w. */
    point->x=position[0]*ctx->matrix[0]+position[1]*ctx->matrix[4]+position[2]*ctx->matrix[8]+ctx->matrix[12];
    point->y=position[0]*ctx->matrix[1]+position[1]*ctx->matrix[5]+position[2]*ctx->matrix[9]+ctx->matrix[13];
    point->z=position[0]*ctx->matrix[2]+position[1]*ctx->matrix[6]+position[2]*ctx->matrix[10]+ctx->matrix[14];
    if(!isfinite(point->x) || !isfinite(point->y) || !isfinite(point->z)) {
        ctx->failure=RECVX_ROOM_BAD_MODEL;return 0;
    }
    return 1;
}
#include "item_model_scale.inc"
/* Both production and real-resource audit callers use this source traversal.
 * The production pose is authoritative; tools explicitly pass a staging pose. */
static int display_measure_source(RecvxItemDisplayResource *r,RecvxRoomObjectPose *pose,
    const uint32_t *flags,unsigned resource_id,unsigned normalize,float extent[3],float *scale) {
    if(!r->model.data || r->model.size<16u)return RECVX_ROOM_REQUIRED;
    ItemDisplayMeasure ctx={0};ctx.resource=r;ctx.pose=pose;ctx.flags=flags;ctx.resource_id=resource_id;
    const float measured=ids_ModelScaleSet(&ctx,normalize!=0u);
    extent[0]=ctx.extent.x;extent[1]=ctx.extent.y;extent[2]=ctx.extent.z;
    if(ctx.failure)return ctx.failure;
    if(ctx.visits!=r->model.object_count || ctx.depth || !isfinite(measured) || measured<=0)
        return RECVX_ROOM_BAD_MODEL;
    *scale=measured;return RECVX_ROOM_OK;
}
int recvx_item_display_realize(RecvxItemDisplayResource *r) {
    return !r || !r->pose || !r->work || !r->geometry || !r->model.object_count ||
        r->model.object_count>256u ? RECVX_ROOM_BAD_MODEL : RECVX_ROOM_OK;
}
int recvx_item_display_camera_init(RecvxItemDisplayResource *r) {
    if(!r)return RECVX_ROOM_BAD_ARGUMENT;
    ids_CameraInit(&r->camera);
    return RECVX_ROOM_OK;
}
int recvx_item_display_camera_set(RecvxItemDisplayResource *r) {
    if(!r)return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned axis=0;axis<3u;++axis)
        if(!isfinite(r->camera.pos_0[axis]) || !isfinite(r->camera.pos_1[axis]))return RECVX_ROOM_BAD_MODEL;
    if(!isfinite(r->camera.dis))return RECVX_ROOM_BAD_MODEL;
    ids_CameraSet(&r->camera);
    for(unsigned i=0;i<16u;++i)if(!isfinite(r->camera.cmat1[i]))return RECVX_ROOM_BAD_MODEL;
    return RECVX_ROOM_OK;
}
int recvx_item_display_clear_flags(RecvxItemDisplayResource *r) {
    if(recvx_item_display_realize(r))return RECVX_ROOM_BAD_MODEL;
    ItemDisplayProfileContext ctx=display_profile_context(r->pose,r->eval_flags,r->model.object_count);
    ids_FlagErase(&ctx,0);return ctx.failure;
}
int recvx_item_display_hide(RecvxItemDisplayResource *r,unsigned hide) {
    if(recvx_item_display_realize(r) || hide>=41u)return RECVX_ROOM_BAD_MODEL;
    ItemDisplayProfileContext ctx=display_profile_context(r->pose,r->eval_flags,r->model.object_count);
    ids_MdlEvalflagsSet(&ctx,(unsigned short)hide);return ctx.failure;
}
int recvx_item_display_lighter_open(RecvxItemDisplayResource *r) {
    if(recvx_item_display_realize(r))return RECVX_ROOM_BAD_MODEL;
    ItemDisplayProfileContext ctx=display_profile_context(r->pose,r->eval_flags,r->model.object_count);
    return display_profile_lighter(&ctx);
}
int recvx_item_display_file_pose(RecvxItemDisplayResource *r) {
    if(recvx_item_display_realize(r))return RECVX_ROOM_BAD_MODEL;
    ItemDisplayProfileContext ctx=display_profile_context(r->pose,r->eval_flags,r->model.object_count);
    ids_FileSyu(&ctx,r->pose[0].child);return ctx.failure;
}
int recvx_item_display_scale_set(RecvxItemDisplayResource *r,unsigned normalize) {
    if(recvx_item_display_realize(r))return RECVX_ROOM_BAD_MODEL;
    float scale=0;
    int result=display_measure_source(r,r->pose,r->eval_flags,r->display_resource_id,normalize,r->display_extent,&scale);
    if(result)return result;
    /* DrawSubItem overrides the book's draw scale, independently of testf. */
    r->display_scale=r->display_resource_id==139u?0.58f:scale;return RECVX_ROOM_OK;
}
int recvx_item_display_prepare_pickup(RecvxItemDisplayResource *r,uint16_t item_id) {
    uint16_t resource_id=0;
    int result=recvx_item_display_resource_id(item_id,&resource_id);
    if(result)return result;
    const unsigned count=r?r->model.object_count:0;
    if(!r || !count || count>256u || !r->pose || !r->work || !r->geometry)
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxItemDisplayProfile *profile=&recvx_source_dsptbl[item_id];
    const uint8_t *control=recvx_source_itemflg[profile->hide];
    if(control[2]>=10u)return RECVX_ROOM_BAD_MODEL;
    RecvxRoomObjectPose pose[256];RecvxRoomObjectWork nodes[256]={0};float extent[3]={0};
    uint32_t flags[256]={0};
    memcpy(pose,r->pose,count*sizeof(*pose));
    memcpy(flags,r->eval_flags,count*sizeof(*flags));
    ItemDisplayProfileContext ctx=display_profile_context(pose,flags,count);
    ids_FlagErase(&ctx,0);if(ctx.failure)return ctx.failure;
    memset(ctx.visited,0,sizeof(ctx.visited));
    if(profile->hide)ids_MdlEvalflagsSet(&ctx,profile->hide);
    if(ctx.failure)return ctx.failure;
    if(item_id==55u) {
        result=display_profile_lighter(&ctx);if(result)return result;
    }
    if(resource_id==139u) {
        ids_FileSyu(&ctx,pose[0].child);if(ctx.failure)return ctx.failure;
    }
    if(control[3]) {
        memset(pose[0].position,0,sizeof(pose[0].position));
        if(pose[0].child>=count)return RECVX_ROOM_BAD_MODEL;
        memset(pose[pose[0].child].position,0,sizeof(pose[0].position));
    }
    float scale=0;
    if(r->model.data) {
        result=display_measure_source(r,pose,flags,resource_id,0,extent,&scale);
        if(!result)result=recvx_room_calc_tree(pose,count,nodes,NULL,NULL,0);
        if(resource_id==139u)scale=0.58f;
    } else {
        /* Synthetic decoded-geometry fixtures have no raw source vlist. */
        float length=0;
        result=display_measure(r,pose,flags,0,nodes,extent,&length);
        if(!result)scale=display_scale(resource_id,length);
    }
    if(result)return result;
    float rotation[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    /* DrawSubItem subcsr0; rotation uses item id, scale uses resource id. */
    const float ax=(float)profile->ax,ay=(float)profile->ay,az=(float)profile->az;
    display_rotate(rotation,1,2,(int)(182.04445f*-ax));
    display_rotate(rotation,2,0,(int)(182.04445f*-ay));
    display_rotate(rotation,0,1,(int)(182.04445f*-az));
    for(unsigned row=0;row<3;++row)for(unsigned col=row+1;col<3;++col){
        const float saved=rotation[row*4+col];rotation[row*4+col]=rotation[col*4+row];rotation[col*4+row]=saved;
    }
    memcpy(r->eval_flags,flags,count*sizeof(*flags));memcpy(r->work,nodes,count*sizeof(*nodes));
    memcpy(r->pose,pose,count*sizeof(*pose));
    memcpy(r->display_extent,extent,sizeof(extent));
    r->display_scale=scale;
    r->display_resource_id=resource_id;
    ids_CameraInit(&r->camera);
    ids_CameraSet(&r->camera);
    memset(r->display_angles,0,sizeof(r->display_angles));
    memcpy(r->display_position,recvx_source_hoseipos[control[2]],sizeof(r->display_position));
    memcpy(r->camera.rotmat,rotation,sizeof(rotation));
    return RECVX_ROOM_OK;
}
int recvx_item_display_prepare_herb(RecvxItemDisplayResource *r) {
    return recvx_item_display_prepare_pickup(r,21u);
}
int recvx_item_display_rotate(RecvxItemDisplayResource *r,int ax,int ay) {
    if(!r || ax < -546 || ax > 546 || ay < -546 || ay > 546)
        return RECVX_ROOM_BAD_ARGUMENT;
    float matrix[16];
    memcpy(matrix,r->camera.rotmat,sizeof(matrix));
    for(unsigned i=0;i<16;++i)if(!isfinite(matrix[i]))return RECVX_ROOM_BAD_MODEL;
    for(unsigned row=0;row<3;++row)for(unsigned col=row+1;col<3;++col){
        float saved=matrix[row*4+col];matrix[row*4+col]=matrix[col*4+row];matrix[col*4+row]=saved;
    }
    display_rotate(matrix,1,2,ax);
    display_rotate(matrix,2,0,ay);
    for(unsigned row=0;row<3;++row)for(unsigned col=row+1;col<3;++col){
        float saved=matrix[row*4+col];matrix[row*4+col]=matrix[col*4+row];matrix[col*4+row]=saved;
    }
    for(unsigned i=0;i<16;++i)if(!isfinite(matrix[i]))return RECVX_ROOM_BAD_MODEL;
    memcpy(r->camera.rotmat,matrix,sizeof(matrix));
    return RECVX_ROOM_OK;
}
int recvx_item_display_check_angles(const RecvxItemDisplayResource *r, int angles[3]) {
    if (!r || !angles || !r->model.object_count)return RECVX_ROOM_BAD_ARGUMENT;
    if(!r->draw_view.ready)return RECVX_ROOM_REQUIRED;
    /* ItemModelCheck consumes si->mw.ang from the preceding DrawSubItem. */
    memcpy(angles,r->inspection_angles,sizeof(r->inspection_angles));
    return RECVX_ROOM_OK;
}
int recvx_item_display_reprofile(RecvxItemDisplayResource *r,uint16_t item_id) {
    if(!r || !r->pose || !r->work || !r->geometry || !r->model.object_count ||
        r->model.object_count>256u || item_id>=156u)return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned hide=recvx_source_dsptbl[item_id].hide;
    if(hide>=41u)return RECVX_ROOM_BAD_MODEL;
    if(hide) {
        int result=recvx_item_display_hide(r,hide);if(result)return result;
        result=recvx_item_display_scale_set(r,recvx_source_itemflg[hide][3]);
        if(result)return result;
    }
    return RECVX_ROOM_OK;
}
static uint32_t word(const unsigned char *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
void recvx_item_display_resource_destroy(RecvxItemDisplayResource *r) {
    if(!r)return;
    recvx_model_textures_destroy(r->textures,r->texture_count);
    free(r->geometry);free(r->pose);
    if(!r->arena_backed){free(r->work);free(r->data);}
    free(r);
}
static int display_resource_create(const unsigned char *data,size_t size,unsigned arena_backed,
    RecvxItemDisplayResource **output,char *error,size_t error_size) {
    if(error && error_size)*error=0;
    if(!data || !output || *output || size<8 || size>16u*1024u*1024u)return RECVX_ROOM_BAD_ARGUMENT;
    const uint32_t model_bytes=word(data);
    if(!model_bytes || model_bytes>size-8u)return RECVX_ROOM_TRUNCATED;
    size_t offset=4u+model_bytes;
    uint32_t texture_bytes=word(data+offset);offset+=4;
    if(texture_bytes&0x80000000u){texture_bytes&=0x7fffffffu;offset=(offset+31u)&~(size_t)31u;}
    if(offset>size || texture_bytes>size-offset)return RECVX_ROOM_TRUNCATED;
    RecvxItemDisplayResource *r=calloc(1,sizeof(*r));if(!r)return RECVX_ROOM_REQUIRED;
    r->arena_backed=arena_backed;
    if(arena_backed)r->data=(unsigned char*)data;
    else {
        r->data=malloc(size);if(!r->data){free(r);return RECVX_ROOM_REQUIRED;}
        memcpy(r->data,data,size);
    }
    r->size=size;r->texture_offset=(uint32_t)offset;r->texture_bytes=texture_bytes;
    int result=RECVX_ROOM_BAD_MODEL;
    if(recvx_effect_parse_mld(r->data+4,model_bytes,&r->model) ||
        !r->model.object_count || r->model.object_count>256)goto failed;
    const uint32_t count=r->model.object_count;
    r->pose=calloc(count,sizeof(*r->pose));
    if(!arena_backed)r->work=calloc(count,sizeof(*r->work));
    r->geometry=calloc(count,sizeof(*r->geometry));
    if(!r->pose || (!arena_backed && !r->work) || !r->geometry){result=RECVX_ROOM_REQUIRED;goto failed;}
    result=recvx_room_model_pose(&r->model,r->pose,count,error,error_size);if(result)goto failed;
    RecvxRoomResourceView view={0};view.data=r->data;view.size=size;view.model=r->model;
    for(unsigned i=0;i<count;++i){
        RecvxMldObjectView object;
        if(recvx_effect_mld_object(&r->model,i,&object)){result=RECVX_ROOM_BAD_MODEL;goto failed;}
        r->eval_flags[i]=object.eval_flags;
        if(object.model_offset==UINT32_MAX)continue;
        result=recvx_room_decode_geometry(&view,i,&r->geometry[i],error,error_size);if(result)goto failed;
    }
    result=recvx_model_textures_create(&r->model,r->data,size,r->texture_offset,r->texture_bytes,
        &r->textures,&r->texture_count,error,error_size);if(result)goto failed;
    *output=r;return RECVX_ROOM_OK;
failed:
    if(error && error_size && !*error)snprintf(error,error_size,"item display resource malformed or unavailable");
    recvx_item_display_resource_destroy(r);return result;
}

int recvx_item_display_resource_create(const unsigned char *data,size_t size,
    RecvxItemDisplayResource **output,char *error,size_t error_size) {
    return display_resource_create(data,size,0,output,error,error_size);
}
int recvx_item_display_resource_borrow(unsigned char *data,size_t size,
    RecvxItemDisplayResource **output,char *error,size_t error_size) {
    return display_resource_create(data,size,1,output,error,error_size);
}
