// Submit before the model snapshot closes, using the normal material leases.
bool submit_remains(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    std::vector<recvx::RoomVertex> &points,int slot,bool neutral=false,
    const recvx::RoomLighting *lighting=nullptr)
{
    if(points.empty())return true;
    const auto *view_context=recvx_monitor_model_draw_view_context();
    if(!view_context || points.size()%3u)return false;
    char error[192]{};
    static auto finish_mesh=std::make_unique<RecvxRoomGeometry>();
    auto &mesh=*finish_mesh;
    mesh.batch_count=1;
    mesh.batches[0].material_blend=0x25;
    mesh.batches[0].strip_flags=0x10;
    mesh.batches[0].primitive_opcode=static_cast<uint8_t>(slot<0?0x40:0x41);
    RecvxNativeCnkMaterial finish_material{};
    if(slot<0 && !neutral && !recvx_monitor_blood_pool_color(finish_material.color))return false;
    finish_material.texture_slot=slot;
    finish_material.fog=&fog;
    finish_material.lighting=lighting;
    finish_material.camera_light=lighting && (renderer.source_target_active() || view_context->full_heat_scope);
    finish_material.lighting_stage=view_context->stage;
    for(auto &v:points) {
        const auto *m=camera.view_projection;
        if(recvx_room_fog_sample(fog_state,v.x*m[3]+v.y*m[7]+v.z*m[11]+m[15],
                fog.enabled,&v.fog,error,sizeof(error)))return false;
    }
    for(size_t first=0;first<points.size();) {
        const auto count=static_cast<uint32_t>(std::min<size_t>(points.size()-first,
            RECVX_ROOM_GEOMETRY_MAX_INDICES));
        mesh.index_count=mesh.batches[0].index_count=count;
        mesh.strip_record_count=mesh.strip_count=count/3u;
        mesh.strip_corner_count=count;
        for(unsigned i=0;i<mesh.strip_record_count;++i)mesh.strips[i]={3u*i,3u,3,0u};
        if(!recvx_native_cnk_packet_present(renderer,mesh,0u,points.data()+first,count,
                camera,*view_context,finish_material,nullptr,nullptr))return false;
        first+=count;
    }
    return true;
}

