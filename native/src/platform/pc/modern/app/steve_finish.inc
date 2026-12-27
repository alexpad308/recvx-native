// Per-draw geometry only. Simulation, contact probability and input live in
// the actor graph. Replaying a retained frame must not consume gameplay RNG.
struct StevePoint { float x,y,z; };
StevePoint operator+(StevePoint a,StevePoint b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
StevePoint operator-(StevePoint a,StevePoint b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
StevePoint operator*(StevePoint a,float t){return {a.x*t,a.y*t,a.z*t};}
float steve_dot(StevePoint a,StevePoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
StevePoint steve_unit(StevePoint a,StevePoint fallback)
{
    const float q=steve_dot(a,a);
    return q>0.0001f?a*(1.0f/std::sqrt(q)):fallback;
}
StevePoint steve_point(const float *p){return {p[0],p[1],p[2]};}
StevePoint steve_point(const recvx::RoomVertex &v){return {v.x,v.y,v.z};}
void steve_set(recvx::RoomVertex &v,StevePoint p){v.x=p.x;v.y=p.y;v.z=p.z;}
float steve_ease(float value)
{
    const float t=std::clamp(value,0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}

struct SteveDraw {
    using Vertex=recvx::RoomVertex;
    RecvxSteveFinishView state{};
    StevePoint waist{},up{},side{},root{},ground{},reach{};
    float turn_s{},turn_c{},opening{},fall{},motion{},plant{},lift{},leg_lift{};
    bool hair{},fixed{};
    SteveDraw *legs{};
    std::vector<Vertex> lower;
    // Signed rest-space distances from the two cuts. Carry both through
    // clipping so a second cut cannot reclassify an already posed limb.
    struct BindPoint {float x,y;};
    std::vector<BindPoint> levels;
    std::vector<Vertex> red;
    const wardrobe::Layer *coat=nullptr;
    unsigned blended_cuts=0;

    static BindPoint bind_point(float x,float y,int role)
    {
        if(role<0 || (role>=3 && role<=13))y=std::max(0.1f,y);
        if(role>=14)y=std::min(-0.1f,y);
        if((role>=6 && role<=9) || (role>=14 && role<=17))x=std::max(0.01f,x);
        if((role>=10 && role<=13) || role>=18)x=std::min(-0.01f,x);
        return {std::abs(x)<0.0001f?0.0f:x,y};
    }

    // A strip on one side can retain its original winding and OT key owner.
    // Zero belongs to both halves and must participate in the cap.
    static constexpr int on_cut=3;
    int part_at(BindPoint p) const
    {
        if(state.kind==2u && !hair) {
            if(p.y<0.0f)return 0;
            if(p.y==0.0f)return on_cut;
            if(!state.split_age)return 1;
        }
        return p.x==0.0f?on_cut:(p.x<0.0f?-2:2);
    }

    void align_body(const RecvxRoomObjectWork *work,const int8_t *mapping=nullptr)
    {
        const auto joint=[&](unsigned n){
            const unsigned node=mapping?static_cast<unsigned>(mapping[n]):n;
            return steve_point(work[node].matrix+12);
        };
        waist=joint(2);
        up=steve_unit(joint(5)-waist,{0,1,0});
        const auto shoulders=joint(7)-joint(11);
        side=steve_unit(shoulders-up*steve_dot(shoulders,up),{1,0,0});
    }

    void prepare(const RecvxRoomObjectWork *work,const RecvxRoomEntityState &entity)
    {
        root=steve_point(entity.position);
        ground=steve_point(state.origin);
        align_body(work);
        const float turn=static_cast<float>(state.yaw-entity.angles[1])*0.0000958738f;
        turn_s=std::sin(turn);turn_c=std::cos(turn);
        const float age=static_cast<float>(state.age);
        fall=steve_ease(age/24.0f);
        opening=steve_ease(static_cast<float>(state.age-state.split_age)/11.0f);
        const float yaw=static_cast<float>(entity.angles[1])*0.0000958738f;
        reach={-std::sin(yaw),0,-std::cos(yaw)};
        const float elapsed=static_cast<float>(state.age-state.grounded);
        plant=state.grounded?steve_ease(elapsed/18.0f):0.0f;
        const float rest=(elapsed-static_cast<float>(RECVX_STEVE_CRAWL_TICKS))/
                         static_cast<float>(RECVX_STEVE_SETTLE_TICKS);
        motion=plant*(1.0f-steve_ease(rest));
        if(state.split_age)motion*=1.0f-opening;
        const float load=std::sin(static_cast<float>(state.crawl_steps)*0.19634954f);
        lift=steve_ease((age-24.0f)/14.0f)*RECVX_STEVE_TORSO_LIFT+motion*0.12f*load*load;
    }

    // Pitch in the plane of travel and world up. The neck takes part of
    // the angle so the skull rises with it instead of sliding off its pivot.
    StevePoint pitch(StevePoint v,float angle) const
    {
        const float forward=steve_dot(v,reach);
        const float c=std::cos(angle),s=std::sin(angle);
        auto result=v+reach*((c-1.0f)*forward-s*v.y);
        result.y=c*v.y+s*forward;
        return result;
    }
    float head_angle() const
    {
        const float stroke=static_cast<float>(state.crawl_steps)*0.39269908f;
        const float breath=static_cast<float>(state.age)*0.145f;
        return motion*(0.39f-0.085f*std::cos(stroke)+0.028f*std::sin(breath));
    }
    StevePoint raised_head(StevePoint neck,StevePoint skull) const
    {
        return neck+pitch(skull-neck,head_angle()*0.55f);
    }
    void raise_hair(Vertex &v,const RecvxRoomObjectWork *work) const
    {
        const auto neck=steve_point(work[4].matrix+12);
        const auto skull=steve_point(work[5].matrix+12);
        steve_set(v,raised_head(neck,skull)+pitch(steve_point(v)-skull,head_angle()));
        const auto n=pitch({v.nx,v.ny,v.nz},head_angle());
        v.nx=n.x;v.ny=n.y;v.nz=n.z;
    }

    // Both body and attachment passes derive the same pose from the sampled
    // death clip. Nothing here is carried into the next motion evaluation.
    bool pose_crawl(const RecvxPlayerResource &resource,bool appearance,
                   RecvxRoomObjectPose *pose,RecvxRoomObjectWork *work) const
    {
        if(!state.grounded || plant==0.0f)return true;
        const auto map=[&](int n){return appearance?static_cast<int>(resource.appearance_target_nodes[n]):n;};
        const int neck=map(4),skull=map(5);
        const unsigned count=appearance?resource.appearance.model.object_count:resource.models[0].model.object_count;
        if(motion>0.0f && count<=RECVX_PLAYER_APPEARANCE_JOINTS &&
           static_cast<unsigned>(neck)<count && static_cast<unsigned>(skull)<count) {
            const int chest=appearance?resource.appearance_parents[neck]:3;
            if(static_cast<unsigned>(chest)<count && (!appearance || resource.appearance_parents[skull]==neck)) {
                const auto pivot=steve_point(work[neck].matrix+12);
                const auto origin=steve_point(work[skull].matrix+12);
                const auto raised=raised_head(pivot,origin);
                const auto rotate=[&](float *matrix,float angle) {
                    for(unsigned axis=0;axis<3u;++axis) {
                        float *v=matrix+4u*axis;
                        const auto q=pitch(steve_point(v),angle);
                        v[0]=q.x;v[1]=q.y;v[2]=q.z;
                    }
                };
                const float angle=head_angle();
                rotate(work[neck].matrix,angle*0.55f);
                // Keep any mapped face attachments rigid in skull space.
                bool attached[RECVX_PLAYER_APPEARANCE_JOINTS]{};
                attached[skull]=true;
                for(unsigned node=static_cast<unsigned>(skull);node<count;++node) {
                    if(!attached[node]) {
                        if(!appearance)break;
                        const unsigned parent=resource.appearance_parents[node];
                        if(parent>=node || !attached[parent])continue;
                        attached[node]=true;
                    }
                    float *matrix=work[node].matrix;
                    const auto point=raised+pitch(steve_point(matrix+12)-origin,angle);
                    rotate(matrix,angle);
                    matrix[12]=point.x;matrix[13]=point.y;matrix[14]=point.z;
                }
                if(recvx_player_local_angles(work[chest].matrix,work[neck].matrix,pose[neck].angles) ||
                   recvx_player_local_angles(work[neck].matrix,work[skull].matrix,pose[skull].angles))return false;
            }
        }
        const auto across=StevePoint{-reach.z,0,reach.x};
        for(int h=0;h<2;++h) {
            const int s=map(7+4*h),e=map(8+4*h),w=map(9+4*h);
            if(s<0 || e<0 || w<0)continue;
            const int parent=appearance?resource.appearance_parents[s]:s-1;
            const auto outward=across*(h?-1.0f:1.0f);
            const unsigned phase=(state.crawl_steps+(h?16u:0u))&31u;
            const float t=static_cast<float>(phase&15u)/16.0f;
            const float swing=phase<16u?0.0f:std::sin(3.14159265f*t);
            // Integral of the controller's midpoint-sampled cosine. The
            // planted wrist stays put during unobstructed forward travel.
            const float pull=1.36f*t-0.11982f*std::sin(6.28318531f*t);
            const float stride=phase<16u?0.68f-pull:pull-0.68f;
            const auto shoulder=steve_point(work[s].matrix+12);
            const auto wrist=steve_point(work[w].matrix+12);
            auto goal=shoulder+reach*(2.35f+motion*stride)+outward*(0.55f+0.52f*swing*motion);
            goal.y=root.y+0.43f-lift+0.57f*swing*motion;
            auto dest=wrist+(goal-wrist)*plant+outward*(1.75f*4.0f*plant*(1.0f-plant));
            dest.y+=0.45f*4.0f*plant*(1.0f-plant);
            const float target[]={dest.x,dest.y,dest.z};
            const auto elbow=steve_point(work[e].matrix+12);
            const auto guide=steve_unit(elbow-shoulder,outward)*(1.0f-plant)+outward*plant;
            const float pole[]={guide.x,guide.y-0.12f*plant,guide.z};
            if(recvx_player_arm_follow_pole(work[s].matrix,work[e].matrix,work[w].matrix,target,pole))return false;
            if(recvx_player_local_angles(work[parent].matrix,work[s].matrix,pose[s].angles) ||
               recvx_player_local_angles(work[s].matrix,work[e].matrix,pose[e].angles) ||
               recvx_player_local_angles(work[e].matrix,work[w].matrix,pose[w].angles))return false;
        }
        return true;
    }

    // part 0 = legs, 1 = intact torso, +/-2 = split sides.
    StevePoint move(StevePoint p,int part) const
    {
        if(!part && !fixed) {
            const auto d=p-root;
            p=ground+StevePoint{turn_c*d.x+turn_s*d.z,d.y,turn_c*d.z-turn_s*d.x};
        } else if(part) {
            if(state.kind==2u) {
                p=p+reach*(fall*RECVX_STEVE_TORSO_OFFSET);
                p.y+=lift;
            }
            if(part==2 || part==-2) {
                const float sign=part>0?1.0f:-1.0f;
                const float length=std::clamp(steve_dot(up,p-waist),-10.0f,10.0f);
                p=p+side*(sign*opening*(2.30f+length*0.065f));
            }
        }
        if(!part)p.y+=leg_lift;
        p.y=std::max(p.y,(part?root.y:ground.y)+0.035f);
        return p;
    }

    struct Polygon { Vertex v[8]; BindPoint level[8]; unsigned n=0; };
    Polygon clip(const Polygon &src,float sign,bool horizontal=false) const
    {
        Polygon result{};
        for(unsigned i=0;i<src.n;++i) {
            const Vertex &a=src.v[i],&b=src.v[(i+1u)%src.n];
            const auto la=src.level[i],lb=src.level[(i+1u)%src.n];
            const float da=sign*(horizontal?la.y:la.x);
            const float db=sign*(horizontal?lb.y:lb.x);
            if(da>=0) {
                result.level[result.n]=la;
                result.v[result.n++]=a;
            }
            if((da<0 && db>0)||(da>0 && db<0)) {
                // Traverse the shared edge in the same direction for both
                // polygons, even across material or winding changes.
                const bool forward=sign*da<sign*db;
                const auto &from=forward?a:b,&to=forward?b:a;
                const auto start=forward?la:lb,end=forward?lb:la;
                const float t=forward?da/(da-db):db/(db-da);
                const auto mix=[t](float x,float y){return x+t*(y-x);};
                Vertex v{mix(from.x,to.x),mix(from.y,to.y),mix(from.z,to.z),
                         mix(from.nx,to.nx),mix(from.ny,to.ny),mix(from.nz,to.nz),
                         mix(from.u,to.u),mix(from.v,to.v),mix(from.fog,to.fog)};
                for(unsigned k=0;k<4u;++k)v.tint[k]=mix(from.tint[k],to.tint[k]);
                result.level[result.n]=horizontal?BindPoint{mix(start.x,end.x),0}:BindPoint{0,mix(start.y,end.y)};
                result.v[result.n++]=v;
            }
        }
        return result;
    }
    void face(StevePoint a,StevePoint b,StevePoint center,float shade)
    {
        Vertex x{},y{},z{};
        steve_set(x,a);steve_set(y,b);steve_set(z,center);
        x.tint[0]=y.tint[0]=shade;z.tint[0]=0.53f*shade;
        red.insert(red.end(),{x,y,z,z,y,x});
    }
    void emit(Polygon poly,int part,std::vector<Vertex> &out,bool cap)
    {
        if(poly.n<3u)return;
        if(cap)for(unsigned i=0;i<poly.n;++i) {
            const auto a=steve_point(poly.v[i]),b=steve_point(poly.v[(i+1u)%poly.n]);
            const auto start=poly.level[i],end=poly.level[(i+1u)%poly.n];
            if(state.kind==2u && !hair && start.y==0.0f && end.y==0.0f)
                face(move(a,part),move(b,part),move(waist,part),0.8f);
            if((part==2 || part==-2) && start.x==0.0f && end.x==0.0f) {
                // Adjacent edges must share both endpoints, including on the
                // center line. Meet the horizontal cap at the waist on a follow-up.
                const auto axis_point=[&](StevePoint p,float height) {
                    if(state.kind==2u && height==0.0f)return waist;
                    return waist+up*steve_dot(p-waist,up);
                };
                const auto ca=move(axis_point(a,start.y),part),cb=move(axis_point(b,end.y),part);
                const auto pa=move(a,part),pb=move(b,part);
                face(pa,pb,cb,0.8f);
                if(steve_dot(ca-cb,ca-cb)>0.0f)face(pa,cb,ca,0.8f);
            }
        }
        for(unsigned i=0;i<poly.n;++i)
            steve_set(poly.v[i],move(steve_point(poly.v[i]),part));
        for(unsigned i=1;i+1u<poly.n;++i)
            out.insert(out.end(),{poly.v[0],poly.v[i],poly.v[i+1u]});
    }
    void triangle(unsigned offset,const Vertex *v,std::vector<Vertex> &out,bool cap=true)
    {
        Polygon polygon{};
        std::copy_n(v,3,polygon.v);polygon.n=3;
        std::copy_n(levels.data()+offset,3,polygon.level);
        if(state.kind==2u && !hair) {
            if(legs) {
                Polygon held=polygon;
                std::copy_n(lower.data()+offset,3,held.v);held.n=3;
                legs->emit(legs->clip(held,-1.0f,true),0,out,cap);
            } else emit(clip(polygon,-1.0f,true),0,out,cap);
            polygon=clip(polygon,1.0f,true);
        }
        if(state.kind==1u || state.split_age) {
            emit(clip(polygon,1.0f),2,out,cap);
            emit(clip(polygon,-1.0f),-2,out,cap);
        } else emit(polygon,1,out,cap);
    }
    void spray(int part,unsigned age,unsigned duration)
    {
        const bool longitudinal=part==2 || part==-2;
        // Six steady streams per cut, plus six finer jets for the first
        // eight logic ticks. Reconstruct from cut age even on retained draws.
        constexpr unsigned lifetime=24u, opening_ticks=8u, streams=6u;
        constexpr unsigned steady=streams*lifetime;
        const unsigned count=steady+(age<opening_ticks+lifetime-1u?streams*opening_ticks:0u);
        for(unsigned i=0;i<count;++i) {
            const bool burst=i>=steady;
            const unsigned start=burst?(i-steady)/streams:0u;
            if(age<start)continue;
            const unsigned elapsed=burst?age-start:(age+i%lifetime)%lifetime;
            if(elapsed>=lifetime || elapsed>age || age-elapsed>duration)continue;
            const float t=static_cast<float>(elapsed);
            // Stagger opposite faces and vary the new streams independently
            // of the emission period so their paths do not stack.
            const unsigned seed=i+5u*(i/lifetime);
            const float phase=static_cast<float>(i)*2.39996f+
                static_cast<float>(age-elapsed)*0.23f+(part<=0?0.83f:0.0f);
            // Each tick: one heavy short drop, two medium jets and three
            // fine flecks. Select by stream, independent of the birth tick.
            const unsigned layer=burst?(i-steady)%streams:i/lifetime;
            const float variation=static_cast<float>(seed%7u)/6.0f;
            const float radius=layer==0u?0.16f+0.055f*variation:
                               layer<3u?0.078f+0.042f*variation:0.026f+0.024f*variation;
            const float velocity=(burst?0.065f:0.0f)+0.115f*variation+
                                 (layer==0u?0.15f:layer<3u?0.23f:0.35f);
            const float streak=layer==0u?0.92f:layer<3u?1.46f:0.57f;
            const auto from=longitudinal?waist+up*(static_cast<float>(seed%16u)*0.6f-(state.kind==1u?5.0f:0.0f)):waist;
            auto point=move(from,part);
            const auto dir=longitudinal?side:up;
            const auto speed=StevePoint{std::cos(phase)*velocity,0.2f+velocity,std::sin(phase)*velocity}
                             +dir*(part==0 || part==2?-0.19f:0.19f);
            point=point+speed*t;
            point.y-=0.033f*t*t;
            if(point.y<root.y)continue;
            auto tip=point+(speed-StevePoint{0,0.066f*t,0})*streak;
            tip.y=std::max(tip.y,root.y);
            const StevePoint width{radius,0,0},depth{0,0,radius};
            face(point-width,point+width,tip,1.0f);
            face(point-depth,point+depth,tip,1.0f);
        }
    }
};

bool steve_triangle(void *ctx,uint32_t offset,const recvx::RoomVertex *tri,std::vector<recvx::RoomVertex> &out)
{
    auto &draw=*static_cast<SteveDraw *>(ctx);
    if(draw.legs && (offset>draw.lower.size() || draw.lower.size()-offset<3u))return false;
    if(offset>draw.levels.size() || draw.levels.size()-offset<3u)return false;
    if(!draw.coat || !draw.coat->covers(offset))draw.triangle(offset,tri,out);
    return true;
}

// ICE and WCV store indexed triangles in their own bind coordinates. Skin
// both poses first, then interpolate matching corners on each side of a cut.
struct SteveMesh {
    SteveDraw &draw;
    const RecvxRoomObjectWork *held;
    std::vector<recvx::RoomVertex> frozen;
    std::vector<SteveDraw::BindPoint> bind;

    SteveMesh(SteveDraw &owner,const RecvxRoomObjectWork *lower_pose)
        : draw(owner),held(owner.legs?lower_pose:nullptr) {}

    bool present(recvx::QuadRenderer &renderer,const std::vector<recvx::RoomVertex> &points,
        const uint16_t *indices,unsigned count,bool blend,const RecvxRoomCameraView &camera,
        const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view,
        const RecvxNativeCnkMaterial &material,unsigned &batches) try
    {
        if(!indices || !count || count%3u || bind.size()!=points.size() ||
           (draw.legs && (!held || frozen.size()!=points.size())))return false;
        static thread_local auto scratch=std::make_unique<RecvxRoomGeometry>();
        auto &mesh=*scratch;
        mesh.batch_count=1;
        auto &batch=mesh.batches[0];
        batch.primitive_opcode=0x42u;
        batch.material_blend=0x25u;
        batch.diffuse_bgra=batch.ambient_bgra=0xffffffffu;
        batch.strip_flags=static_cast<uint8_t>(blend?0x1au:0x12u);
        const unsigned limit=material.sorted_cards?RecvxNativeCnkIndexedBatch::max_card_indices:
            RECVX_ROOM_GEOMETRY_MAX_INDICES;
        std::vector<recvx::RoomVertex> output;
        output.reserve(std::min(count,limit));
        const auto flush=[&]() {
            if(output.empty())return true;
            for(auto &v:output)
                if(!recvx::cnk::sample_fog(v,camera,fog_state,material.fog && material.fog->enabled,
                                           nullptr,0))return false;
            batch.index_count=mesh.index_count=mesh.strip_corner_count=static_cast<unsigned>(output.size());
            mesh.strip_record_count=mesh.strip_count=batch.index_count/3u;
            for(unsigned i=0;i<mesh.strip_count;++i)mesh.strips[i]={3u*i,3u,3,0u};
            if(!recvx_native_cnk_packet_present(renderer,mesh,0,output.data(),batch.index_count,
                                                camera,view,material))return false;
            ++batches;
            output.clear();
            return true;
        };
        draw.coat=nullptr;
        draw.levels.resize(3);
        if(held)draw.lower.resize(3);
        for(unsigned i=0;i<count;i+=3u) {
            // Two sequential half-plane clips yield at most 2 + 3 + 3 triangles.
            if(output.size()+24u>limit && !flush())return false;
            recvx::RoomVertex tri[3];
            for(unsigned j=0;j<3u;++j) {
                const unsigned index=indices[i+j];
                if(index>=points.size())return false;
                tri[j]=points[index];
                draw.levels[j]=bind[index];
                if(held)draw.lower[j]=frozen[index];
            }
            // A veil or a hair card is an open sheet, not a solid cross section.
            const auto before=output.size();
            draw.triangle(0,tri,output,!blend);
            if(blend && output.size()>before+3u)++draw.blended_cuts;
        }
        return flush();
    } catch(const std::bad_alloc &) {return false;}
};
