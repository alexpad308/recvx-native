// Included by room_object_present.cpp. Share the installed model's visibility,
// world transforms, CNK snapshot, texture lease, fog, light and shadow scope.
#include <memory>
namespace wardrobe {
static unsigned appearance_profile(RecvxPlayerAppearance choice)
{
    switch(choice) {
    case RECVX_PLAYER_APPEARANCE_CLAIRE:return 0;
    case RECVX_PLAYER_APPEARANCE_CHRIS:return 1;
    case RECVX_PLAYER_APPEARANCE_STEVE:return 2;
    default:return none; // racing suit, alternate actor or no active pack
    }
}

unsigned live_profile() { return appearance_profile(recvx_monitor_live_appearance()); }

unsigned actor_profile(unsigned id)
{
    if(const auto *npc=recvx::story_cast::Session::find(id))return appearance_profile(npc->choice);
    switch(id) {
    case 91u:return 0;
    case 42u:case 92u:return 1;
    case 43u:case 93u:return 2;
    default:return none;
    }
}

namespace {
struct Vertex {
    float position[3],normal[3],uv[2];
    uint8_t bone[4];
    float weight[4];
    uint8_t color[4];
};
struct Form {float position[3],normal[3];};
static_assert(sizeof(Vertex)==56 && sizeof(Form)==24);
struct Garment {
    float origins[22][3]{};
    std::vector<Vertex> vertices;
    std::vector<Form> display_pose;
    RecvxNativeCnkIndexedBatch mesh;
    std::vector<uint16_t> indices;
    const uint8_t *atlas=nullptr; // module-owned immutable RCDATA
    static constexpr unsigned width=1024,height=512,bytes=width*height*4;
    bool load(unsigned profile)
    {
        if(atlas)return true;
        HRSRC info=FindResourceW(nullptr,MAKEINTRESOURCEW(201u+profile),MAKEINTRESOURCEW(10));
        if(!info)return false;
        const size_t size=SizeofResource(nullptr,info);
        HGLOBAL resource=LoadResource(nullptr,info);
        const auto *data=resource?static_cast<const uint8_t *>(LockResource(resource)):nullptr;
        uint32_t header[6]{};
        if(!data || size<sizeof(header) || memcmp(data,"ICE2",4))return false;
        memcpy(header,data,sizeof(header));
        const unsigned n=header[2],count=header[3];
        if(header[1]!=profile || !n || n>RECVX_ROOM_GEOMETRY_MAX_VERTICES ||
            !count || count%3u || count>RECVX_ROOM_GEOMETRY_MAX_INDICES ||
            header[4]!=width || header[5]!=height)return false;
        const size_t forms=profile<=1u?n:0u;
        if(size!=sizeof(header)+sizeof(origins)+sizeof(Vertex)*n+sizeof(uint16_t)*count+
           sizeof(Form)*forms+bytes)return false;
        data+=sizeof(header);
        memcpy(origins,data,sizeof(origins));data+=sizeof(origins);
        for(const auto &joint:origins)for(float x:joint)if(!std::isfinite(x))return false;
        vertices.resize(n);
        memcpy(vertices.data(),data,sizeof(Vertex)*n);data+=sizeof(Vertex)*n;
        for(const Vertex &v:vertices) {
            float total=0;
            for(unsigned j=0;j<4;++j) {
                if(v.bone[j]>=14u || !std::isfinite(v.weight[j]) || v.weight[j]<0)return false;
                total+=v.weight[j];
            }
            if(std::abs(total-1.0f)>0.0001f)return false;
            for(float u:v.uv)if(!(u>=0 && u<=1))return false;
            for(float x:v.position)if(!std::isfinite(x))return false;
            for(float x:v.normal)if(!std::isfinite(x))return false;
        }
        indices.resize(count);
        memcpy(indices.data(),data,sizeof(uint16_t)*count);data+=sizeof(uint16_t)*count;
        if(!mesh.prepare(n,indices.data(),count))return false;
        if(forms) {
            display_pose.resize(forms);
            memcpy(display_pose.data(),data,forms*sizeof(Form));data+=forms*sizeof(Form);
            for(const auto &point:display_pose) {
                for(float x:point.position)if(!std::isfinite(x))return false;
                for(float x:point.normal)if(!std::isfinite(x))return false;
            }
        }
        atlas=data;
        return true;
    }
};

unsigned role_of(unsigned bone,unsigned disk_nodes)
{
    // On disk five facial nodes follow the head. MASK adds four extra
    // pivots at presentation only. Neither set belongs to the sleeves.
    if(disk_nodes==22u || bone<6u)return bone;
    return bone<11u?UINT32_MAX:bone-5u;
}
float smooth(float a,float b,float value)
{
    const float t=std::clamp((value-a)/(b-a),0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}
}

bool Layer::fit(unsigned role,const RecvxRoomObjectWork *pose,unsigned nodes,
    const RecvxRoomSkinView &source,const RecvxRoomSkinVertex *rest,
    const RecvxRoomSkinGroup &group,std::vector<recvx::RoomVertex> &vertices)
{
    if(!pose || !rest || !worn(role) || group.vertex_count!=vertices.size() ||
       group.first_vertex>source.vertex_count || group.vertex_count>source.vertex_count-group.first_vertex ||
       !((source.node_count==22u && nodes==22u) ||
         (source.node_count==27u && (nodes==27u || nodes==31u))))return false;
    profile=role;work=pose;count=nodes;skin=&source;bind=rest+group.first_vertex;
    // Recess just the front panel between the waist and collar. Match the
    // two rotation terms of npSkin, preserving the neck and open undershirt.
    for(unsigned i=0;i<group.vertex_count;++i) {
        const auto &v=bind[i];
        const unsigned bone=v.packed_weight>>24;
        if(bone>=source.node_count)return false;
        const unsigned b=role_of(bone,source.node_count);
        if(role==2u || (b!=2u && b!=3u && b!=6u && b!=10u))continue;
        const float z=v.position[2]+source.origins[bone][2];
        if(z>=0.0f)continue;
        const float y=v.position[1]+source.origins[bone][1];
        const float fade=1.0f-smooth(role?14.6f:13.5f,role?15.6f:14.7f,y);
        const float dz=-z*(role?0.37f:0.17f)*smooth(11.1f,11.8f,y)*fade;
        const unsigned parent=b>=6u?3u:b-1u;
        const auto *p=work[parent].matrix;
        const auto *m=work[b>=6u?b+count-22u:b].matrix;
        const float t=float(((v.packed_weight>>16)&255u)+1u)*0.1f;
        vertices[i].x+=dz*(p[8]+(m[8]-p[8])*t);
        vertices[i].y+=dz*(p[9]+(m[9]-p[9])*t);
        vertices[i].z+=dz*(p[10]+(m[10]-p[10])*t);
    }
    return true;
}

bool Layer::opaque(const RecvxRoomGeometry &mesh,unsigned batch,RecvxNativeCnkMaterial &material)
{
    if(profile==none || (mesh.batches[batch].strip_flags&8u))return false;
    indices=mesh.indices+mesh.batches[batch].first_index;
    material.filter_capture_opaque=true;
    return true;
}

bool Layer::covers(uint32_t offset) const
{
    constexpr float waist[]={11.27f,11.13f,10.9f},opening[]={0.65f,0.63f,0.75f};
    bool sleeve=false,lower=false,upper=true;
    float x=0,z=0;
    for(unsigned j=0;j<3;++j) {
        const auto &v=bind[indices[offset+j]];
        const unsigned bone=v.packed_weight>>24;
        const unsigned role=role_of(bone,skin->node_count);
        const float *origin=skin->origins[bone];
        sleeve|=role==7u || role==8u || role==11u || role==12u;
        lower|=role>=14u;
        upper&=role!=4u && role!=5u && role!=UINT32_MAX &&
            v.position[1]+origin[1]>waist[profile];
        x+=v.position[0]+origin[0];
        z+=v.position[2]+origin[2];
    }
    return (sleeve && !lower) || (upper && (std::abs(x)>3.0f*opening[profile] || z>0));
}

bool Layer::visible(void *context,uint32_t offset,const recvx::RoomVertex triangle[3],
    std::vector<recvx::RoomVertex> &output)
{
    if(static_cast<const Layer *>(context)->covers(offset))return true;
    output.insert(output.end(),triangle,triangle+3);
    return true;
}

static bool draw_layer(const Layer &layer,SteveMesh *cut,recvx::QuadRenderer &renderer,
    const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    const RecvxMonitorDrawViewContext &view)
{
    const auto profile=layer.profile;
    if(profile==none)return true;
    const auto *work=layer.work;
    const auto count=layer.count;
    static Garment cache[none];
    auto &g=cache[profile];
    const auto *runtime=recvx_monitor_room_runtime();
    if(!runtime || !g.load(profile)) {
        fprintf(stderr,"Native boundary failure: boundary=wardrobe.mesh profile=%u room=%u/%u generation=%llu\n",
            profile,view.stage,view.room,static_cast<unsigned long long>(view.generation));
        return false;
    }
    const unsigned slot=recvx::QuadRenderer::wardrobe_slot+profile;
    if(!renderer.texture_available(slot) &&
       !renderer.texture_slot(slot,g.width,g.height,g.atlas,g.bytes))return false;
    if(!work && g.display_pose.size()!=g.vertices.size())return false;
    static std::vector<recvx::RoomVertex> points;
    const auto skin_coat=[&](const RecvxRoomObjectWork *pose,std::vector<recvx::RoomVertex> &posed) {
        posed.resize(g.vertices.size());
        const float *projection=camera.view_projection;
        for(size_t i=0;i<posed.size();++i) {
            const Vertex &v=g.vertices[i];
            auto &out=posed[i];
            if(pose) {
                float p[3]{},n[3]{};
                for(unsigned k=0;k<4;++k) {
                    const float w=v.weight[k];
                    if(!w)continue;
                    const unsigned b=v.bone[k];
                    const float *m=pose[b<6u?b:b+count-22u].matrix;
                    const float *o=g.origins[b];
                    const float x=v.position[0]-o[0],y=v.position[1]-o[1],z=v.position[2]-o[2];
                    for(unsigned a=0;a<3;++a) {
                        p[a]+=w*(m[a]*x+m[a+4]*y+m[a+8]*z+m[a+12]);
                        n[a]+=w*(m[a]*v.normal[0]+m[a+4]*v.normal[1]+m[a+8]*v.normal[2]);
                    }
                }
                const float len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
                if(!std::isfinite(len) || !std::isfinite(p[0]) || !std::isfinite(p[1]) ||
                   !std::isfinite(p[2]))return false;
                const float scale=len>1.e-6f?1.0f/len:1.0f;
                out={p[0],p[1],p[2],n[0]*scale,n[1]*scale,n[2]*scale};
            } else {
                const auto &point=g.display_pose[i];
                const auto &p=point.position;const auto &n=point.normal;
                out={p[0],p[1],p[2],n[0],n[1],n[2]};
            }
            out.u=v.uv[0];out.v=v.uv[1];
            for(unsigned c=0;c<4;++c)out.tint[c]=float(v.color[c])/255.0f;
            const float depth=out.x*projection[3]+out.y*projection[7]+out.z*projection[11]+projection[15];
            if(recvx_room_fog_sample(fog_state,depth,fog.enabled,&out.fog,nullptr,0))return false;
        }
        return true;
    };
    if(!skin_coat(work,points))return false;
    RecvxNativeCnkMaterial material{};
    material.texture_slot=static_cast<int>(slot);material.fog=&fog;
    recvx::RoomLighting light{};
    const bool auxiliary=renderer.source_target_active() || view.full_heat_scope;
    if(auxiliary) {
        if(!recvx_native_auxiliary_lighting(view.stage,camera,light))return false;
        material.camera_light=true;material.lighting_stage=view.stage;
    } else if(view.light.valid) {
        const auto &room=runtime->state;
        if(!recvx_native_material_lighting(view.light,room,0xffffffffu,
            work?room.ambient_character:room.ambient_room,work?0.5f:1.0f,light))return false;
    }
    if(auxiliary || view.light.valid)material.lighting=&light;
    if(!cut)return g.mesh.present(renderer,points,camera,view,material);
    if(!work || (cut->held && !skin_coat(cut->held,cut->frozen)))return false;
    cut->bind.resize(g.vertices.size());
    for(size_t i=0;i<g.vertices.size();++i) {
        const auto &v=g.vertices[i];
        unsigned joint=0;
        for(unsigned k=1;k<4u;++k)if(v.weight[k]>v.weight[joint])joint=k;
        cut->bind[i]=SteveDraw::bind_point(v.position[0]-g.origins[2][0],
            v.position[1]-g.origins[2][1],v.bone[joint]);
    }
    unsigned batches=0;
    return cut->present(renderer,points,g.indices.data(),static_cast<unsigned>(g.indices.size()),
                        false,camera,fog_state,view,material,batches);
}

bool Layer::draw(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    const RecvxMonitorDrawViewContext &view) const
{
    return draw_layer(*this,nullptr,renderer,camera,fog,fog_state,view);
}

bool display(unsigned object,recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view)
{
    if(object!=43u)return true;
    const unsigned location=room_point(view);
    if(location!=Island && location!=Antarctic)return true;
    Layer form;
    form.profile=location==Island?0u:1u;
    if(worn(form.profile))return true;
    return form.draw(renderer,camera,fog,fog_state,view);
}
} // namespace wardrobe
