// Included by room_visibility.inc in the main PS2 world pass.
using WorldLamp=recvx::QuadRenderer::WorldLamp;
struct LightRoom {
    unsigned key, bytes, first, count;
    float gain, sky[3];
};
struct LightFixture {
    unsigned owner, attached;
    float position[3], span[3], radius, width, rgb[3];
};
#include "lighting_table.inc"

float lamp_dot(const float *a,const float *b)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

float lamp_normalize(float *v)
{
    const float length=std::sqrt(lamp_dot(v,v));
    if(!(length>0.0001f) || !std::isfinite(length))return 0;
    for(unsigned i=0;i<3;++i)v[i]/=length;
    return length;
}

// The visibility volume is conservative along the two horizontal axes.
// Read live rectangular wall extents only. Avoid projecting a short ledge or
// a doorway across the entire room, or clipping a fixture embedded in a wall.
void lamp_bounds(WorldLamp &lamp,const RecvxRoomCollisionView &collision,float room_height)
{
    const float radius=1.0f/std::abs(lamp.inverse_range)+lamp.half_length+lamp.width;
    for(unsigned k=0;k<2;++k) {
        lamp.bounds[k]=lamp.center[k*2]-radius;
        lamp.bounds[k+2]=lamp.center[k*2]+radius;
    }
    if(!collision.records[0] || lamp.inverse_range<0)return;
    for(unsigned i=0;i<collision.counts[0];++i) {
        const auto &wall=collision.records[0][i];
        // bhCollisionCheckLineMain uses the room height for h==0.
        const float height=wall.extent[1]!=0?wall.extent[1]:room_height;
        if(!(wall.flags&1u) || wall.type>1 || height<13 ||
           lamp.center[1]<wall.position[1] || lamp.center[1]>wall.position[1]+height+2)continue;
        const unsigned k=wall.extent[0]<wall.extent[2]?0u:1u;
        const unsigned axis=k*2,other=2-axis;
        if(wall.extent[other]<radius*0.58f || wall.extent[other]<wall.extent[axis]*2)continue;
        const float along=lamp.center[other]-wall.position[other];
        if(along<3 || along>wall.extent[other]-3)continue;
        const float start=wall.position[axis],end=start+wall.extent[axis];
        if(lamp.center[axis]<start-0.6f)lamp.bounds[k+2]=std::min(lamp.bounds[k+2],start+0.55f);
        if(lamp.center[axis]>end+0.6f)lamp.bounds[k]=std::max(lamp.bounds[k],end-0.55f);
    }
}