// Build the cap from the actual contour. Length weighting avoids drifting
// towards dense facial topology as the neck bends. The SR01 soft-tissue
// region occupies the right half of the atlas. Spine retains its own UVs.
bool neck_present(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    const std::vector<RecvxHeadCutSegment> &seam,StevePoint normal,StevePoint lateral,
    StevePoint cut,const PlayerHeadDraw *head,const RecvxActorHeadGoreView *enemy=nullptr,
    int leg=-1,float ground=0.0f)
{
    StevePoint center{};
    float perimeter=0;
    for(const auto &edge:seam) {
        const auto p=steve_point(edge.a),q=steve_point(edge.b);
        const float length=std::sqrt(steve_dot(p-q,p-q));
        center=center+(p+q)*(0.5f*length);
        perimeter+=length;
    }
    const bool has_edges=perimeter>0.001f;
    center=has_edges?center*(1.0f/perimeter):cut;
    SteveDraw spray{};
    const bool acid=enemy && enemy->acid;
    if(enemy && (leg>=0 || acid || enemy->body==2u) && enemy->age<(acid?9u:38u)) {
        spray.waist=center; spray.up=normal;
        spray.root.y=leg>=0?ground:center.y-1.2f;
        spray.spray(1,enemy->age,acid?1u:14u);
        // Acid leaves a few fine spatters. Keep both faces of each droplet.
        if(acid && spray.red.size()>36u)spray.red.resize(36u);
    }
    if(head && head->flight.age<42u) {
        // Original leaps already own their sustained 259 trail. Ordinary
        // claw hits have only the initial 297 burst, so add a longer jet.
        spray.waist=center;
        spray.up=normal;
        spray.root.y=head->flight.floor_y;
        spray.spray(1,head->flight.age,head->flight.hold?4u:17u);
    }

    const auto reference=std::abs(normal.y)<0.9f?StevePoint{0,1,0}:StevePoint{1,0,0};
    const auto side=steve_unit(lateral-normal*steve_dot(lateral,normal),
        steve_unit(steve_cross(reference,normal),{1,0,0}));
    const auto depth=steve_cross(normal,side);
    float width=0.001f,height=0.001f;
    for(const auto &edge:seam)for(const auto *v:{&edge.a,&edge.b}) {
        const auto p=steve_point(*v)-center;
        width=std::max(width,std::abs(steve_dot(p,side)));
        height=std::max(height,std::abs(steve_dot(p,depth)));
    }
    // Some models have independent neck and head meshes. Only a confirmed
    // detached surface may reach this fallback, never a hidden actor.
    if(!has_edges)width=height=leg>=0?0.74f:0.40f;
    const float radius=std::min(width,height);
    const auto &pack=remains_pack();
    const bool textured=!pack.atlas.empty();
    if(textured && !bind_remains(renderer,pack))return false;
    std::vector<recvx::RoomVertex> details;
    std::vector<recvx::RoomVertex> pale;
    auto &surface=acid?pale:(textured?details:spray.red);
    const auto cap=[&](bool detached) {
        const auto outward=normal*(detached?-1.0f:1.0f);
        const auto emit=[&](StevePoint p,StevePoint n,float u,float v,float shade) {
            recvx::RoomVertex vertex{};
            steve_set(vertex,p);
            vertex.nx=n.x;vertex.ny=n.y;vertex.nz=n.z;
            vertex.u=u;vertex.v=v;
            vertex.tint[0]=shade;vertex.tint[1]=shade*0.84f;vertex.tint[2]=shade*0.78f;
            if(acid) {
                const float yolk=0.5f+0.5f*std::sin(37.0f*u+std::sin(25.0f*v)*3.0f);
                const float tissue=shade*(0.34f+0.09f*yolk);
                vertex.tint[0]=tissue;
                vertex.tint[1]=tissue*(0.91f-0.22f*yolk);
                vertex.tint[2]=tissue*(0.68f-0.52f*yolk);
            }
            surface.push_back(detached?detached_head_vertex(vertex,*head):vertex);
        };
        const auto flesh=[&](StevePoint p,float shade) {
            const auto d=p-center;
            emit(p,outward,0.71f+0.18f*steve_dot(d,side)/width,
                 0.51f+0.40f*steve_dot(d,depth)/height,shade);
        };
        const auto slice=[&](StevePoint a,StevePoint b) {
            flesh(center-outward*(0.12f*radius),0.66f);
            flesh(a,1.0f);
            flesh(b,1.0f);
        };
        if(has_edges) {
            for(const auto &edge:seam)slice(steve_point(edge.a),steve_point(edge.b));
        } else {
            const auto ring=[&](unsigned i) {
                const float angle=static_cast<float>(i%16u)*0.39269908f;
                return center+(side*std::cos(angle)+depth*std::sin(angle))*radius;
            };
            for(unsigned i=0;i<16u;++i)slice(ring(i),ring(i+1u));
        }
        if(!textured)return;
        if(leg>=0) {
            const auto &bones=leg_bones().parts[static_cast<unsigned>(leg)];
            for(size_t i=0;i<bones.size();i+=3u) {
                StevePoint p[3]{};
                for(unsigned j=0;j<3u;++j) {
                    const auto &v=bones[i+j];
                    p[j]=center+(side*(v.x*0.37f)+depth*(v.z*0.49f)+
                        outward*(v.y*1.24f-0.55f))*radius;
                }
                const auto n=steve_unit(steve_cross(p[1]-p[0],p[2]-p[0]),outward);
                const float shade=0.65f+0.34f*std::abs(steve_dot(n,{0.36f,0.84f,-0.40f}));
                for(unsigned j=0;j<3u;++j)emit(p[j],n,bones[i+j].u,bones[i+j].v,shade);
            }
            return;
        }
        const auto &spine=pack.parts[SteveRemains::Spine];
        for(size_t i=0;i<spine.size();i+=3u) {
            // Keep a short cervical section and bury its lower end in the cap.
            if(std::min({spine[i].y,spine[i+1].y,spine[i+2].y})>0.26f)continue;
            StevePoint p[3]{};
            for(unsigned j=0;j<3u;++j) {
                const auto &v=spine[i+j];
                const float length=detached?0.21f:0.46f;
                p[j]=center+(side*((v.x+0.34f)*0.34f)+depth*(v.z*0.27f)+
                    outward*(length-3.1f*v.y))*radius;
            }
            const auto n=steve_unit(steve_cross(p[1]-p[0],p[2]-p[0]),outward);
            const float shade=0.62f+0.36f*std::abs(steve_dot(n,{0.36f,0.84f,-0.40f}));
            for(unsigned j=0;j<3u;++j)emit(p[j],n,spine[i+j].u,spine[i+j].v,shade);
        }
    };
    cap(false);
    if(head)cap(true);
    return submit_remains(renderer,camera,fog,fog_state,spray.red,-1) &&
        submit_remains(renderer,camera,fog,fog_state,pale,-1,true) &&
        submit_remains(renderer,camera,fog,fog_state,details,
            static_cast<int>(recvx::QuadRenderer::steve_remains_texture_slot));
}
