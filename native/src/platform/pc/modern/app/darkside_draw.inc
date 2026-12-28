// Included by room_object_present.cpp. Immutable local assets and render-thread
// scratch only. The original trees, skin, MASK, items and event clocks stay live.
#include "host/disc/hash.h"
#include <cwchar>
#include <memory>

namespace darkside {
namespace {
constexpr unsigned first[] = {0,2,4,6,7,8};
constexpr const wchar_t *names[] = {L"PCL3",L"PCL4",L"PCR1",L"PCR2",L"PST1",L"PST2",L"PAF1",L"PAX1",L"EAX1"};
constexpr unsigned slots=sizeof(names)/sizeof(*names);
static_assert(slots == recvx::QuadRenderer::darkside_texture_capacity);
Selection selected;
bool enabled=false;

struct Vertex {
    float position[3],normal[3],uv[2];
    uint8_t bone[6];
    uint16_t eye,weight[6]; // WCV1 reserved word, zero in older packages
};
static_assert(sizeof(Vertex)==52);
struct Model {
    bool attempted=false;
    unsigned width=0,height=0,solid=0;
    bool uniform=false;
    float joints[26][3]{}; // body, jaw, eyelids and two eyes in scaled bind space
    MaskLandmark nose;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<RecvxNativeCnkIndexedBatch> opaque;
    RecvxNativeCnkIndexedBatch cards;
    std::vector<uint8_t> pixels;

    bool load(unsigned id,bool validate_only=false) {
        const auto path=recvx::paths::asset(std::filesystem::path(L"extras/darkside/cast") /
            (std::wstring(names[id])+L".wcv"));
        if(path.empty())return false;
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file)return false;
        const std::streamoff length=file.tellg();
        if(length<84 || length>20*1024*1024)return false;
        std::vector<uint8_t> data(static_cast<size_t>(length));
        file.seekg(0);
        if(!file.read(reinterpret_cast<char *>(data.data()),static_cast<std::streamsize>(length)))return false;
        const size_t bytes=data.size()-32u;
        char hex[65]{};
        if(!recvx_sha256_bytes(data.data(),bytes,hex))return false;
        constexpr char digits[]="0123456789abcdef";
        for(unsigned i=0;i<32u;++i) {
            const unsigned value=data[bytes+i];
            if(hex[i*2]!=digits[value>>4] || hex[i*2+1]!=digits[value&15u])return false;
        }
        uint32_t header[7]{};
        memcpy(header,data.data(),sizeof(header));
        const unsigned n=header[2],veil=header[4];
        solid=header[3];width=header[5];height=header[6];
        uniform=memcmp(data.data(),"WCV2",4)==0;
        const size_t joint_bytes=uniform?sizeof(joints):2u*sizeof(joints[0]);
        const size_t prefix=sizeof(header)+joint_bytes;
        const bool card_model=uniform && (id<2u || id==4u || id==5u);
        const unsigned veil_limit=card_model?RecvxNativeCnkIndexedBatch::max_card_indices:1023u;
        if((!uniform && memcmp(data.data(),"WCV1",4)) || header[1]!=id || !n || n>65535u ||
           !solid || solid>98304u || solid%3u || veil>veil_limit || veil%3u ||
           width!=1536u || !height || height>2048u ||
           bytes!=prefix+n*sizeof(Vertex)+(solid+veil)*sizeof(uint16_t)+width*height*4u)return false;
        memcpy(joints+(uniform?0:22),data.data()+sizeof(header),joint_bytes);
        for(const auto &joint:joints)for(float x:joint)if(!(std::abs(x)<32.0f))return false;
        const uint8_t *cursor=data.data()+prefix;
        vertices.resize(n);
        memcpy(vertices.data(),cursor,n*sizeof(Vertex));cursor+=n*sizeof(Vertex);
        nose={};
        for(const auto &v:vertices) {
            unsigned total=0;
            for(unsigned k=0;k<6u;++k) {
                if(v.bone[k]>=24u || (k && v.weight[k] && !v.weight[k-1]))return false;
                total+=v.weight[k];
            }
            if(total!=65535u)return false;
            if(v.eye && (id>=2u || v.eye>2u || v.bone[0]!=5u || v.weight[0]!=65535u))return false;
            for(float x:v.position)if(!(std::abs(x)<32.0f))return false;
            for(float x:v.normal)if(!(std::abs(x)<1.01f))return false;
            for(float x:v.uv)if(!(x>=0 && x<=1))return false;
            if(uniform && v.bone[0]==5u && !v.eye)
                nose.include(v.position[0]-joints[5][0],v.position[1]-joints[5][1],v.position[2]-joints[5][2]);
        }
        indices.resize(solid+veil);
        memcpy(indices.data(),cursor,indices.size()*sizeof(uint16_t));cursor+=indices.size()*sizeof(uint16_t);
        for(uint16_t i:indices)if(i>=n)return false;
        if(validate_only)return true;
        for(unsigned start=0;start<solid;) {
            const unsigned size=std::min(solid-start,RECVX_ROOM_GEOMETRY_MAX_INDICES);
            if(!opaque.emplace_back().prepare(n,indices.data()+start,size))return false;
            start+=size;
        }
        // Large Claire and Steve hair batches share the view-sorted card path.
        if(veil>1023u && !cards.prepare(n,indices.data()+solid,veil))return false;
        pixels.assign(cursor,cursor+width*height*4u);
        return true;
    }
};
Model models[slots];

unsigned model_id(Role role,unsigned variant) {
    if(role>=None || !variant || variant>(role<Alfred?2u:1u))return slots;
    return first[role]+variant-1u;
}
unsigned model_id(Role role) {
    return role<None?model_id(role,selected.variant[role]):slots;
}
bool rig(const RecvxRoomSkinView *skin,unsigned nodes) {
    if(!skin || !((skin->node_count==22u && nodes==22u) ||
        (skin->node_count==27u && (nodes==27u || nodes==31u))))return false;
    for(const auto &group:skin->groups)if(group.owner_node==1u && group.vertex_count)return true;
    return false;
}
}

