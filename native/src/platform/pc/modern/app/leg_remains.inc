// Room-local, already skinned clothing. Capture once before the dying
// actor changes pose. A retained or reflected draw never advances a timer.
namespace {
struct DroppedLeg {
    uint64_t room=0,generation=0;
    unsigned slot=0,side=0;
    float floor=0;
    StevePoint cut{},axis{},lateral{};
    std::vector<RecvxHeadCutSegment> seam;
    std::vector<RecvxLegMaterial> materials;
};
std::vector<DroppedLeg> dropped_legs;

void lay_leg_down(DroppedLeg &piece,const RecvxActorHeadGoreView &plane,const RecvxLegCut &leg)
{
    const auto base=steve_point(plane.origin),axis=steve_point(plane.normal);
    const auto hint=steve_point(plane.lateral);
    const auto reference=std::abs(axis.y)<0.9f?StevePoint{0,1,0}:StevePoint{1,0,0};
    const auto across=steve_unit(hint-axis*steve_dot(hint,axis),
        steve_unit(steve_cross(reference,axis),{1,0,0}));
    const auto depth=steve_cross(axis,across);
    const StevePoint along{leg.direction[0],0,leg.direction[1]};
    const StevePoint lateral{0,1,0};
    const auto down=steve_cross(along,lateral);
    const auto rotate=[&](StevePoint v) {
        return along*steve_dot(v,axis)+lateral*steve_dot(v,across)+down*steve_dot(v,depth);
    };
    piece.axis=along*(-1.0f);
    piece.lateral=lateral;
    piece.floor=leg.ground[1];
    float low=FLT_MAX;
    for(const auto &batch:piece.materials)for(const auto &v:batch.vertices)
        low=std::min(low,steve_dot(steve_point(v)-base,across));
    piece.cut=steve_point(leg.ground)+lateral*(0.018f-low);
    const auto pose=[&](recvx::RoomVertex &v) {
        steve_set(v,piece.cut+rotate(steve_point(v)-base));
        const auto n=rotate({v.nx,v.ny,v.nz});
        v.nx=n.x;v.ny=n.y;v.nz=n.z;
    };
    for(auto &batch:piece.materials)for(auto &v:batch.vertices)pose(v);
    for(auto &edge:piece.seam){pose(edge.a);pose(edge.b);}
}

void draw_drag_strip(std::vector<recvx::RoomVertex> &out,const RecvxDragSegment &mark,unsigned index)
{
    const auto from=steve_point(mark.ends[0]),to=steve_point(mark.ends[1]);
    const StevePoint side{mark.side[0],0,mark.side[1]};
    const auto along=to-from;
    const auto emit=[&](StevePoint p,float shade) {
        recvx::RoomVertex v{};
        steve_set(v,p);
        v.ny=1.0f;
        v.tint[0]=shade;v.tint[1]=shade*0.65f;v.tint[2]=shade*0.62f;
        out.push_back(v);
    };
    for(unsigned lane=0;lane<2u;++lane) {
        unsigned seed=(index+1u)*2654435761u+lane*7919u;
        const auto noise=[&]() {
            seed=1664525u*seed+1013904223u;
            return float(seed>>16)/65535.0f;
        };
        const float spread=(lane?1.0f:-1.0f)*(0.48f+0.29f*noise());
        // Each contact leaves a ragged tapered smear and smaller satellite
        // drops. Stay on the sampled floor plane, including on inclines.
        for(unsigned drop=0;drop<5u;++drop) {
            const float radius=drop?0.018f+0.063f*noise():0.13f+0.17f*noise();
            const float length=drop?0.025f+0.11f*noise():0.45f+0.24f*noise();
            const auto center=from+along*(drop?noise():0.5f)+side*(spread+(drop?0.95f:0.18f)*(noise()-0.5f));
            const unsigned points=drop?6u:14u;
            StevePoint rim[14];
            for(unsigned j=0;j<points;++j) {
                const float angle=6.2831853f*float(j)/float(points);
                const float t=std::sin(angle);
                rim[j]=center+along*(length*t*(0.88f+0.2f*noise()))+
                    side*(radius*std::cos(angle)*(1.0f-0.48f*t)*(0.56f+noise()*0.84f));
            }
            const float dark=0.31f+0.22f*noise();
            for(unsigned j=0;j<points;++j) {
                emit(center,dark);emit(rim[j],0.63f);emit(rim[(j+1u)%points],0.63f);
            }
        }
    }
}
} // namespace