bool room_lighting(WindowState &state,const RecvxMonitorDrawViewContext &view,
                   const RecvxRoomResourceView &room,
                   recvx::QuadRenderer::WorldVisibility &output)
{
    auto &history=state.light_history;
    const bool event=view.event_camera_active!=0;
    const bool shoulder=view.shoulder_view && !event;
    const unsigned quality=std::min(state.keyboard.lighting_quality,3u);
    const bool reset=history.generation!=view.generation || !history.serial ||
        history.event!=event || history.shoulder!=shoulder || history.serial>view.view_serial || history.quality!=quality;
    if(!view.light.valid || view.full_heat_scope || recvx_monitor_room_generation()!=view.generation) {
        history={};
        return false;
    }
    const auto publish=[&]() {
        output.lights=history.lights;
        output.enhanced=history.enhanced;
        output.pixel_lamp=output.lights.count>0 &&
            (quality!=0 || output.lights.lamps[0].inverse_range<0);
        return history.flash;
    };
    if(state.keyboard.enhanced_lighting && !reset && history.serial==view.view_serial)
        return publish();

    // A flash must not vote to turn the shoulder light off, even when
    // local lighting has been disabled independently.
    const float storm=std::clamp(view.light.lightning,0.0f,1.0f);
    const auto transient=[](const RecvxLocalEmitter &s) {
        return s.flash || s.type==13 || s.type==100 || s.type==101;
    };
    bool flash=storm>0.12f;
    for(unsigned i=0;i<view.light.emitter_count && !flash;++i) {
        const auto &s=view.light.emitters[i];
        flash=transient(s) && s.far_range>0 && std::max({s.rgb[0],s.rgb[1],s.rgb[2]})>0.001f;
    }
    const auto *runtime=recvx_monitor_room_runtime();
    if(!state.keyboard.enhanced_lighting || !runtime) {
        history={};
        return flash;
    }
    if(reset)history={};
    const unsigned key=view.stage*1000u+view.room*10u+view.room_case;
    const auto *entry=std::lower_bound(std::begin(light_rooms),std::end(light_rooms),key,
        [](const LightRoom &row,unsigned value){return row.key<value;});
    while(entry!=std::end(light_rooms) && entry->key==key && entry->bytes!=room.size)++entry;
    const bool mapped=entry!=std::end(light_rooms) && entry->key==key;
    constexpr unsigned budgets[]={3,4,6,8};
    const unsigned limit=budgets[quality];
    struct Candidate {
        WorldLamp lamp{};
        float score=0;
        unsigned id=0;
        bool urgent=false;
    };
    Candidate best[8]={};
    unsigned count=0;
    const float *player=runtime->player_state.position;
    const float eye[3]={view.camera.px,view.camera.py,view.camera.pz};
    const float gain=mapped?entry->gain:0.75f;
    const auto consider=[&](WorldLamp lamp,unsigned id,bool urgent) {
        float d2=0,cam2=0,depth=0;
        for(unsigned j=0;j<3;++j) {
            const float p=lamp.center[j]-player[j]-(j==1?11.0f:0.0f);
            const float c=lamp.center[j]-eye[j];
            d2+=p*p;cam2+=c*c;depth+=c*view.camera.view_projection[j*4+3];
        }
        const float power=std::max({lamp.rgb[0],lamp.rgb[1],lamp.rgb[2]});
        if(!(power>0.002f) || !std::isfinite(power+d2+cam2) || !lamp.inverse_range)return;
        const float reach=1.0f/std::abs(lamp.inverse_range);
        const float proximity=(event?cam2:std::min(d2,cam2*1.35f))/(reach*reach);
        // Ordinary shoulder views can look back across any CUT boundary.
        // Rank persistent fixtures independently of the player and eye.
        float score=power;
        if(!shoulder || urgent) {
            score/=1.0f+proximity;
            if(depth<-reach)score*=0.1f;
        }
        // Keep one cone per pixel when a muzzle flash competes with it.
        // Give the incumbent primary a small advantage at rank crossings.
        if(urgent)score+=lamp.inverse_range<0?2.0f:1.0f;
        for(unsigned j=0;j<limit;++j)if(history.ids[j]==id)score*=j?1.2f:1.32f;
        unsigned at=0;
        while(at<count && best[at].score>=score)++at;
        if(at==limit)return;
        if(count<limit)++count;
        for(unsigned j=count-1;j>at;--j)best[j]=best[j-1];
        best[at]={lamp,score,id,urgent};
    };
    // Read the original clipped cone fan. No second Spotter control, collision
    // or draw callback. Each fan has 16 triangles and two trailing primitives.
    unsigned cursor=0;
    while(const auto *fan=recvx_room_spotter_fan(runtime->actor_graph_owner,view.generation,&cursor)) {
        const auto &first=fan[0];
        WorldLamp spot{};
        std::copy_n(first.local_position[0],3,spot.center);
        unsigned n=0;
        for(;n<16;++n) {
            const auto &draw=fan[n];
            if(draw.id!=261u || !draw.world_space ||
               std::memcmp(draw.local_position[0],spot.center,sizeof(spot.center)))break;
            for(unsigned j=0;j<3;++j)spot.axis[j]+=(draw.local_position[1][j]-spot.center[j])/16;
        }
        if(n<16)continue;
        const float reach=lamp_normalize(spot.axis);
        if(reach>1) {
            float cosine=0;
            for(unsigned k=0;k<16;++k) {
                float ray[3];
                for(unsigned j=0;j<3;++j)ray[j]=fan[k].local_position[1][j]-spot.center[j];
                if(lamp_normalize(ray))cosine+=lamp_dot(spot.axis,ray)/16;
            }
            spot.half_length=std::clamp(cosine,0.72f,0.998f);
            spot.inverse_range=-1.0f/(reach*1.18f);
            for(unsigned j=0;j<3;++j)spot.rgb[j]=float((first.corner_color[0]>>(16-8*j))&255u)*0.003f;
            consider(spot,0x40000u+cursor,true);
        }
    }
    const auto *flame=recvx_monitor_lighter_effect();
    const auto *player_flame=recvx_monitor_player_lighter_effect();
    bool flame_linked=false;
    bool steady=view.light.has_directional && view.light.directional.type!=7u &&
        lamp_dot(view.light.directional.work_color,view.light.directional.work_color)>0.0001f;
    for(unsigned i=0;i<view.light.emitter_count;++i) {
        const auto &s=view.light.emitters[i];
        const float peak=std::max({s.rgb[0],s.rgb[1],s.rgb[2]});
        if(!(peak>0.001f && s.far_range>0) || !std::isfinite(peak+s.far_range+s.near_range))continue;
        // 10..12 are persistent irregular lamps. Suppressing the meter
        // for their full lifetime could disable automatic switching.
        const bool pulse=transient(s);
        const bool lighter=player_flame && s.linked && !s.event && s.record==1u && s.type==4u;
        if(lighter && player_flame==flame)flame_linked=true;
        if(!pulse && !s.linked)steady=true;
        const unsigned id=1+s.record+(s.event?0x1000u:0u);
        WorldLamp lamp{};
        std::copy_n(s.position,3,lamp.center);
        const float amplitude=pulse?0.55f:gain*(s.linked?0.38f:0.31f);
        for(unsigned j=0;j<3;++j)lamp.rgb[j]=amplitude*std::max(0.0f,s.rgb[j])/(0.58f+peak);
        // Slot 1 can be temporarily borrowed by the lighter (PS2 far=400).
        if(lighter)std::copy_n(player_flame->position,3,lamp.center);
        const float reach=std::clamp(s.far_range,1.0f,lighter?24.0f:pulse?60.0f:72.0f);
        lamp.inverse_range=1.0f/reach;
        lamp.width=std::clamp(s.near_range*0.28f,0.0f,reach*0.3f);
        if(mapped && !s.event && !s.linked && s.type<=6u && !pulse) {
            for(unsigned j=0;j<entry->count;++j) {
                const auto &f=fixtures[entry->first+j];
                if(f.owner!=s.record)continue;
                WorldLamp extra{};
                std::copy_n(f.position,3,extra.center);
                std::copy_n(f.span,3,extra.axis);
                extra.half_length=lamp_normalize(extra.axis);
                extra.width=f.width;
                extra.inverse_range=1.0f/f.radius;
                for(unsigned k=0;k<3;++k)
                    extra.rgb[k]=f.rgb[k]*std::max(0.0f,s.rgb[k])/(0.3f+peak);
                if(f.attached) {
                    std::copy_n(extra.axis,3,lamp.axis);
                    lamp.half_length=extra.half_length;
                    lamp.width=std::max(lamp.width,extra.width);
                    for(unsigned k=0;k<3;++k)lamp.rgb[k]=0.6f*lamp.rgb[k]+0.5f*extra.rgb[k];
                } else if(!event)consider(extra,0x2000u+j,false);
            }
        }
        consider(lamp,id,pulse);
    }
    if(flame && !flame_linked) {
        // Cinematic flame when the player is hidden. Same visible owner as
        // the silhouette pass, with no additional shadow-map submission.
        WorldLamp wick{};
        std::copy_n(flame->position,3,wick.center);
        wick.inverse_range=1.0f/21;
        wick.rgb[0]=0.29f;wick.rgb[1]=0.16f;wick.rgb[2]=0.055f;
        consider(wick,0x3000u,false);
    }
    WindowState::LightHistory next{};
    auto &lights=next.lights;
    const float balance=1-0.85f*storm;
    if(mapped && steady && runtime->state.ambient_room<4u) {
        const auto &ambient=runtime->state.ambient[runtime->state.ambient_room];
        for(unsigned j=0;j<3;++j) {
            const float level=std::clamp(ambient[j]*5.0f,0.0f,1.0f);
            if(level>0)lights.sky[j]=entry->sky[j]*level*balance*(event?0.5f:1);
        }
    }
    for(unsigned i=0;i<count;++i) {
        const auto &candidate=best[i];
        float weight=0;
        for(unsigned j=0;j<limit;++j)
            if(history.ids[j]==candidate.id)weight=history.weight[j];
        weight=std::min(1.0f,weight+0.25f);
        if(reset || candidate.urgent)weight=1;
        next.ids[i]=candidate.id;
        next.weight[i]=weight;
        auto &lamp=lights.lamps[i];
        lamp=candidate.lamp;
        if(!candidate.urgent)weight*=balance;
        for(float &c:lamp.rgb)c*=weight;
        lamp_bounds(lamp,runtime->collision,runtime->state.height);
    }
    lights.count=float(count);
    next.generation=view.generation;next.serial=view.view_serial;next.event=event;
    next.quality=quality;next.flash=flash;next.shoulder=shoulder;
    next.enhanced=count!=0 || lamp_dot(lights.sky,lights.sky)>0;
    history=next;
    return publish();
}