bool imported(Role role,unsigned variant) {
    const unsigned id=model_id(role,variant);
    if(id>=slots)return false;
    // Files are immutable for a process, just like the DC packs. Reuse a
    // completed model read, but never treat an upload error as a missing disc.
    enum class File { Unknown, Missing, Ready };
    static File checked[slots]{};
    auto &state=checked[id];
    if(state==File::Unknown) {
        if(!models[id].pixels.empty())state=File::Ready;
        else {
            try {
                Model scratch;
                state=scratch.load(id,true)?File::Ready:File::Missing;
            } catch(...) {state=File::Missing;}
        }
    }
    return state==File::Ready;
}

bool Selection::parse(const wchar_t *key,const wchar_t *value) {
    if(!wcscmp(key,L"--wii-cast")) {
        const unsigned preset=!_wcsicmp(value,L"off")?0u:!_wcsicmp(value,L"on")?1u:
            !_wcsicmp(value,L"alt")?2u:3u;
        if(preset>2u)return false;
        for(unsigned i=0;i<None;++i)variant[i]=i<Alfred?preset:unsigned(preset!=0);
        return true;
    }
    constexpr const wchar_t *keys[]={L"--wii-claire",L"--wii-chris",L"--wii-steve",
        L"--wii-alfred",L"--wii-alexia",L"--wii-alexia-form"};
    for(unsigned i=0;i<None;++i)if(!wcscmp(key,keys[i])) {
        if(*value<L'0' || *value>(i<Alfred?L'2':L'1') || value[1])return false;
        variant[i]=static_cast<unsigned>(*value-L'0');
        return true;
    }
    return false;
}

void select(const Selection &choices) {
    selected=choices;
    enabled=false;
    for(unsigned v:choices.variant)if(v)enabled=true;
}

static Role appearance_role(RecvxPlayerAppearance choice) {
    switch(choice) {
    case RECVX_PLAYER_APPEARANCE_CLAIRE:return Claire;
    case RECVX_PLAYER_APPEARANCE_CHRIS:return Chris;
    case RECVX_PLAYER_APPEARANCE_STEVE:return Steve;
    case RECVX_PLAYER_APPEARANCE_ALFRED:return Alfred;
    case RECVX_PLAYER_APPEARANCE_ALEXIA_DRESS:return Dress;
    case RECVX_PLAYER_APPEARANCE_ALEXIA_FIRST_FORM:return FirstForm;
    default:return None;
    }
}
Role live() { return appearance_role(recvx_monitor_live_appearance()); }

Role actor(unsigned id,bool cinematic) {
    if(const auto *npc=recvx::story_cast::Session::find(id))return appearance_role(npc->choice);
    if(cinematic)return live();
    switch(id) {
    case 91:return Claire;
    case 42:case 92:return Chris;
    case 43:case 93:return Steve;
    case 44:case 94:case 96:return Alfred;
    case 95:return Dress;
    case 12:return FirstForm;
    default:return None;
    }
}

static bool available(recvx::QuadRenderer &renderer,Role role) {
    const unsigned id=model_id(role);
    if(id>=slots)return false;
    auto &model=models[id];
    if(!model.attempted) {
        model.attempted=true;
        try {
            if(!model.load(id))model.pixels.clear();
        } catch(...) {model.pixels.clear();}
        if(model.pixels.empty()) {
            fprintf(stderr,"Optional Wii model unavailable: %ls.wcv (using installed appearance)\n",names[id]);
            return false;
        }
        fprintf(stderr,"Optional Wii model loaded: %ls.wcv vertices=%zu indices=%zu format=WCV%u\n",
            names[id],model.vertices.size(),model.indices.size(),model.uniform?2u:1u);
    }
    if(model.pixels.empty())return false;
    const unsigned slot=recvx::QuadRenderer::darkside_slot+id;
    if(renderer.texture_available(slot))return true;
    try {
        if(renderer.texture_slot(slot,model.width,model.height,model.pixels.data(),model.pixels.size()))return true;
    } catch(const std::bad_alloc &) {}
    // Do not retry partway through this character's queued attachments.
    model.pixels.clear();
    fprintf(stderr,"Optional Wii texture unavailable: %ls.wcv (using installed appearance)\n",names[id]);
    return false;
}

bool player_parts(recvx::QuadRenderer &renderer) {
    if(!enabled)return false;
    const auto role=live();
    if(model_id(role)>=slots)return false;
    const auto *player=recvx_monitor_player_resource();
    const auto *room=recvx_monitor_room_runtime();
    RecvxHunterDecapitationView cut{};
    if(!room || !player || !player->model_count ||
       recvx_room_actor_graph_hunter_decapitation(room,&cut))return false;
    const auto &body=player->appearance_data?player->appearance:player->models[0];
    return rig(body.skin,body.model.object_count) && available(renderer,role);
}

float lamp_offset(recvx::QuadRenderer &renderer) {
    if(!enabled)return 0.0f;
    const unsigned id=model_id(live());
    // The lamp is prepared before model submission. Never load or upload
    // assets from this pass. Use the stock mount until the skin is resident.
    if(id>=slots || !models[id].uniform || models[id].pixels.empty() ||
       !renderer.texture_available(recvx::QuadRenderer::darkside_slot+id) ||
       !player_parts(renderer))return 0.0f;
    // measure_chest.py, same 21 rays at drop 0.67, plus the 0.18 strap.
    constexpr float depth[]={1.25f,1.35f,1.56f,1.75f,1.43f,1.27f,1.09f,1.16f,1.33f};
    static_assert(sizeof(depth)/sizeof(*depth)==slots);
    return depth[id];
}

