/* Derived, CPU-only main MLD obstruction data. The draw traversal owns node
 * selection and transforms. Per-32-triangle bounds keep short boom queries
 * local even in rooms whose static mesh is a single large node. */
typedef struct ShoulderTriangle {
    float start[3],edge1[3],edge2[3];
} ShoulderTriangle;

typedef struct ShoulderBlock {
    float low[3],high[3];
    ShoulderTriangle faces[32];
} ShoulderBlock;

static struct {
    uint64_t generation;
    unsigned char *bytes;
    size_t size;
    unsigned count;
    struct { ShoulderBlock *blocks; unsigned triangles; } nodes[RECVX_ROOM_RUNTIME_MAX_MODELS];
} shoulder_mesh;

static void shoulder_mesh_release(void)
{
    for (unsigned n=0;n<shoulder_mesh.count;++n) free(shoulder_mesh.nodes[n].blocks);
    free(shoulder_mesh.bytes);
    memset(&shoulder_mesh,0,sizeof(shoulder_mesh));
}

static int shoulder_mesh_node(const RecvxRoomGeometry *part,const float world[16])
{
    if (part->vertex_count>RECVX_ROOM_GEOMETRY_MAX_VERTICES ||
        part->index_count>RECVX_ROOM_GEOMETRY_MAX_INDICES || part->index_count%3u ||
        shoulder_mesh.count>=RECVX_ROOM_RUNTIME_MAX_MODELS) return -1;
    const unsigned triangles=part->index_count/3u;
    if (!triangles) return 0;
    ShoulderBlock *blocks=malloc(((triangles+31u)/32u)*sizeof(*blocks));
    if (!blocks) return -1;
    const unsigned index=shoulder_mesh.count++;
    shoulder_mesh.nodes[index].blocks=blocks;
    shoulder_mesh.nodes[index].triangles=triangles;
    for (unsigned t=0;t<triangles;++t) {
        ShoulderBlock *block=&blocks[t/32u];
        ShoulderTriangle *face=&block->faces[t%32u];
        for (unsigned c=0;c<3;++c) {
            const unsigned id=part->indices[3u*t+c];
            if (id>=part->vertex_count) return -1;
            const RecvxRoomGeometryVertex *vertex=&part->vertices[id];
            for (unsigned k=0;k<3;++k) {
                const float p=vertex->x*world[k]+vertex->y*world[k+4u]+
                    vertex->z*world[k+8u]+world[k+12u];
                if (!isfinite(p)) return -1;
                if (!(t%32u) && !c) block->low[k]=block->high[k]=p;
                else {
                    if (p<block->low[k]) block->low[k]=p;
                    if (p>block->high[k]) block->high[k]=p;
                }
                if (!c) face->start[k]=p;
                else if (c==1u) face->edge1[k]=p-face->start[k];
                else face->edge2[k]=p-face->start[k];
            }
        }
    }
    return 0;
}

static int shoulder_mesh_prepare(char *error,size_t error_size)
{
    if (!(sys->pt_flg&0x20u)) return 0;
    const RecvxMldBlockView *model=&room_view.model;
    if (!room_resource_generation || !model->data || !model->size ||
        model->data!=room_main_model || room_runtime.resource!=&room_view) return -1;
    if (shoulder_mesh.generation==room_resource_generation &&
        shoulder_mesh.size==model->size && !memcmp(shoulder_mesh.bytes,model->data,model->size))
        return 0;
    shoulder_mesh_release();
    RecvxRoomDrawList list;
    RecvxRoomCameraView visible={0};
    visible.valid=1; /* same zeroed hidden_objects as the shoulder draw view */
    if (recvx_room_build_draw_list(&room_view,&visible,&list,error,error_size)) return -1;
    RecvxRoomGeometry *scratch=NULL;
    int failed=0;
    for (unsigned n=0;n<list.count;++n) {
        const RecvxRoomDrawObject *draw=&list.objects[n];
        const RecvxRoomGeometry *part=&room_geometry;
        if (draw->object_index) {
            if (!scratch) scratch=malloc(sizeof(*scratch));
            if (!scratch || recvx_room_decode_geometry(&room_view,draw->object_index,
                    scratch,error,error_size)) { failed=1;break; }
            part=scratch;
        }
        if (shoulder_mesh_node(part,draw->world)) { failed=1;break; }
    }
    free(scratch);
    if (!failed) shoulder_mesh.bytes=malloc(model->size);
    if (!shoulder_mesh.bytes) {
        shoulder_mesh_release();
        return -1;
    }
    memcpy(shoulder_mesh.bytes,model->data,model->size);
    shoulder_mesh.size=model->size;
    shoulder_mesh.generation=room_resource_generation;
    return 0;
}

static float shoulder_mesh_hit(const float from[3],const float delta[3],float nearest)
{
    if (!(sys->pt_flg&0x20u)) return nearest;
    const float end[3]={from[0]+delta[0],from[1]+delta[1],from[2]+delta[2]};
    for (unsigned n=0;n<shoulder_mesh.count;++n) {
        const unsigned count=shoulder_mesh.nodes[n].triangles;
        for (unsigned first=0;first<count;first+=32u) {
            const ShoulderBlock *block=&shoulder_mesh.nodes[n].blocks[first/32u];
            unsigned axis=0;
            for (;axis<3;++axis)
                if ((from[axis]<block->low[axis] && end[axis]<block->low[axis]) ||
                    (from[axis]>block->high[axis] && end[axis]>block->high[axis])) break;
            if (axis<3u) continue;
            for (unsigned i=0;i<32u && first+i<count;++i) {
                const ShoulderTriangle *face=&block->faces[i];
                const float *u=face->edge1,*v=face->edge2;
                const float px=delta[1]*v[2]-delta[2]*v[1];
                const float py=delta[2]*v[0]-delta[0]*v[2];
                const float pz=delta[0]*v[1]-delta[1]*v[0];
                const float det=px*u[0]+py*u[1]+pz*u[2];
                if (fabsf(det)<0.000001f) continue;
                const float x=from[0]-face->start[0],y=from[1]-face->start[1],z=from[2]-face->start[2];
                const float a=(px*x+py*y+pz*z)/det;
                if (a<0.0f || a>1.0f) continue;
                const float qx=y*u[2]-z*u[1],qy=z*u[0]-x*u[2],qz=x*u[1]-y*u[0];
                const float b=(qx*delta[0]+qy*delta[1]+qz*delta[2])/det;
                if (b<0.0f || a+b>1.0f) continue;
                const float t=(qx*v[0]+qy*v[1]+qz*v[2])/det;
                if (t>=0.0f && t<nearest) nearest=t;
            }
        }
    }
    return nearest;
}