void recvx_native_ground_retire(uint64_t room)
{
    dropped_legs.erase(std::remove_if(dropped_legs.begin(),dropped_legs.end(),
        [room](const DroppedLeg &piece){return !room || piece.room==room;}),dropped_legs.end());
}

bool recvx_native_leg_cached(uint64_t room,const RecvxLegGoreView &view,unsigned side)
{
    for(const auto &piece:dropped_legs)
        if(piece.room==room && piece.slot==view.slot && piece.generation==view.generation &&
           piece.side==side)return true;
    return false;
}

bool recvx_native_leg_present(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxLegGoreView &view,
    std::vector<RecvxHeadCutSegment> *seams,std::vector<RecvxLegMaterial> *pieces)
{
    const auto room=recvx_monitor_room_generation();
    for(unsigned side=0;side<2u;++side) {
        const auto &leg=view.legs[side];
        if(!leg.active)continue;
        auto plane=view.planes[side];
        plane.acid=leg.acid;plane.age=leg.age;
        if(!neck_present(renderer,camera,fog,fog_state,seams[side],steve_point(plane.normal),
                steve_point(plane.lateral),steve_point(plane.origin),nullptr,&plane,
                static_cast<int>(side),leg.ground[1]))return false;
        if(pieces[side].empty() || leg.acid || recvx_native_leg_cached(room,view,side))continue;
        DroppedLeg piece;
        piece.room=room;piece.generation=view.generation;piece.slot=view.slot;piece.side=side;
        piece.materials=std::move(pieces[side]);
        piece.seam=std::move(seams[side]);
        lay_leg_down(piece,plane,leg);
        dropped_legs.push_back(std::move(piece));
    }
    return true;
}

bool recvx_native_ground_remains(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxRoomRuntimeView *room)
{
    if(!recvx_actor_head_gore_enabled())return true;
    const RecvxDragSegment *marks=nullptr;
    const unsigned count=recvx_room_actor_graph_drag(room,&marks);
    if(dropped_legs.empty() && !count)return true;
    const auto generation=recvx_monitor_room_generation();
    RecvxNativeCnkModelScope model(0x1a00000000ull,0,false);
    recvx::QuadRenderer::ShadowCasterScope caster(renderer,false);
    constexpr unsigned slot=recvx::QuadRenderer::severed_leg_slot;
    for(auto &piece:dropped_legs) {
        if(piece.room!=generation)continue;
        for(auto &batch:piece.materials) {
            if(batch.texture && !renderer.texture_lease_bind(batch.texture,slot))return false;
            if(!submit_remains(renderer,camera,fog,fog_state,batch.vertices,
                batch.texture?static_cast<int>(slot):-1,true))return false;
        }
        RecvxActorHeadGoreView plane{};
        plane.age=recvx_room_actor_graph_leg_age(room,piece.slot,piece.generation,piece.side);
        if(!neck_present(renderer,camera,fog,fog_state,piece.seam,piece.axis,piece.lateral,piece.cut,
            nullptr,&plane,static_cast<int>(piece.side),piece.floor))return false;
    }
    if(count) {
        std::vector<recvx::RoomVertex> strip;
        strip.reserve(static_cast<size_t>(count)*228u);
        for(unsigned i=0;i<count;++i)draw_drag_strip(strip,marks[i],i);
        if(!submit_remains(renderer,camera,fog,fog_state,strip,-1))return false;
    }
    return model.finish();
}