// A hand or ponytail can precede its parent in the draw queue. Resolve the
// same installed appearance from this generation, never last frame's draw.
bool actor_parts(recvx::QuadRenderer &renderer,const RecvxRoomRuntimeView &room,unsigned slot) {
    if(!enabled || slot>=room.enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
       room.enemy_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES)return false;
    const auto &state=room.actor_state[slot];
    const int cinematic=recvx_monitor_cinematic_player(state.id,nullptr,nullptr);
    const auto role=actor(state.id,cinematic>0);
    if(cinematic<0 || model_id(role)>=slots || (state.id==12u && state.model_number!=0u))return false;
    const auto *npc=recvx::story_cast::Session::find(state.id);
    if(!(npc && state.id==12u) && recvx_room_actor_graph_morph_active(&room,slot))return false;
    if(cinematic || npc) {
        const auto *player=npc?npc->resource.get():recvx_monitor_player_resource();
        if(!player || !player->model_count)return false;
        const auto &body=player->appearance_data || player->cinematic_data?player->appearance:player->models[0];
        return rig(body.skin,body.model.object_count) && available(renderer,role);
    }
    for(unsigned i=0;i<room.enemy_count;++i)if(room.enemy_pool_slot[i]==slot) {
        const auto &record=room.enemy_models[i];
        // RM9180 uses the wounded Alfred (96, version 1).
        if((state.id==96u && room.enemies[i].model_version!=0u) ||
           state.model_number>=record.model_count || state.model_number>=RECVX_ROOM_ENEMY_MAX_MODELS)
            return false;
        const auto &body=record.models[state.model_number];
        const bool mask=body.mask_control && body.mask_control->initialized;
        if(mask && !body.face_hierarchy)return false;
        const unsigned nodes=mask?body.face_hierarchy->count:body.object_count;
        return rig(body.skin,nodes) && available(renderer,role);
    }
    return false;
}

// WCV2 hands are rigid. Read the existing attachment owners once per draw,
// including the displayed actor's slot, never the last character submitted.
enum class Grip { Free, Point, Lighter, Pistol, ScenePistol, Other };
struct HandFit {
    bool valid=false;
    float shift[3]{};
};
struct Hands {
    Grip right=Grip::Free;
    bool left=false;
    HandFit fit[2]{};
    bool support=false;
};

// Compare wrist-local palm centers with the hidden retail equipment hand.
// A muzzle, magazine or flame is never part of the reference mesh.
static HandFit hand_fit(unsigned id,unsigned side,const RecvxWeaponHand &hand) {
    static constexpr float palms[slots][2][3]={
        {{0.70f,-0.16f,0.00f},{-0.74f,-0.15f,-0.11f}},
        {{0.72f,-0.13f,-0.01f},{-0.74f,-0.11f,-0.12f}},
        {{0.91f,-0.19f,-0.08f},{-0.96f,-0.25f,-0.09f}},
        {{0.93f,-0.20f,-0.08f},{-0.98f,-0.26f,-0.09f}},
        {{0.87f,-0.18f,-0.08f},{-0.80f,-0.20f,-0.08f}},
        {{0.87f,-0.18f,-0.08f},{-0.80f,-0.20f,-0.08f}},
        {{0.88f,0.03f,-0.09f},{-0.88f,0.04f,-0.08f}},
        {{0.86f,0.03f,-0.09f},{-0.86f,0.04f,-0.08f}},
        {{1.02f,0.04f,-0.12f},{-1.02f,0.04f,-0.12f}}
    };
    if(!hand.geometry || !hand.model.object_count)return {};
    const auto &mesh=hand.geometry[0];
    if(!mesh.vertex_count || mesh.vertex_count>RECVX_ROOM_GEOMETRY_MAX_VERTICES)return {};
    float center[3]{};
    for(unsigned i=0;i<mesh.vertex_count;++i) {
        const auto &v=mesh.vertices[i];
        center[0]+=v.x;center[1]+=v.y;center[2]+=v.z;
    }
    HandFit result{};
    for(unsigned k=0;k<3u;++k) {
        const float delta=center[k]/float(mesh.vertex_count)-palms[id][side][k];
        if(!std::isfinite(delta) || std::abs(delta)>0.42f)return {};
        result.shift[k]=std::clamp(delta,-0.23f,0.23f);
    }
    result.valid=true;
    return result;
}

static Hands hand_pose(const RecvxRoomRuntimeView &room,unsigned slot,bool stored,unsigned id) {
    const bool player=slot==UINT32_MAX;
    if(!player && (slot>=room.enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES))
        return {Grip::Other,true};
    const unsigned wrist=!player && room.actor_state[slot].id>90u?18u:9u;
    if(room.object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)return {Grip::Other,true};
    // Frozen draws retain their actual enqueue lists. A hidden linked
    // gesture from an earlier beat may still have a valid parent.
    unsigned entries[96]{},used=0;
    bool equipment[2]{};
    if(stored)for(unsigned group=0;group<3u;++group) {
        unsigned count=0;
        if(recvx_room_object_list_count(&room,group,&count) || count>32u)return {Grip::Other,true};
        for(unsigned ordinal=0;ordinal<count;++ordinal) {
            unsigned index=0;
            if(recvx_room_object_list_index(&room,group,ordinal,&index))return {Grip::Other,true};
            if(index<2u)equipment[index]=true;
            else if(index>=4u)entries[used++]=index;
        }
    }
    Hands result{};
    if(const auto *state=recvx_monitor_player_weapon_state()) {
        if(state->control_failed)return {Grip::Other,true};
        for(unsigned i=0;i<2u;++i) {
            const auto &obj=state->hands[i];
            if(stored?!equipment[i]:(!(obj.flags&1u) || (obj.model_flags&1u)))continue;
            if(!(obj.flags&0x80u) || obj.object_room || !obj.hand ||
               obj.player!=recvx_monitor_player_resource() || obj.link_node!=wrist+i*4u)continue;
            if(player ? obj.enemy_room!=nullptr : obj.enemy_room!=&room || obj.enemy_slot!=slot ||
               !obj.enemy_identity_valid ||
               !recvx_room_actor_graph_link_parent_valid(&room,obj.enemy_identity,slot))continue;
            const unsigned nodes=obj.hand->model.object_count;
            const unsigned weapon=state->installed_weapon;
            if(player && weapon>=3u && weapon<=22u && (nodes>1u || (i && weapon>=10u && weapon<=20u)))
                result.fit[i]=hand_fit(id,i,*obj.hand);
            if(i)result.left=nodes>1u;
            else if(weapon==1u && nodes==4u)result.right=Grip::Lighter;
            else if(weapon>=3u && weapon<=6u && nodes>1u)result.right=Grip::Pistol;
            else if(state->installed_weapon || nodes>1u)result.right=Grip::Other;
        }
    }
    result.support=result.fit[0].valid && result.fit[1].valid && !result.left;
    for(unsigned pos=stored?0u:4u;pos<(stored?used:room.object_count);++pos) {
        const unsigned i=stored?entries[pos]:pos;
        const auto &obj=room.object_state[i];
        if(!stored && (!(obj.flags&1u) || (obj.model_flags&1u)))continue;
        if(!(obj.flags&0x80u) || !obj.link_valid ||
           (obj.link_node!=wrist && obj.link_node!=wrist+4u))continue;
        if(player) {
            if(obj.link_parent_kind!=RECVX_ROOM_LINK_PLAYER)continue;
        } else {
            const unsigned parent=!obj.link_parent_index && obj.linked_enemy_slot!=UINT32_MAX?
                obj.linked_enemy_slot:obj.link_parent_index;
            if(obj.link_parent_kind!=RECVX_ROOM_LINK_ENEMY || parent!=slot ||
               !recvx_room_actor_graph_link_parent_valid(&room,obj.link_enemy_identity,slot))continue;
        }
        const auto &part=room.objects[i];
        // Steve's 1100 is a deliberate point. 1088/1093 are relaxed.
        if(part.model_object_count==1u && part.id==1100u && obj.link_node==wrist &&
           result.right==Grip::Free)result.right=Grip::Point;
        if(part.model_object_count<=1u)continue;
        result.support=false;
        if(obj.link_node!=wrist) {result.left=true;result.fit[1]={};continue;}
        result.fit[0]={};
        if(part.id==1012u && part.model_object_count==4u)result.right=Grip::Lighter;
        else if(part.id==1032u && part.model_object_count==3u)result.right=Grip::ScenePistol;
        else result.right=Grip::Other;
    }
    return result;
}

static float smooth_hand(float t) {
    t=std::clamp(t,0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}

static void turn_digit(float &u,float &v,float &nu,float &nv,float cu,float cv,float degrees) {
    const float angle=degrees*0.01745329252f;
    const float c=std::cos(angle),s=std::sin(angle),du=u-cu,dv=v-cv,old=nu;
    u=cu+c*du-s*dv;v=cv+s*du+c*dv;
    nu=c*old-s*nv;nv=s*old+c*nv;
}

// WCV2 folds the open finger chains of PAF1, PAX1 and EAX1 into each
// wrist. Use their bind offsets and scales to share PAF1 joint pivots.
static void curl_grip(unsigned id,bool left,float &x,float &y,float &z,float &nx,float &ny,float &nz) {
    const bool form=id==first[FirstForm];
    const float scale=form?1.01138f:(id==first[Dress]?1.00433f:1.0f);
    const float sign=left?-1.0f:1.0f;
    const float base=form?0.100f:0.0f,depth=form?-0.025f:0.0f;
    const float along=(sign*x-base)/scale;
    if(along<=0.18f)return;
    const float across=(z-depth)/scale;
    float u=along,nu=sign*nx;
    if(across<-0.40f) {
        // Oppose the thumb in the palm plane. Its left pivots sit closer to the wrist.
        const float offset=left?0.014f:0.0f;
        const float reach=along+offset;
        if(reach<=0.36f)return;
        float w=across;
        turn_digit(u,w,nu,nz,0.668f-offset,left?-0.547f:-0.557f,18.0f*smooth_hand((reach-0.60f)/0.14f));
        turn_digit(u,w,nu,nz,0.434f-offset,left?-0.458f:-0.467f,25.0f*smooth_hand((reach-0.36f)/0.15f));
        z=depth+scale*w;
    } else {
        // Classify once in bind space. The middle and ring fingers nearly
        // touch at their staggered middle knuckles. Bend tip to root.
        float v=y/scale;
        if(along>0.56f) {
            struct Chain { float root,middle,tip,height; };
            const bool trigger=across<-0.187f;
            const bool middle=across<-0.007f || (across<0.0f && along>1.01f);
            const Chain finger=trigger?Chain{0.718f,0.972f,1.223f,0.086f}:
                middle?Chain{0.743f,1.040f,1.286f,0.121f}:
                across<0.185f?Chain{0.703f,0.984f,1.230f,0.095f}:
                Chain{0.658f,left?0.895f:0.907f,left?1.099f:1.122f,0.054f};
            const auto bend_joint=[&](float pivot,float degrees) {
                const float weight=smooth_hand((along-pivot+0.10f)/0.20f);
                if(weight>0.0f)turn_digit(u,v,nu,ny,pivot,finger.height,-degrees*weight);
            };
            bend_joint(finger.tip,trigger?25.0f:48.0f);
            bend_joint(finger.middle,trigger?20.0f:75.0f);
            bend_joint(finger.root,trigger?3.0f:7.0f);
        }
        // Keep the palm outside the grip. Fade out at the thumb web and wrist.
        const float web=smooth_hand((across+0.40f)/0.12f);
        const float palm=smooth_hand((along-0.18f)/0.59f)*(web+(1.0f-web)*smooth_hand((along-0.48f)/0.21f));
        u+=0.17f*palm;
        y=scale*(v+0.15f*palm);
    }
    x=sign*(base+scale*u);
    nx=sign*nu;
}

// Only fit an active grip or an explicit gesture. The free hand keeps
// its imported bind vertices and normals, including the base of the glove.
static void fingers(unsigned id,unsigned joint,const Hands &pose,float support_weight,
    float &x,float &y,float &z,float &nx,float &ny,float &nz) {
    const auto bend=[&](float cx,float cy,float degrees) {
        turn_digit(x,y,nx,ny,cx,cy,degrees);
    };
    const bool left=joint==13u;
    const HandFit &fit=pose.fit[left?1:0];
    if(fit.valid && (left?pose.left || pose.support:!(id<2u && pose.right==Grip::Pistol))) {
        const float t=smooth_hand(((left?-x:x)+0.03f)/0.76f);
        // A long gun's support hand does not hold a second grip.
        if((!left || pose.left) && (id==first[Alfred] || id==first[Dress] || id==first[FirstForm]))
            curl_grip(id,left,x,y,z,nx,ny,nz);
        x+=t*fit.shift[0];y+=t*fit.shift[1];z+=t*fit.shift[2];
        if(id<2u && !pose.support && (left?-x:x)>1.08f) {
            const float sign=left?-1.0f:1.0f;
            bend(sign*1.18f,-0.06f,-sign*27.0f*smooth_hand((sign*x-1.08f)/0.17f));
        }
        return;
    }
    if(left) {
        if(support_weight<=0.0f)return;
        const float spread=smooth_hand((-x-0.52f)/0.34f)*smooth_hand((z+0.54f)/0.16f);
        const float support=support_weight*smooth_hand((-z-0.32f)/0.24f);
        // On a close two-handed pistol grip the original Wii thumb
        // points below the grip. Fold it around the opposite palm.
        if(support>0.0f) {
            const float c=std::cos(support),s=std::sin(support);
            const float dx=x+0.29f,dz=z+0.35f,old=nx;
            x+=dx*(c-1.0f)+dz*s;
            z+=dz*(c-1.0f)-dx*s;
            y+=0.125f*support;
            nx=c*old+s*nz;nz=c*nz-s*old;
        }
        if(spread>0.0f) {
            const float wrap=spread*support_weight;
            bend(-0.66f,-0.05f,7.0f*wrap);
            z+=0.20f*wrap;
        }
        return;
    }
    const float along=x;
    const bool lighter=pose.right==Grip::Lighter;
    if(pose.right==Grip::Point && id>=4u && id<6u && x>1.01f && z<-0.21f &&
       (x>1.20f || y>-0.34f)) {
        bend(1.34f,-0.09f,21.0f*smooth_hand((along-1.25f)/0.18f));
        bend(1.06f,0.04f,31.0f*smooth_hand((along-0.97f)/0.18f));
    } else if(id<2u && lighter && x>0.81f && z<-0.125f && (x>1.18f-0.14f || y>-0.28f)) {
        bend(1.18f,-0.06f,-1.20f*44.0f*smooth_hand((along-1.18f+0.09f)/0.18f));
        bend(0.88f,0.0f,-1.20f*34.0f*smooth_hand((along-0.88f+0.09f)/0.18f));
    }
    // SYSTEM 21 and 23 have different handle centers. Move the glove,
    // never the original prop, flame, muzzle or wrist attachment.
    const bool scene=pose.right==Grip::ScenePistol;
    if(id<2u && (lighter || scene || pose.right==Grip::Pistol)) {
        const float t=smooth_hand((along+0.08f)/0.83f);
        if(!lighter && along>1.08f)bend(1.18f,-0.06f,-27.0f*smooth_hand((along-1.08f)/0.17f));
        x+=t*(lighter?0.175f:(scene?0.25f:0.20f));
        y+=t*(lighter?0.158f:0.14f);
        z+=t*(lighter?-0.125f:(scene?-0.035f:0.025f));
    }
}

// The mask may be submitted before the body. Both read the same sampled
// chain, including animated translations, up to the last requested joint.
static void project_bind(const Model &model,const float *const *matrix,const float *const *origin,
    unsigned count,float (*posed)[16])
{
    constexpr unsigned parent[]={0,0,1,2,3,4,3,6,7,8,3,10,11,12,1,14,15,16,1,18,19,20};
    const auto bind=model.joints;
    for(unsigned j=0;j<count;++j) {
        std::copy_n(matrix[j],16,posed[j]);
        if(!j)continue;
        const unsigned root=parent[j];
        for(unsigned a=0;a<3u;++a) {
            posed[j][12+a]+=posed[root][12+a]-matrix[root][12+a];
            for(unsigned k=0;k<3u;++k) {
                const float delta=(bind[j][k]-bind[root][k])-(origin[j][k]-origin[root][k]);
                posed[j][12+a]+=matrix[root][4*k+a]*delta;
            }
        }
    }
}

static bool mask_head(const RecvxRoomSkinView &skin,const RecvxRoomObjectWork *work,
                      float (&head)[16],MaskLandmark &nose)
{
    const unsigned id=model_id(live());
    if(id>=slots || models[id].pixels.empty())return false;
    const auto &model=models[id];
    if(model.uniform) {
        const float *matrices[6]{},*origins[6]{};
        float posed[6][16]{};
        for(unsigned j=0;j<6u;++j) {
            matrices[j]=work[j].matrix;
            origins[j]=skin.origins[j];
        }
        project_bind(model,matrices,origins,6u,posed);
        std::copy_n(posed[5],16u,head);
        nose=model.nose;
    } else {
        // WCV1 borrows the currently installed PS2 bind origins.
        std::copy_n(work[5].matrix,16u,head);
        const auto *origin=skin.origins[5];
        for(const auto &v:model.vertices)if(v.bone[0]==5u && !v.eye)
            nose.include(v.position[0]-origin[0],v.position[1]-origin[1],v.position[2]-origin[2]);
    }
    return true;
}

static bool pose_model(const Model &model,unsigned id,const RecvxRoomSkinView &skin,
    const RecvxRoomObjectWork *work,unsigned count,const RecvxRoomDisplayedFace *face,const Hands &hands,
    const RecvxRoomCameraView &camera,const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    std::vector<recvx::RoomVertex> &points,SteveDraw *alignment)
{
    const float *matrix[26]{},*origin[26]{};
    for(unsigned b=0;b<22u;++b) {
        matrix[b]=work[b<6u?b:b+count-22u].matrix;
        origin[b]=skin.origins[b<6u?b:b+skin.node_count-22u];
    }
    // Reuse the sampled world bases, including non-rest translations.
    // Transport each difference in bind offsets in the parent's frame.
    // This is presentation-only: the original work still owns attachments.
    float posed[22][16]{};
    if(model.uniform) {
        const auto bind=model.joints;
        project_bind(model,matrix,origin,22u,posed);
        // Distribute reach error over both links. Keep the original wrist
        // contact and the foot/toe placement relative to the scaled sole.
        for(unsigned start:{7u,11u,14u,18u}) {
            const unsigned end=start+2u;
            for(unsigned a=0;a<3u;++a) {
                float contact=matrix[end][12+a];
                if(start>=14u) {
                    contact+=matrix[end][4+a]*(bind[end][1]-origin[end][1]);
                    const unsigned toe=end+1u;
                    posed[toe][12+a]=matrix[toe][12+a]+matrix[toe][4+a]*(bind[toe][1]-origin[toe][1]);
                }
                posed[start+1u][12+a]+=0.5f*(contact-posed[end][12+a]);
                posed[end][12+a]=contact;
            }
        }
        for(unsigned j=0;j<22u;++j) {
            matrix[j]=posed[j];
            origin[j]=bind[j];
        }
    }
    float support_weight=0.0f;
    float reach[2][3]{},lengths[2]{};
    if(model.uniform) {
        // Only Claire's fitted pistol grips have a support hand. Fade
        // directly to the authored hand as the wrists move apart.
        if(id<2u && !hands.left && (hands.right==Grip::Pistol || hands.right==Grip::ScenePistol)) {
            float distance2=0.0f;
            for(unsigned a=0;a<3u;++a) {
                const float diff=matrix[9][12+a]-matrix[13][12+a];
                distance2+=diff*diff;
            }
            support_weight=1.0f-smooth_hand((std::sqrt(distance2)-0.75f)/0.85f);
        }
        for(unsigned side=0;side<2u;++side) {
            const unsigned hand=9u+side*4u;
            const auto *arm=matrix[hand-1u];
            const auto *joint=origin[hand];
            const auto *elbow=origin[hand-1u];
            lengths[side]=std::abs(joint[0]-elbow[0]);
            // The hand and sleeve have separate, rigid rings. Transport
            // the sleeve end to the solved wrist, allowing a small overlap.
            for(unsigned a=0;a<3u;++a) {
                const float inset=(id>=7u?0.13f:0.065f)*(side?-1.0f:1.0f);
                float delta=matrix[hand][12+a]-arm[12+a]+inset*arm[a];
                for(unsigned k=0;k<3u;++k)delta-=arm[4*k+a]*(joint[k]-elbow[k]);
                reach[side][a]=delta;
            }
        }
    }
    // No additional wrist blending on a free hand. Keep the sleeve
    // correction on the forearm, independent of the hand pose.
    const float right_fit=id<6u && hands.right==Grip::Free?0.0f:1.0f;
    const float left_fit=id<6u && !hands.left && hands.right!=Grip::Other?support_weight:1.0f;
    // Jaw and mabuta both turn down about -X in native coordinates.
    // Use the displayed substep, never the next live MASK sample.
    float rotations[2][16]{};
    const float *params=face && face->valid?face->parameters.values:nullptr;
    const float degrees[]={params?params[32]:0.0f,params?
        std::clamp(std::max(params[8],params[9])/0.8f,0.0f,1.0f)*30.4f:0.0f};
    for(unsigned j=0;j<2u;++j) {
        const auto *head=matrix[5];
        const auto *pivot=model.joints[22+j];
        float *m=rotations[j];
        const float angle=degrees[j]*0.01745329252f;
        const float c=std::cos(angle),s=std::sin(angle);
        for(unsigned a=0;a<3;++a) {
            m[a]=head[a];
            m[a+4]=c*head[a+4]-s*head[a+8];
            m[a+8]=s*head[a+4]+c*head[a+8];
            m[a+12]=head[a+12];
            for(unsigned k=0;k<3;++k)m[a+12]+=head[a+4*k]*(pivot[k]-origin[5][k]);
        }
        matrix[22+j]=m;origin[22+j]=pivot;
    }
    // The displayed MASK eye vector is head-local (mask_eye_vectors).
    // Apply yaw then local pitch around the two SBDE08 bind centers.
    // Rigid Head weights remain authoritative for legacy WCVs and gameplay.
    float eye_matrix[2][16]{},eye_pivot[2][3]{};
    const bool gaze=id<2u && params && params[36]<-1.e-5f &&
        std::isfinite(params[34]) && std::isfinite(params[35]) && std::isfinite(params[36]);
    if(gaze) {
        constexpr float radians=0.01745329252f;
        const float yaw=std::clamp(std::atan2(-params[34],-params[36]),-15*radians,15*radians);
        const float pitch=std::clamp(std::atan2(params[35],std::hypot(params[34],params[36])),
            -10*radians,10*radians);
        const float cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
        const auto *head=matrix[5];
        for(unsigned j=0;j<2u;++j) {
            const auto *pivot=model.joints[24+j];
            if(!model.uniform) {
                eye_pivot[j][0]=(j?1.0f:-1.0f)*(id==0u?0.25780f:0.25881f);
                eye_pivot[j][1]=model.joints[23][1]-0.00089f;
                eye_pivot[j][2]=model.joints[23][2]-0.01055f;
                pivot=eye_pivot[j];
            }
            auto *m=eye_matrix[j];
            for(unsigned a=0;a<3u;++a) {
                const float z=sy*head[a]+cy*head[a+8];
                m[a]=cy*head[a]-sy*head[a+8];
                m[a+4]=cp*head[a+4]+sp*z;
                m[a+8]=cp*z-sp*head[a+4];
                m[a+12]=head[a+12];
                for(unsigned k=0;k<3u;++k)m[a+12]+=head[a+4*k]*(pivot[k]-origin[5][k]);
            }
            matrix[24+j]=m;origin[24+j]=pivot;
        }
    }
    points.resize(model.vertices.size());
    const auto *const bind_vertices=model.vertices.data();
    auto *const posed_vertices=points.data();
    const size_t point_count=points.size();
    const float *vp=camera.view_projection;
    for(size_t i=0;i<point_count;++i) {
        const auto &v=bind_vertices[i];
        float p[3]{},n[3]{};
        // 导入时已核六项权重和为 65535。单骨骼满权重直接用当帧矩阵，
        // 眼球、前臂和手腕仍由下方的注视、袖口和握持逻辑处理。
        const unsigned primary_bone=v.bone[0];
        if(model.uniform && v.weight[0]==65535u && !v.eye &&
           primary_bone!=8u && primary_bone!=9u && primary_bone!=12u && primary_bone!=13u) {
            const float *m=matrix[primary_bone],*o=origin[primary_bone];
            const float x=v.position[0]-o[0],y=v.position[1]-o[1],z=v.position[2]-o[2];
            const float nx=v.normal[0],ny=v.normal[1],nz=v.normal[2];
            // 保留从正零开始的累加和各轴的运算顺序。
            for(unsigned a=0;a<3;++a) {
                p[a]+=m[a]*x+m[a+4]*y+m[a+8]*z+m[a+12];
                n[a]+=m[a]*nx+m[a+4]*ny+m[a+8]*nz;
            }
        } else for(unsigned k=0;k<6u && v.weight[k];++k) {
            const unsigned b=gaze && v.eye?23u+v.eye:v.bone[k];
            const float *m=matrix[b],*o=origin[b];
            const float w=float(v.weight[k])/65535.0f;
            float x=v.position[0]-o[0],y=v.position[1]-o[1],z=v.position[2]-o[2];
            float nx=v.normal[0],ny=v.normal[1],nz=v.normal[2];
            if(model.uniform && (b==8u || b==12u)) {
                const unsigned side=b==8u?0u:1u;
                const float length=lengths[side];
                if(length>0.5f) {
                    const float d=(v.position[0]-origin[b+1u][0])*(side?-1.0f:1.0f);
                    const float t=w*smooth_hand((d/length+0.95f)/0.72f);
                    for(unsigned a=0;a<3u;++a)p[a]+=t*reach[side][a];
                }
            } else if(model.uniform && (b==9u || b==13u)) {
                const float grip=b==9u?right_fit:left_fit;
                if(grip>0.0f && (id<6u || hands.fit[b==9u?0:1].valid))fingers(id,b,hands,support_weight,x,y,z,nx,ny,nz);
                // Both rotations share the original wrist origin.
                const float t=w*grip*(1.0f-smooth_hand(((b==9u?x:-x)+0.24f)/0.68f));
                if(t>0.0f)for(unsigned a=0;a<3u;++a) {
                    const float *arm=matrix[b-1u];
                    const float dx=arm[a]-m[a],dy=arm[a+4]-m[a+4],dz=arm[a+8]-m[a+8];
                    p[a]+=t*(dx*x+dy*y+dz*z);
                    n[a]+=t*(dx*nx+dy*ny+dz*nz);
                }
            }
            for(unsigned a=0;a<3;++a) {
                p[a]+=w*(m[a]*x+m[a+4]*y+m[a+8]*z+m[a+12]);
                n[a]+=w*(m[a]*nx+m[a+4]*ny+m[a+8]*nz);
            }
        }
        const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        if(!std::isfinite(length) || !std::isfinite(p[0]) || !std::isfinite(p[1]) ||
           !std::isfinite(p[2]))return false;
        const float scale=length>1.e-6f?1.0f/length:1.0f;
        posed_vertices[i]={p[0],p[1],p[2],n[0]*scale,n[1]*scale,n[2]*scale,v.uv[0],v.uv[1]};
        const float depth=p[0]*vp[3]+p[1]*vp[7]+p[2]*vp[11]+vp[15];
        if(recvx_room_fog_sample(fog_state,depth,fog.enabled,&posed_vertices[i].fog,nullptr,0))return false;
    }

    if(alignment) {
        alignment->waist=steve_point(matrix[2]+12);
        alignment->up=steve_unit(steve_point(matrix[5]+12)-alignment->waist,alignment->up);
        const auto across=steve_point(matrix[7]+12)-steve_point(matrix[11]+12);
        alignment->side=steve_unit(across-alignment->up*steve_dot(across,alignment->up),alignment->side);
    }
    return true;
}

static bool draw_model(SteveMesh *cut,recvx::QuadRenderer &renderer,Role role,const RecvxRoomSkinView &skin,
    const RecvxRoomObjectWork *work,unsigned count,unsigned actor_slot,const RecvxRoomDisplayedFace *face,
    bool room_light,int32_t draw_type,const RecvxRoomCameraView &camera,const recvx::RoomFog &fog,
    const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view,Stats &stats) {
    const unsigned id=model_id(role);
    const auto *runtime=recvx_monitor_room_runtime();
    if(!runtime || !work || id>=slots || !rig(&skin,count))return false;
    const Model &model=models[id];
    if(model.pixels.empty())return false;
    static std::vector<recvx::RoomVertex> points,corners;
    const Hands hands=!cut && model.uniform && (id<6u || actor_slot==UINT32_MAX)?
        hand_pose(*runtime,actor_slot,renderer.source_ot_active(),id):Hands{};
    if(!pose_model(model,id,skin,work,count,face,hands,camera,fog,fog_state,points,
                   cut?&cut->draw:nullptr))return false;
    if(cut) {
        if(cut->held && !pose_model(model,id,skin,cut->held,count,face,hands,camera,fog,fog_state,
                                    cut->frozen,cut->draw.legs))return false;
        const float *pelvis=model.uniform?model.joints[2]:skin.origins[2];
        cut->bind.resize(points.size());
        float low=FLT_MAX;
        for(size_t i=0;i<points.size();++i) {
            const auto &v=model.vertices[i];
            unsigned primary=0;
            for(unsigned k=1;k<6u;++k)if(v.weight[k]>v.weight[primary])primary=k;
            const int bone=v.bone[primary];
            const int role_index=bone>=22?5:bone;
            cut->bind[i]=SteveDraw::bind_point(v.position[0]-pelvis[0],v.position[1]-pelvis[1],role_index);
            if(role_index>=14)low=std::min(low,(cut->held?cut->frozen:points)[i].y);
        }
        auto &owner=cut->draw;
        auto &legs=owner.legs?*owner.legs:owner;
        if(owner.state.kind==2u && low!=FLT_MAX)
            legs.leg_lift=(legs.ground.y+0.035f-low)*steve_ease((static_cast<float>(owner.state.age)-12.0f)/7.0f);
    }
    RecvxNativeCnkMaterial material{};
    material.texture_slot=static_cast<int>(recvx::QuadRenderer::darkside_slot+id);
    material.fog=&fog;material.alpha_depth_write=true;
    material.source_control_flags=room_light?0x2400u:0u;
    material.source_draw_type=draw_type;
    recvx::RoomLighting light{};
    const bool auxiliary=renderer.source_target_active() || view.full_heat_scope;
    if(auxiliary) {
        if(!recvx_native_auxiliary_lighting(view.stage,camera,light))return false;
        material.camera_light=true;material.lighting_stage=view.stage;
    } else if(view.light.valid) {
        // Shared by the lit player and cast. Scale reflected RGB after
        // lighting saturation, preserving lamp hue, alpha and fog.
        std::fill_n(material.color,3,0.85f);
        const auto &room=runtime->state;
        if(!recvx_native_material_lighting(view.light,room,0xffffffffu,
            room_light?room.ambient_room:room.ambient_character,room_light?1.0f:0.5f,light))return false;
    }
    if(auxiliary || view.light.valid)material.lighting=&light;
    // 保留原批次边界。大批发片按当前视图排序，短透明条带仍进入原排序表。
    stats.vertices=static_cast<unsigned>(points.size());
    stats.indices=static_cast<unsigned>(model.indices.size());
    if(cut) {
        if(!cut->present(renderer,points,model.indices.data(),model.solid,false,camera,
                         fog_state,view,material,stats.batches))return false;
        const unsigned veil_count=stats.indices-model.solid;
        if(!veil_count)return true;
        material.sorted_cards=veil_count>1023u;
        return cut->present(renderer,points,model.indices.data()+model.solid,veil_count,true,camera,
                            fog_state,view,material,stats.batches);
    }
    for(const auto &part:model.opaque) {
        if(!part.present(renderer,points,camera,view,material))return false;
        ++stats.batches;
    }
    if(model.solid==stats.indices)return true;
    const unsigned size=stats.indices-model.solid;
    if(size>1023u) {
        material.sorted_cards=true;
        if(!model.cards.present(renderer,points,camera,view,material))return false;
        ++stats.batches;
        return true;
    }
    static auto mesh=std::make_unique<RecvxRoomGeometry>();
    mesh->batch_count=1;
    auto &batch=mesh->batches[0];
    batch.primitive_opcode=0x42u;batch.material_blend=0x25u;
    batch.diffuse_bgra=batch.ambient_bgra=0xffffffffu;
    if(size>RECVX_ROOM_GEOMETRY_MAX_INDICES)return false;
    corners.resize(size);
    auto *const alpha=corners.data();
    const auto *const veil=model.indices.data()+model.solid;
    for(unsigned i=0;i<size;++i)alpha[i]=points[veil[i]];
    batch.index_count=mesh->index_count=mesh->strip_corner_count=size;
    batch.strip_flags=0x1au;
    mesh->strip_record_count=mesh->strip_count=size/3u;
    for(unsigned j=0;j<size/3u;++j)mesh->strips[j]={3u*j,3u,3,0u};
    if(!recvx_native_cnk_packet_present(renderer,*mesh,0,corners.data(),size,camera,view,material))return false;
    ++stats.batches;
    return true;
}

bool draw(recvx::QuadRenderer &renderer,Role role,const RecvxRoomSkinView &skin,
    const RecvxRoomObjectWork *work,unsigned count,unsigned actor_slot,const RecvxRoomDisplayedFace *face,
    bool room_light,int32_t draw_type,const RecvxRoomCameraView &camera,const recvx::RoomFog &fog,
    const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view,Stats &stats) {
    return draw_model(nullptr,renderer,role,skin,work,count,actor_slot,face,room_light,draw_type,
                      camera,fog,fog_state,view,stats);
}
} // namespace darkside
