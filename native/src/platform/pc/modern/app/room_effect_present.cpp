#include "platform/pc/modern/app/room_effect_present.h"
#include "platform/pc/modern/app/cnk_packet_present.h"
#include "cnk_geometry.h"
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/screen_draw_host.h"
#include "versions/ps2/runtime/cnk_strip_host.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "platform/pc/modern/app/room_object_present.h"
#include "platform/pc/modern/app/model_texture_backend.h"
#include <memory>
#include <new>
#include "room_camera_framing.inc"
#include "versions/ps2/runtime/camera.h"

namespace {
using EffectFrameState=RecvxNativeRoomEffectPresenter::FrameState;
/* Authored BG93 packs two320x240 images in a512x512 atlas. Keep native
 * filtering inside the Antarctic cell; source UV writes/scroll remain untouched. */
void aircraft_background_texel_centres(const RecvxMonitorDrawViewContext &view,
    const RecvxEffect3DDraw &draw,recvx::RoomVertex (&vertices)[4])
{
    if(!view.valid || view.stage!=5u || view.room!=0u || view.room_case!=1u ||
       !view.event_camera_active || view.event_camera_number!=34u ||
       !draw.bg_opaque || draw.id!=93u || draw.texture_slot!=0u ||
       draw.uv[0][0]!=0.0f || draw.uv[1][0]!=0.625f ||
       draw.uv[0][1]!=0.5f || draw.uv[2][1]!=0.96875f)return;
    constexpr float inset=0.5f/512.0f;
    for(unsigned corner=0;corner<4u;++corner) {
        vertices[corner].u+=(corner&1u)?-inset:inset;
        vertices[corner].v+=(corner&2u)?-inset:inset;
    }
}

/* RM9090 events 0 and 7 place four finite, camera-facing BG cards behind
 * the aircraft, cockpit and hangar. Cover the main widescreen viewport with
 * those same cards, independently of each shot's animated position.
 * RM1001 event 0 looks up at the three aircraft against BG94 in EVC3. */
void cinematic_background_cover(recvx::QuadRenderer &renderer,
    const RecvxMonitorDrawViewContext &view,const RecvxEffect3DDraw &draw,
    recvx::RoomVertex (&vertices)[4])
{
    if(!view.valid || !view.event_camera_active || view.full_draw_serial ||
       view.mirror_phase || !draw.bg_opaque || !draw.world_space || draw.texture_slot!=0u)return;
    if(view.stage==9u && view.room==9u && view.room_case==0u) {
        if(!((draw.id==96u && draw.texture_stream==18u) ||
             (draw.id==97u && draw.texture_stream==19u)))return;
        switch(view.event_camera_number) {
        case 6u: case 28u: case 30u: case 42u: case 50u: case 52u: case 56u: break;
        default: return;
        }
    } else if(view.stage!=1u || view.room!=0u || view.room_case!=1u ||
              view.event_camera_number!=3u || draw.id!=94u || draw.texture_stream!=10u)return;

    float scale[2],shift[2];
    const bool clip_valid=renderer.source_ot_active()?renderer.source_ot_clip(scale,shift):
        renderer.source_effect_clip(scale,shift);
    if(!clip_valid || scale[0]>=1.0f)return;

    const float *vp=draw.source_view_projection;
    const auto project=[&](const recvx::RoomVertex &v,unsigned axis) {
        return v.x*vp[axis]+v.y*vp[axis+4]+v.z*vp[axis+8]+vp[axis+12];
    };
    float screen[4][2];
    for(unsigned corner=0;corner<4u;++corner) {
        const auto &v=vertices[corner];
        const float w=project(v,3);
        if(!std::isfinite(w) || w<=0.0f)return;
        for(unsigned axis=0;axis<2u;++axis) {
            screen[corner][axis]=project(v,axis)/w*scale[axis]+shift[axis];
            if(!std::isfinite(screen[corner][axis]))return;
        }
    }
    const float x=(screen[0][0]+screen[3][0])*0.5f;
    const float y=(screen[0][1]+screen[3][1])*0.5f;
    const unsigned outline[]={0,1,3,2,0};
    float zoom=1.0f;
    for(unsigned edge=0;edge<4u;++edge) {
        const auto &a=screen[outline[edge]], &b=screen[outline[edge+1u]];
        const float dx=b[0]-a[0],dy=b[1]-a[1];
        const float inside=dx*(y-a[1])-dy*(x-a[0]);
        if(inside==0.0f)return;
        const float center_offset=(dx*y-dy*x)/inside;
        if(center_offset>=1.0f)return; // Outside the source card by design.
        // Maximum over the four viewport corners, including for a rolled card.
        const float required=center_offset+(std::fabs(dx)+std::fabs(dy))/std::fabs(inside);
        zoom=std::fmax(zoom,required);
    }
    if(!std::isfinite(zoom) || zoom<=1.0f)return;

    const float cx=(vertices[0].x+vertices[3].x)*0.5f;
    const float cy=(vertices[0].y+vertices[3].y)*0.5f;
    const float cz=(vertices[0].z+vertices[3].z)*0.5f;
    /* All four corners share the card's camera depth. Scale about the
     * diagonal midpoint and overscan slightly to cover edge rounding. */
    const float cover=zoom*1.002f;
    for(auto &v:vertices) {
        v.x=cx+(v.x-cx)*cover;
        v.y=cy+(v.y-cy)*cover;
        v.z=cz+(v.z-cz)*cover;
    }
}

RecvxNativeRoomEffectPresenter::FrameBundle &effect_frame_active(RecvxNativeRoomEffectPresenter &owner)
{ return owner.mirror_building || owner.mirror_presenting?owner.mirror:owner.frame; }


int effect_frame_refuse(RecvxNativeRoomEffectPresenter &owner,const char *reason)
{
    const auto &v=effect_frame_active(owner).view;
    std::fprintf(stderr,"Native boundary failure: boundary=effect.frame.host caller=bhAllDrawModel "
        "stage=%u room=%u case=%u generation=%llu view_serial=%llu draw_serial=%llu "
        "frame=%d tick=%u task=%d script_pc=0x%x loop=%u/%u phase=%u reason=%s "
        "source_writes=retained leases=retained replay=refused\n",
        v.stage,v.room,v.room_case,static_cast<unsigned long long>(v.generation),
        static_cast<unsigned long long>(v.view_serial),static_cast<unsigned long long>(recvx_monitor_effect_packet_serial(&v)),
        v.frame,v.event_tick,v.task,v.script_pc,v.loop_now,v.loop_count,effect_frame_active(owner).present_phase,reason);
    effect_frame_active(owner).state=EffectFrameState::Failed;owner.frame.state=EffectFrameState::Failed;
    return -1;
}

void effect_frame_discard(RecvxNativeRoomEffectPresenter &owner)
{
    /* Per-frame replacement never retires the resident map or other caches. */
    auto &frame=owner.frame;
    frame.view={};frame.sample.reset();
    frame.leases.clear();frame.draws3d.clear();frame.draws2d.clear();frame.draws_crane.clear();
    frame.models[0].clear();frame.models[1].clear();
    frame.model_capture_phase=0;frame.model_present_phase=0;
    frame.present_phase=0;frame.state=EffectFrameState::Discarded;
    owner.mirror=RecvxNativeRoomEffectPresenter::FrameBundle{};
    owner.mirror_building=owner.mirror_presenting=false;
}

bool effect_frame_sample(RecvxNativeRoomEffectPresenter &owner)
{
    auto &frame=effect_frame_active(owner);
    if(frame.sample)return owner.renderer->scene_projection_pending(frame.sample);
    const auto &v=frame.view;
    const auto framing=recvx_native_room_camera_framing(v.stage,v.room,v.room_case,v.cut,
        v.event_camera_active!=0,v.event_camera_number,(v.game_flags & 0x40u) != 0, v.shoulder_view!=0);
    const recvx::QuadRenderer::SceneProjectionKey key{v.generation,
        recvx_native_room_camera_view_key(v.camera.cut_index,v.event_camera_active!=0,v.event_camera_number,
            (v.game_flags & 0x40u) != 0, v.shoulder_view!=0),framing};
    try {
        return owner.renderer->prepare_scene_projection(key,frame.sample);
    } catch(const std::bad_alloc &) {
        return false;
    }
}

int effect_frame_begin(void *context,const RecvxMonitorDrawViewContext *view)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    const auto state=owner.frame.state;
    if(!owner.renderer || !view || !view->generation || !view->view_serial ||
       !recvx_monitor_effect_packet_serial(view) || state==EffectFrameState::Building ||
       state==EffectFrameState::Presenting || state==EffectFrameState::Failed)
        return effect_frame_refuse(owner,"begin-owner-or-retained-attempt");
    if(owner.frame.view.generation && owner.frame.view.generation!=view->generation)
        return effect_frame_refuse(owner,"begin-generation-retirement");
    effect_frame_discard(owner);
    owner.frame.view=*view;
    owner.frame.state=EffectFrameState::Building;
    /* Allocate host storage before any original texture/W/Z side effects.
     * Reached services then append without allocation or exception escape. */
    try {
        owner.frame.leases.reserve(3u*RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.frame.draws3d.reserve(2u*RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.frame.draws2d.reserve(RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.frame.draws_crane.reserve(34u*RECVX_EFFECT_INSTANCE_CAPACITY);
    } catch(const std::bad_alloc &) {
        return effect_frame_refuse(owner,"begin-command-storage");
    }
    return 0;
}

/* Materialize at the reached source texture call. SYSTEM CLUT/bank may
 * change within a room, so generation/slot alone cannot key a reusable lease. */
bool effect_system_texture(recvx::QuadRenderer &renderer,uint32_t slot,recvx::TextureLease &lease)
{
    try {
        uint32_t width=0,height=0,global_index=0;
        RecvxTextureAddressMode address_mode=RECVX_TEXTURE_ADDRESS_CLAMP;
        if(!recvx_monitor_effect_texture_global_index(slot,&global_index) ||
           !recvx_monitor_effect_texture_address_mode(slot,&address_mode) ||
           !recvx_monitor_effect_texture(slot,nullptr,0,&width,&height) || !width || !height)return false;
        const uint64_t pixels=uint64_t(width)*height;
        std::vector<uint8_t> rgba;
        if(pixels>rgba.max_size()/4u)return false;
        rgba.resize(static_cast<size_t>(pixels)*4u);
        const uint32_t expected_width=width,expected_height=height;
        if(!recvx_monitor_effect_texture(slot,rgba.data(),rgba.size(),&width,&height) ||
           width!=expected_width || height!=expected_height)return false;
        const recvx::TexturePixels image{width,height,rgba.data(),rgba.size(),static_cast<uint8_t>(address_mode),global_index};
        return renderer.texture_lease_create(image,lease);
    } catch(const std::bad_alloc &) {
        return false;
    }
}

bool acquire_effect_texture(recvx::QuadRenderer &renderer,uint64_t generation,
    RecvxNativeRoomEffectPresenter::Texture &texture)
{
    if(texture.stream==UINT32_MAX-1u)return effect_system_texture(renderer,texture.slot,texture.lease);
    return renderer.room_model_texture_acquire(generation,texture.stream,texture.slot,texture.lease);
}

int effect_frame_texture(void *context,uint32_t stream,uint32_t slot,uint64_t *token)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    auto &frame=effect_frame_active(owner);
    if(frame.state!=EffectFrameState::Building || !recvx_monitor_effect_packet_serial(&frame.view) ||
       !(frame.view.part_flags&0x10u) || !token ||
       stream==UINT32_MAX || frame.leases.size()>=3u*RECVX_EFFECT_INSTANCE_CAPACITY)
        return effect_frame_refuse(owner,"texture-owner");
    RecvxNativeRoomEffectPresenter::Texture texture{stream,slot,{}};
    if(!acquire_effect_texture(*owner.renderer,frame.view.generation,texture))
        return effect_frame_refuse(owner,"texture-resident-lease");
    frame.leases.push_back(std::move(texture));
    *token=static_cast<uint64_t>(frame.leases.size());
    return 0;
}

int effect_frame_projection(void *context,RecvxEffect3DPresentation *presentation)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    if(effect_frame_active(owner).state!=EffectFrameState::Building || !presentation ||
       !effect_frame_sample(owner) ||
       !owner.renderer->source_effect_clip(effect_frame_active(owner).sample,presentation->scale,presentation->shift))
        return effect_frame_refuse(owner,"prospective-projection");
    return 0;
}

bool effect_frame_committed(RecvxNativeRoomEffectPresenter &owner)
{
    float scale[2],shift[2];
    if(!owner.renderer)return false;
    const auto &v=effect_frame_active(owner).view;
    if(owner.renderer->source_ot_active()) {
        recvx::QuadRenderer::SourceDrawScope scope{};uint64_t serial=0;
        return recvx_native_source_ot_identity(v,scope,serial) &&
            serial==recvx_monitor_effect_packet_serial(&v) && owner.renderer->source_ot_matches(
                effect_frame_active(owner).sample,v.generation,v.view_serial,serial,scope);
    }
    return !v.full_three_queue_scope && !owner.renderer->scene_projection_pending(effect_frame_active(owner).sample) &&
        owner.renderer->source_effect_clip(effect_frame_active(owner).sample,scale,shift);
}

bool effect_frame_token(const RecvxNativeRoomEffectPresenter::FrameBundle &frame,
    uint64_t token,uint32_t stream,uint32_t slot)
{
    return token && token<=frame.leases.size() && frame.leases[static_cast<size_t>(token-1)].lease &&
        frame.leases[static_cast<size_t>(token-1)].stream==stream &&
        frame.leases[static_cast<size_t>(token-1)].slot==slot;
}

int effect_frame_emit3d(void *context,uint64_t token,unsigned family,unsigned queue,
    unsigned source_slot,const RecvxEffect3DDraw *draw)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    auto &frame=effect_frame_active(owner);
    if(frame.state!=EffectFrameState::Building || !draw || !draw->draw_enabled ||
       source_slot>=RECVX_EFFECT_INSTANCE_CAPACITY || queue>=RECVX_EFFECT_INSTANCE_CAPACITY ||
       (family!=1u && family!=2u) || frame.draws3d.size()>=2u*RECVX_EFFECT_INSTANCE_CAPACITY ||
       !frame.draws2d.empty() || draw->source_generation!=frame.view.generation ||
       draw->source_view_serial!=frame.view.view_serial || !recvx_monitor_effect_packet_serial(&frame.view) ||
       !(frame.view.part_flags&0x10u) ||
       draw->source_draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) ||
       !effect_frame_token(frame,token,draw->texture_stream,draw->texture_slot))
        return effect_frame_refuse(owner,"emit3d-identity");
    if(!frame.draws3d.empty()) {
        const auto &previous=frame.draws3d.back();
        if(family<previous.family || (family==previous.family && queue<=previous.queue))
            return effect_frame_refuse(owner,"emit3d-source-order");
    }
    frame.draws3d.push_back({*draw,token,family,queue,source_slot});
    return 0;
}

int effect_frame_emit2d(void *context,uint64_t token,unsigned queue,unsigned source_slot,
    const RecvxEffect2DDraw *draw)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    auto &frame=effect_frame_active(owner);
    if(frame.state!=EffectFrameState::Building || !draw || !draw->draw_enabled ||
       source_slot>=RECVX_EFFECT_INSTANCE_CAPACITY || queue>=RECVX_EFFECT_INSTANCE_CAPACITY ||
       frame.draws2d.size()>=RECVX_EFFECT_INSTANCE_CAPACITY ||
       (!frame.draws2d.empty() && queue<=frame.draws2d.back().queue) ||
       draw->source_generation!=frame.view.generation || draw->source_view_serial!=frame.view.view_serial ||
       !recvx_monitor_effect_packet_serial(&frame.view) || !(frame.view.part_flags&0x10u) ||
       draw->source_draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) ||
       !effect_frame_token(frame,token,draw->texture_stream,draw->texture_slot))
        return effect_frame_refuse(owner,"emit2d-identity");
    frame.draws2d.push_back({*draw,token,queue,source_slot});
    return 0;
}

int effect_frame_emit_crane(void *context,uint64_t token,unsigned queue,unsigned source_slot,
    const RecvxCraneDrawPacket *draw)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    auto &frame=effect_frame_active(owner);
    if(frame.state!=EffectFrameState::Building || !draw || source_slot>=RECVX_EFFECT_INSTANCE_CAPACITY ||
       queue>=RECVX_EFFECT_INSTANCE_CAPACITY || frame.draws_crane.size()>=34u*RECVX_EFFECT_INSTANCE_CAPACITY ||
       draw->generation!=frame.view.generation || draw->view_serial!=frame.view.view_serial ||
       !draw->slot_epoch || draw->draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) ||
       !(frame.view.part_flags&0x10u) || (draw->subdraw_count<10u || draw->subdraw_count>34u || draw->subdraw>=draw->subdraw_count) ||
       !effect_frame_token(frame,token,draw->texture_stream,draw->texture_slot))
        return effect_frame_refuse(owner,"emit-crane-identity");
    if(!frame.draws_crane.empty()) {
        const auto &previous=frame.draws_crane.back();
        if(queue<previous.queue || (queue==previous.queue &&
           (source_slot!=previous.source_slot || draw->slot_epoch!=previous.draw.slot_epoch ||
            draw->subdraw_count!=previous.draw.subdraw_count || draw->subdraw!=previous.draw.subdraw+1u)) ||
           (queue>previous.queue && (previous.draw.subdraw+1u!=previous.draw.subdraw_count || draw->subdraw)))
            return effect_frame_refuse(owner,"emit-crane-source-order");
    } else if(draw->subdraw!=0u) return effect_frame_refuse(owner,"emit-crane-first-subdraw");
    frame.draws_crane.push_back({*draw,token,queue,source_slot});
    return 0;
}

int effect_frame_models(void *context,const RecvxMonitorDrawViewContext *view,unsigned phase)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    auto &frame=effect_frame_active(owner);
    const bool final=phase==2u;
    if(frame.state!=EffectFrameState::Building || !view || !view->model_snapshot_scope ||
       view->generation!=frame.view.generation || view->view_serial!=frame.view.view_serial ||
       (final?(!owner.mirror_building || frame.model_capture_phase!=0u):
        (phase>1u || phase!=frame.model_capture_phase || owner.mirror_building)) || !owner.capture_models)
        return effect_frame_refuse(owner,"model-capture-phase");
    if(owner.capture_models(owner.capture_context,*view,phase,frame.models[final?0u:phase]))
        return effect_frame_refuse(owner,"model-capture-prefix");
    if(!final)for(auto &model:frame.models[phase]) {
        if(!model.cnk || (model.model_flags&0x40u))continue;
        unsigned ordinal=0;
        for(unsigned p=0;p<=phase;++p)for(const auto &other:frame.models[p])
            if(other.mirror_ordinal>ordinal)ordinal=other.mirror_ordinal;
        if(ordinal>=4094u)return effect_frame_refuse(owner,"model-invocation-capacity");
        model.mirror_ordinal=ordinal+1u;
        model.mirror_serial=frame.view.mirror_serial_base+model.mirror_ordinal;
    }
    ++frame.model_capture_phase;return 0;
}

int effect_frame_mirror(void *context,const RecvxMonitorDrawViewContext *view)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    if(owner.frame.state!=EffectFrameState::Building || owner.frame.model_capture_phase!=2u ||
       owner.mirror_building || owner.mirror.state!=EffectFrameState::Empty || !view ||
       view->mirror_phase!=1u || !view->mirror_draw_serial || !effect_frame_sample(owner) ||
       owner.frame.view.generation!=view->generation || owner.frame.view.view_serial!=view->view_serial)
        return effect_frame_refuse(owner,"mirror-begin-identity");
    owner.mirror.view=*view;owner.mirror.sample=owner.frame.sample;
    owner.mirror.state=EffectFrameState::Building;owner.mirror_building=true;
    try {
        owner.mirror.leases.reserve(3u*RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.mirror.draws3d.reserve(2u*RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.mirror.draws2d.reserve(RECVX_EFFECT_INSTANCE_CAPACITY);
        owner.mirror.draws_crane.reserve(34u*RECVX_EFFECT_INSTANCE_CAPACITY);
    } catch(const std::bad_alloc &){return effect_frame_refuse(owner,"mirror-storage");}
    return 0;
}

int effect_frame_finish(void *context,int accepted)
{
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    if(!accepted) {
        if(owner.mirror_building)owner.mirror.state=EffectFrameState::Failed;
        owner.frame.state=EffectFrameState::Failed;
        return 0;
    }
    if(owner.frame.state!=EffectFrameState::Building ||
       (owner.frame.view.model_snapshot_scope && owner.frame.model_capture_phase!=2u) ||
       (!owner.frame.draws_crane.empty() && owner.frame.draws_crane.back().draw.subdraw+1u!=owner.frame.draws_crane.back().draw.subdraw_count))
        return effect_frame_refuse(owner,"finish-attempt");
    /* No reached 3D projection means target readiness has not been a source
     * dependency. Discard this presentation candidate without replaying work. */
    if(!effect_frame_sample(owner)) {
        effect_frame_discard(owner);return 0;
    }
    if(owner.frame.view.mirror_draw_serial) {
        if(!owner.mirror_building || owner.mirror.model_capture_phase!=1u ||
           owner.mirror.state!=EffectFrameState::Building ||
           (!owner.mirror.draws_crane.empty() && owner.mirror.draws_crane.back().draw.subdraw+1u!=owner.mirror.draws_crane.back().draw.subdraw_count))
            return effect_frame_refuse(owner,"mirror-finish-prefix");
        owner.mirror.view.valid=1;owner.mirror.state=EffectFrameState::Published;
        owner.mirror_building=false;
    }
    owner.frame.view.valid=1;
    owner.frame.state=EffectFrameState::Published;
    return 0;
}
} // namespace

bool recvx_native_room_effect_frame_bind(RecvxNativeRoomEffectPresenter &owner)
{
    const RecvxMonitorEffectFrameHost host{effect_frame_begin,effect_frame_texture,
        effect_frame_projection,effect_frame_emit3d,effect_frame_emit2d,effect_frame_emit_crane,effect_frame_finish,effect_frame_models,effect_frame_mirror};
    return owner.renderer && recvx_monitor_bind_effect_frame_host(&host,&owner)!=0;
}

int recvx_native_room_effect_frame_scene(RecvxNativeRoomEffectPresenter &owner,
    RecvxMonitorDrawViewContext &view,recvx::SceneProjectionSample &sample)
{
    auto &frame=owner.frame;
    if(frame.state==EffectFrameState::Failed || frame.state==EffectFrameState::Building ||
       frame.state==EffectFrameState::Presenting)return effect_frame_refuse(owner,"scene-attempt-state");
    if(frame.state!=EffectFrameState::Published)return 0;
    if(view.generation!=frame.view.generation || view.view_serial!=frame.view.view_serial ||
       view.source_draw_serial!=frame.view.source_draw_serial ||
       view.full_draw_serial!=frame.view.full_draw_serial ||
       view.effect_prepare_scope!=frame.view.effect_prepare_scope ||
       view.full_three_queue_scope!=frame.view.full_three_queue_scope ||
       view.full_heat_scope!=frame.view.full_heat_scope ||
       view.model_snapshot_scope!=frame.view.model_snapshot_scope ||
       view.mirror_phase!=frame.view.mirror_phase ||
       view.mirror_serial_base!=frame.view.mirror_serial_base ||
       view.mirror_draw_serial!=frame.view.mirror_draw_serial ||
       !recvx_monitor_effect_packet_serial(&view) || !view.valid ||
       !owner.renderer || !owner.renderer->scene_projection_pending(frame.sample)) {
        effect_frame_discard(owner);return 0;
    }
    /* The bundle owns the early world view. Game captures the thermometer
     * after world preparation and publishes it with this same invocation. */
    const auto thermometer=view.thermometer;
    view=frame.view;
    view.thermometer=thermometer;
    sample=frame.sample;
    frame.state=EffectFrameState::Presenting;frame.present_phase=0;
    return 1;
}

bool recvx_native_room_effect_frame_finish_present(RecvxNativeRoomEffectPresenter &owner,bool accepted)
{
    if(owner.frame.state!=EffectFrameState::Presenting)return false;
    if(!accepted || owner.frame.present_phase!=2u ||
       (owner.frame.view.model_snapshot_scope && owner.frame.model_present_phase!=2u) ||
       (owner.frame.view.mirror_draw_serial && owner.mirror.state!=EffectFrameState::Consumed)) {
        std::fprintf(stderr,"Native boundary detail: boundary=effect.frame.host.finish accepted=%d "
            "present_phase=%u model_scope=%u model_present_phase=%u mirror_serial=%llu mirror_state=%d\n",
            (int)accepted,owner.frame.present_phase,(unsigned)owner.frame.view.model_snapshot_scope,
            owner.frame.model_present_phase,(unsigned long long)owner.frame.view.mirror_draw_serial,
            (int)owner.mirror.state);
        effect_frame_refuse(owner,"presentation-prefix");return false;
    }
    effect_frame_discard(owner);
    owner.frame.state=EffectFrameState::Consumed;
    return true;
}

namespace {
int full_heat_refuse(RecvxNativeRoomEffectPresenter &owner,const char *reason)
{
    const auto &v=owner.full_heat.view;
    std::fprintf(stderr,"Native boundary failure: boundary=screen.full.snapshot caller=bhDrawFullScreenRenderTexture "
        "generation=%llu view_serial=%llu full_draw_serial=%llu frame=%d tick=%u "
        "task=%d script_pc=0x%x loop=%u/%u reason=%s prefix=retained replay=refused\n",
        static_cast<unsigned long long>(v.generation),static_cast<unsigned long long>(v.view_serial),
        static_cast<unsigned long long>(v.full_draw_serial),v.frame,v.event_tick,v.task,v.script_pc,
        v.loop_now,v.loop_count,reason);
    /* Services can refuse after clear and before draw_room, or after present
     * switched targets. Latch the held receipt without undoing its GPU prefix. */
    if(owner.renderer && !owner.renderer->refuse_source_capture(owner.full_heat.capture))
        std::fprintf(stderr,"Native boundary failure: boundary=screen.full.capture-refusal reason=owner-rejected prefix=retained\n");
    owner.full_heat.state=EffectFrameState::Failed;
    return -1;
}
}

int recvx_native_full_heat_scene(RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorDrawViewContext &view,RecvxMonitorFullHeatSnapshot &snapshot)
{
    auto &frame=owner.full_heat;
    if(frame.state==EffectFrameState::Failed || frame.state==EffectFrameState::Presenting)
        return full_heat_refuse(owner,"retained-attempt");
    if(!owner.renderer || !view.valid || view.full_heat_scope!=1u || !view.generation ||
       !view.view_serial || !view.full_draw_serial)
        return full_heat_refuse(owner,"view-identity");
    if(frame.snapshot.generation && frame.snapshot.generation!=view.generation)
        return full_heat_refuse(owner,"generation-retirement");
    if(frame.snapshot.full_draw_serial==view.full_draw_serial &&
       frame.snapshot.view_serial==view.view_serial && frame.state==EffectFrameState::Consumed)return 0;
    if(frame.snapshot.full_draw_serial>=view.full_draw_serial)
        return full_heat_refuse(owner,"stale-invocation");
    const auto *published=recvx_monitor_full_heat_snapshot();
    if(!published || published->generation!=view.generation || published->view_serial!=view.view_serial ||
       published->full_draw_serial!=view.full_draw_serial)
        return full_heat_refuse(owner,"snapshot-identity");
    /* Raw value copy only. Allocation/grid numeric checks stay at capture/H,
     * after the reached world prefix. There is no captured GPU lease yet. */
    if(frame.capture && !owner.renderer->retire_source_capture(frame.capture))
        return full_heat_refuse(owner,"capture-replacement-retirement");
    frame.view=view;frame.snapshot=*published;snapshot=frame.snapshot;
    frame.heat_started=frame.heat_completed=false;frame.state=EffectFrameState::Presenting;
    return 1;
}

bool recvx_native_full_heat_finish_present(RecvxNativeRoomEffectPresenter &owner,bool accepted)
{
    auto &frame=owner.full_heat;
    if(frame.state!=EffectFrameState::Presenting || !accepted || !frame.heat_started || !frame.heat_completed) {
        full_heat_refuse(owner,"presentation-prefix");return false;
    }
    /* The last consumer and present accepted. Retire this successful capture
     * before another scope can borrow its scratch slot; keep the once receipt. */
    if(!owner.renderer || !owner.renderer->retire_source_capture(frame.capture)) {
        full_heat_refuse(owner,"capture-success-retirement");return false;
    }
    frame.state=EffectFrameState::Consumed;
    return true;
}

bool recvx_native_screen_cut_present(recvx::QuadRenderer &renderer,
    const RecvxRoomResourceView &room,const RecvxRoomCameraView &camera)
{
    const auto *runtime=recvx_monitor_room_runtime();
    const auto generation=recvx_monitor_room_generation();
    if(!runtime || !generation)return false;
    RecvxRoomDrawList list{};char error[192]{};
    if(recvx_room_build_draw_list(&room,&camera,&list,error,sizeof(error)))return false;
    static RecvxNativeRoomGeometryCache cache;
    RecvxNativeRoomGeometryCache::Model *checked_model=nullptr;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    // 辅助画面沿用 bhAllEasyDrawModel 的刚性变换，不采雾，不重复推进游戏。
    for(unsigned n=0;n<list.count;++n) {
        const auto &draw=list.objects[n];
        const auto *g=cache.get(generation,room,draw.object_index,error,sizeof(error),checked_model);
        if(!g || !node_scratch.begin(*g))return false;
        for(unsigned b=0;b<g->batch_count;++b) {
            const auto &batch=g->batches[b];
            if (!node_scratch.expand(*g, b, [&](unsigned index, recvx::RoomVertex &v) {
                v = recvx::cnk::rigid(g->vertices[index], draw.world);
                return true;
            })) return false;
            const auto c=batch.diffuse_bgra;
            const float color[4]={float((c>>16)&255u)/255,float((c>>8)&255u)/255,float(c&255u)/255,float(c>>24)/255};
            const int slot=recvx_room_primitive_textured(batch.primitive_opcode)?int(recvx::QuadRenderer::room_texture_slot+(batch.texture_word&0xfffu)):-1;
            recvx::RoomLighting lighting{};
            const bool lit=recvx_native_material_uses_lighting(batch.primitive_opcode,batch.strip_flags);
            if(lit && !recvx_native_auxiliary_lighting(unsigned(uint8_t(sys->stg_no)),camera,lighting))return false;
            if(!renderer.draw_room(node_scratch.corners(),batch.index_count,recvx::cnk::linear_indices(),batch.index_count,
                camera.view_projection,color,slot,(batch.strip_flags&8u)!=0,(batch.texture_word>>14)!=0,
                nullptr,lit?&lighting:nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,batch.material_blend==0x21u))return false;
        }
    }
    static std::unique_ptr<RecvxNativeRoomObjectPresenter[]> owners=
        std::make_unique<RecvxNativeRoomObjectPresenter[]>(RECVX_ROOM_RUNTIME_MAX_OBJECTS+RECVX_ROOM_RUNTIME_MAX_ITEMS);
    recvx::RoomFog fog{};
    for(unsigned i=4;i<runtime->object_count;++i)
        if(!recvx_native_room_object_present(renderer,owners[i],room,camera,fog,i))return false;
    for(unsigned i=0;i<runtime->item_count;++i)
        if(!recvx_native_room_object_present(renderer,owners[RECVX_ROOM_RUNTIME_MAX_OBJECTS+i],room,camera,fog,i,true))return false;
    // Dormant authored actors do not require a draw. Active auxiliary actors
    // are submitted by the caller through the existing shared actor presenter.
    return true;
}

bool recvx_native_screen_surface_present(recvx::QuadRenderer &renderer,
    const RecvxEffectInstance &surface,const RecvxRoomCameraView &camera,bool depth_write)
{
    if(!surface.draw_enabled || (surface.flags&0x1000000u) || (surface.status_flags&0x1000000u))return true;
    const auto generation=recvx_monitor_room_generation();
    if(!renderer.source_target_available(generation)) {
        std::fprintf(stderr,"Native boundary failure: boundary=screen.small.surface caller=bhDrawThlEffect3D "
            "generation=%llu cut=%u type=%u reason=render-texture-unavailable\n",
            static_cast<unsigned long long>(generation),camera.cut_index,unsigned(surface.type));
        return false;
    }
    // The linked/billboard matrix owner is not available on this adapter.
    if(((surface.flags&0x80u) && !(surface.flags&0x200000u)) ||
       (surface.flags&0x100000u))return false;
    recvx::RoomVertex vertices[4]{};
    const float ax=float(uint32_t(surface.angle[0])&0xffffu)*0.0000958738f;
    const float ay=float(uint32_t(surface.angle[1])&0xffffu)*0.0000958738f;
    const float az=float(uint32_t(surface.angle[2])&0xffffu)*0.0000958738f;
    for(unsigned i=0;i<4;++i) {
        const auto &s=surface.screen_vertices[i];
        const float x=s.x*surface.scale[0],y=s.y*surface.scale[1],z=s.z*surface.scale[2];
        const float ry=y*std::cos(ax)-z*std::sin(ax),rz=y*std::sin(ax)+z*std::cos(ax);
        // njRotateEx(lv0) composes Z,Y,X: local points traverse X,Y,Z.
        const float rx=x*std::cos(ay)+rz*std::sin(ay);
        vertices[i]={surface.position[0]+rx*std::cos(az)-ry*std::sin(az),
            surface.position[1]+rx*std::sin(az)+ry*std::cos(az),
            surface.position[2]-x*std::sin(ay)+rz*std::cos(ay),0,0,1,s.u,s.v};
        // GS RGB offset is applied after texture modulation in the pixel shader.
        for(unsigned c=0;c<3;++c) {
            const unsigned shift=16-c*8;
            vertices[i].tint[c]=float((s.bcol>>shift)&255u)/255.0f;
        }
    }
    if(surface.flags&0x20000u) {
        float projected[3][2]{};
        for(unsigned i=0;i<3;++i) {
            const auto &v=vertices[i];const auto *m=camera.view_matrix;
            const float z=v.x*m[2]+v.y*m[6]+v.z*m[10]+m[14];
            if(!std::isfinite(z) || z==0.0f)return false;
            // njProjectScreen uses positive aspect/dist in both axes. Source
            // screen Y has the opposite sign to D3D NDC Y; use view XY/Z.
            for(unsigned c=0;c<2;++c) {
                projected[i][c]=(v.x*m[c]+v.y*m[4+c]+v.z*m[8+c]+m[12+c])/z;
                if(!std::isfinite(projected[i][c]))return false;
            }
        }
        const float normal_z=(projected[1][0]-projected[0][0])*(projected[2][1]-projected[1][1])-
            (projected[1][1]-projected[0][1])*(projected[2][0]-projected[1][0]);
        if(!std::isfinite(normal_z))return false;
        // bhDrawThlEffect3D writes stflg before draw. A later GPU failure must
        // retain this prefix; the next auxiliary pass consumes it next frame.
        const bool backface=normal_z<0.0f;
        if(!recvx_monitor_screen_visibility(generation,&surface,backface?1:0))return false;
        if(backface)return true;
    }
    const uint16_t indices[]={0,1,2,2,1,3};const float white[]={1,1,1,1};
    recvx::ScreenMaterial material{};
    for(unsigned c=0;c<3;++c)material.offset[c]=float((surface.screen_vertices[0].ocol>>(16-c*8))&255u)/255.0f;
    return renderer.draw_room(vertices,4,indices,6,camera.view_projection,white,
        recvx::QuadRenderer::render_small_texture_slot,false,true,nullptr,nullptr,depth_write,
        recvx::QuadRenderer::TextureAlphaRange::Byte255,false,false,nullptr,&material);
}

namespace {
struct HeatCapture {
    recvx::SourceCaptureLease *lease;
    const recvx::SceneProjectionSample *sample;
    uint64_t view_serial,full_draw_serial;
};
struct HeatPacketConsumer {
    recvx::QuadRenderer *renderer;
    uint64_t generation;
    float depth_a,depth_b;
    recvx::ScreenMaterial material{};
    bool fog_active=false,texture_loaded=false,submitted=false,restored=false;
    const HeatCapture *capture=nullptr;
};

int heat_packet_fog(void *context,uint32_t red,uint32_t green,uint32_t blue)
{
    auto &draw=*static_cast<HeatPacketConsumer *>(context);
    if(draw.fog_active || red>255u || green>255u || blue>255u)return -1;
    draw.material.full_screen=true;draw.material.source_heat_packet=true;
    draw.material.source_heat_depth=draw.capture!=nullptr;
    draw.material.offset[0]=float(red)/255.0f;
    draw.material.offset[1]=float(green)/255.0f;
    draw.material.offset[2]=float(blue)/255.0f;
    draw.fog_active=true;
    return 0;
}

int heat_packet_texture(void *context,uint32_t global_index)
{
    auto &draw=*static_cast<HeatPacketConsumer *>(context);
    // The full caller selects ren_tlist[0], registered by the PS2 render
    // texture owner as gidx1. This is a real captured SRV selection, not a
    // substitute registration for an arbitrary global index.
    if(!draw.fog_active || draw.texture_loaded || global_index!=1u)return -1;
    const bool selected=draw.capture ? draw.renderer->select_source_heat_texture(
        *draw.capture->lease,*draw.capture->sample,draw.generation,draw.capture->view_serial,
        draw.capture->full_draw_serial,global_index) :
        draw.renderer->select_source_heat_texture(draw.generation,global_index);
    if(!selected)return -1;
    draw.texture_loaded=true;
    return 0;
}

bool heat_packet_xy(float value,float &output)
{
    const float fixed=value*16.0f;
    // VU saturation outside signed32 remains a required boundary. Within
    // the scalar domain, retain FTOI4 truncation and packed XY's low16 bits.
    if(!std::isfinite(fixed) || fixed< -2147483648.0f || fixed>=2147483648.0f)return false;
    const int32_t integer=static_cast<int32_t>(fixed);
    output=float(static_cast<uint32_t>(integer)&0xffffu)/16.0f;
    return true;
}

int heat_packet_emit(void *context,const RecvxScreenDrawPacket *packet)
{
    auto &draw=*static_cast<HeatPacketConsumer *>(context);
    if(!draw.fog_active || !draw.texture_loaded || draw.submitted || !packet ||
       packet->primitive!=UINT64_C(0x1E000000000000) || packet->count!=32u ||
       !packet->emitted || !packet->fog_set || !packet->texture_accepted ||
       packet->global_index!=1u || !std::isfinite(draw.depth_a) || !std::isfinite(draw.depth_b))return -1;
    recvx::RoomVertex vertices[32]{};uint16_t indices[90]{};
    for(unsigned i=0;i<32u;++i) {
        const auto &source=packet->vertices[i];
        if(source.stq[2]!=1.0f || source.stq[3]!=0.0f || source.xyzf[3]!=128.0f ||
           !std::isfinite(source.stq[0]) || !std::isfinite(source.stq[1]) ||
           !std::isfinite(source.xyzf[2]))return -1;
        float x,y;
        if(!heat_packet_xy(source.xyzf[0],x) || !heat_packet_xy(source.xyzf[1],y))return -1;
        // Ps2AddPrim2D -> Ps2AddPrim(clip3d=0): clamp A+B/rawZ before
        // FTOI4 and packed XYZF2's four-bit Z shift. Held full packets use
        // the same-sample native scene clear and GEQUAL/write admission;
        // excluded legacy packets retain their disabled-depth adapter.
        float depth=draw.depth_a+(draw.depth_b/source.xyzf[2]);
        if(depth<0.0f)depth=0.0f;
        if(depth>65534.0f)depth=65534.0f;
        if(!std::isfinite(depth))return -1;
        const uint32_t fixed_depth=static_cast<uint32_t>(depth*16.0f);
        auto &vertex=vertices[i];
        vertex={((x-1728.0f)/320.0f)-1.0f,1.0f-((y-1808.0f)/240.0f),
            float((fixed_depth>>4)&0xffffffu)/65535.0f,0,0,1,source.stq[0],source.stq[1]};
        vertex.fog=128.0f;
        for(unsigned c=0;c<3u;++c)vertex.tint[c]=float(source.rgba[c]&255u)/128.0f;
        vertex.tint[3]=float(source.rgba[3]&255u)/255.0f;
    }
    unsigned at=0;
    for(unsigned cell=0;cell<15u;++cell) {
        const unsigned a=cell*2u;
        for(unsigned i:{a,a+1u,a+2u,a+2u,a+1u,a+3u})indices[at++]=static_cast<uint16_t>(i);
    }
    const float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},white[]={1,1,1,1};
    // Actual Ps2TexLoad is LINEAR and render-texture ClampFlag0 is REPEAT.
    // The heat material bypasses world overrides and captured texture alpha.
    if(!draw.renderer->draw_room(vertices,32,indices,90,identity,white,
            recvx::QuadRenderer::render_full_texture_slot,false,true,nullptr,nullptr,draw.capture!=nullptr,
            recvx::QuadRenderer::TextureAlphaRange::Byte255,false,false,nullptr,&draw.material))return -1;
    draw.submitted=true;
    return 0;
}

int heat_packet_restore(void *context)
{
    auto &draw=*static_cast<HeatPacketConsumer *>(context);
    if(!draw.fog_active || !draw.texture_loaded || !draw.submitted || draw.restored)return -1;
    // Renderer constants are per draw. Retire this derived material only;
    // no NaView/source fog state was modified by the isolated GPU adapter.
    for(float &value:draw.material.offset)value=0.0f;
    draw.fog_active=false;draw.restored=true;
    return 0;
}
} // namespace

namespace {
bool screen_heat_present(recvx::QuadRenderer &renderer,uint64_t generation,unsigned full_allocated,
    const RecvxScreenVertex *grid,float depth_a,float depth_b,const HeatCapture *capture=nullptr)
{
    if(!full_allocated)return false;
    const bool captured=capture ? renderer.capture_source_frame(*capture->sample,generation,
        capture->view_serial,capture->full_draw_serial,*capture->lease) :
        renderer.capture_source_frame(generation);
    if(!captured)return false;
    /* StoreRenderTex reaches clear after capture and before H's first fog/
     * texture service. The internal native adaptation keeps this exact frame
     * and committed sample; legacy/small paths retain their old boundary. */
    if(capture && !renderer.clear_source_frame(*capture->lease,*capture->sample,generation,
        capture->view_serial,capture->full_draw_serial))return false;
    RecvxScreenDrawServices services{};
    services.set_fog_rgb=heat_packet_fog;services.load_global_index=heat_packet_texture;
    services.emit_packet=heat_packet_emit;services.restore_fog=heat_packet_restore;
    for(unsigned strip=0;strip<15u;++strip) {
        RecvxScreenVertex polygon[32];
        for(unsigned column=0;column<16u;++column) {
            polygon[column*2u]=grid[strip*16u+column];
            polygon[column*2u+1u]=grid[(strip+1u)*16u+column];
        }
        HeatPacketConsumer consumer{&renderer,generation,depth_a,depth_b};
        consumer.capture=capture;consumer.material.source_heat_strip=strip;
        RecvxScreenDrawPacket packet{};const char *reason=nullptr;
        if(recvx_screen_draw_source(polygon,32,1,0,&services,&consumer,&packet,&reason) ||
           !packet.emitted || !packet.fog_restored || !consumer.submitted || !consumer.restored) {
            std::fprintf(stderr,"Native boundary failure: boundary=screen.h.consumer caller=bhDrawFullScreenRenderTexture "
                "generation=%llu strip=%u fog=%u texture=%u packet=%u restored=%u "
                "gpu_accepted=%u reason=%s prefix=retained replay=refused\n",
                static_cast<unsigned long long>(generation),strip,packet.fog_set,
                packet.texture_accepted,packet.emitted,packet.fog_restored,consumer.submitted?1u:0u,
                reason?reason:"screen.h.consumer-contract");
            return false;
        }
    }
    if(capture && !renderer.complete_source_heat(*capture->lease,*capture->sample,generation,
        capture->view_serial,capture->full_draw_serial))return false;
    return true;
}
} // namespace

bool recvx_native_screen_heat_present(recvx::QuadRenderer &renderer,const RecvxScreenEffects &state,
    float depth_a,float depth_b)
{
    /* Explicit legacy path for excluded small/mirror/Albinoid scopes. */
    return screen_heat_present(renderer,state.generation,state.full_allocated,state.grid,depth_a,depth_b);
}

bool recvx_native_screen_heat_present(RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorFullHeatSnapshot &snapshot,const recvx::SceneProjectionSample &sample)
{
    auto &frame=owner.full_heat;
    if(!owner.renderer || frame.state!=EffectFrameState::Presenting || frame.heat_started ||
       snapshot.generation!=frame.snapshot.generation || snapshot.view_serial!=frame.snapshot.view_serial ||
       snapshot.full_draw_serial!=frame.snapshot.full_draw_serial) {
        full_heat_refuse(owner,"heat-invocation");return false;
    }
    frame.heat_started=true;
    /* Validate the screen owner only when H is reached, preserving the world
     * prefix. Identity arguments never replace the admitted value snapshot. */
    const auto &frozen=frame.snapshot;
    if(frozen.screen_generation!=frozen.generation) {
        full_heat_refuse(owner,"screen-generation");return false;
    }
    const HeatCapture capture{&frame.capture,&sample,frozen.view_serial,frozen.full_draw_serial};
    if(!screen_heat_present(*owner.renderer,frozen.generation,frozen.full_allocated,frozen.grid,
            frozen.depth_coefficients[0],frozen.depth_coefficients[1],&capture)) {
        full_heat_refuse(owner,"heat-prefix");return false;
    }
    frame.heat_completed=true;return true;
}

int recvx_native_room_effect_textures(void *context,uint64_t generation,
    uint32_t stream,const RecvxModelTexture *textures,unsigned count)
try {
    if(!context)return -1;
    auto &owner=*static_cast<RecvxNativeRoomEffectPresenter *>(context);
    // 先核对退场请求，再撤销仍持有纹理的命令，最后释放模型注册表。
    if(stream==UINT32_MAX && (textures || count ||
        !recvx_native_room_effect_retire(owner,generation)))return -1;
    if(stream==UINT32_MAX)
        return recvx_native_room_model_textures(owner.renderer,generation,stream,textures,count);
    if(!owner.renderer || !textures || !count || count>256u)return -1;
    // 在发布原纹理之前准备精灵图和存放空间，保证发布后只需移动已取得的引用。
    std::vector<RecvxNativeRoomEffectPresenter::Plate> pending;
    for(unsigned i=0;i<count;++i) {
        const auto &t=textures[i];
        const unsigned id=t.info.global_index & 0x03ffffffu; // 只去掉注册表中的调色板组号
        const bool intro=stream==23u && id>=101025u && id<=101027u;
        const bool battle=stream==1u && (id==1930u || id==1905u || id==1907u ||
            (id>=1920u && id<=1924u));
        if(!intro && !battle)continue;
        recvx::art::Image storage;
        recvx::TexturePixels image{t.info.width,t.info.height,t.rgba,t.rgba_size,
            t.address_mode,t.info.global_index};
        recvx::art::Image wide;
        const bool desk=id==1920u && recvx::art::battle_background(image,wide);
        // The full desk and the card atlas are independent optional images.
        const bool atlas=recvx::art::atlas(intro?"intro":"battle",image,storage);
        if(!atlas && !desk)continue;
        RecvxNativeRoomEffectPresenter::Plate plate{generation,{stream,i,{}},{}};
        if(desk) {
            auto pixels=wide.view();
            pixels.source_global_index=t.info.global_index;
            if(!owner.renderer->texture_lease_create(pixels,plate.desk))return -1;
        }
        if(atlas && !owner.renderer->texture_lease_create(image,plate.texture.lease))return -1;
        pending.push_back(std::move(plate));
    }
    owner.plates.reserve(owner.plates.size()+pending.size());
    const int result=recvx_native_room_model_textures(owner.renderer,generation,stream,textures,count);
    if(result)return result;
    for(auto &plate:pending)owner.plates.push_back(std::move(plate));
    return 0;
} catch (const std::bad_alloc &) {
    // 分配失败按原回调约定报告，已接受的退场步骤由调用方继续管理。
    return -1;
}

bool recvx_native_room_effect_retire(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation)
{
    if(!owner.renderer || (owner.generation && owner.generation!=generation) ||
        (owner.sprite_generation && owner.sprite_generation!=generation) ||
        (owner.frame.view.generation && owner.frame.view.generation!=generation) ||
        (owner.full_heat.snapshot.generation && owner.full_heat.snapshot.generation!=generation))return false;
    auto *renderer=owner.renderer;
    /* The Monitor callback is a gate: retain lease/cache receipts on failure.
     * A successful retry can repeat scratch retirement without source replay. */
    if(!renderer->discard_source_ot(generation) ||
        !renderer->texture_batch(recvx::QuadRenderer::effect_texture_slot,
            recvx::QuadRenderer::effect_texture_capacity,nullptr,0) ||
        !renderer->texture_batch(recvx::QuadRenderer::room_effect_texture_slot,
            recvx::QuadRenderer::room_effect_texture_capacity,nullptr,0) ||
        !renderer->retire_source_capture(owner.full_heat.capture) ||
        !renderer->retire_source_target() ||
        !renderer->texture_batch(recvx::QuadRenderer::severed_leg_slot,1,nullptr,0))return false;
    recvx_native_ground_retire(generation);
    const auto capture_models=owner.capture_models;void *capture_context=owner.capture_context;
    owner=RecvxNativeRoomEffectPresenter{renderer};
    owner.capture_models=capture_models;owner.capture_context=capture_context;
    return true;
}

static const recvx::TextureLease &sprite_lease(const RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorDrawViewContext &view,const RecvxNativeRoomEffectPresenter::Texture &source,
    const RecvxEffect2DDraw &draw,bool &desk)
{
    desk=false;
    const bool battle=view.stage==5u && view.room==50u && source.stream==1u;
    const bool intro=!view.stage && !view.room && source.stream==23u;
    if(view.valid && (battle || intro) && !view.room_case && !view.mirror_phase && !view.full_heat_scope) {
        for(const auto &plate:owner.plates) {
            if(plate.generation!=view.generation || plate.texture.stream!=source.stream ||
               plate.texture.slot!=source.slot)continue;
            // RM5500 script 28, EffUVSet at 0x57f6. The adjacent Wesker
            // card (0x5828) samples the same TIM2 with a different rectangle.
            if(battle && plate.desk && view.screen_width==640.0f) {
                desk=true;
                for(unsigned i=0;i<4;++i) {
                    if(draw.position[i][0]!=((i&1u)?640.0f:0.0f) ||
                       draw.position[i][1]!=((i&2u)?480.0f:0.0f) ||
                       draw.uv[i][0]!=((i&1u)?0.625f:0.0f) ||
                       draw.uv[i][1]!=((i&2u)?0.9375f:0.0f))desk=false;
                }
                if(desk)return plate.desk;
            }
            return plate.texture.lease ? plate.texture.lease : source.lease;
        }
    }
    return source.lease;
}

static void desk_coordinates(const recvx::QuadRenderer &renderer,recvx::RoomVertex (&vertices)[4])
{
    const auto rect=renderer.artwork_rect();
    for(unsigned i=0;i<4;++i) {
        vertices[i].x=((i&1u)?rect.right:rect.left)/320.0f-1.0f;
        vertices[i].u=(i&1u)?rect.u1:rect.u0;
        vertices[i].v=(i&2u)?1.0f:0.0f;
    }
}

bool recvx_native_room_effect_2d_present(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation, const RecvxEffect2DDraw *draws, unsigned count)
{
    if(!owner.renderer || (!draws && count) || count>RECVX_EFFECT_INSTANCE_CAPACITY ||
        (!generation && count))return false;
    auto &renderer=*owner.renderer;
    /* The getter points at Monitor storage. Freeze both identity and the
     * reached clip values by value for this pass, never a live fallback. */
    const auto *view_context=recvx_monitor_draw_view_context();
    const RecvxMonitorDrawViewContext view=view_context?*view_context:RecvxMonitorDrawViewContext{};
    const uint64_t view_generation=view.generation;
    const uint64_t view_serial=view.view_serial;
    const bool clip_valid=view.camera.valid!=0;
    const float clip_near=view.camera.clip_near;
    const float clip_far=view.camera.clip_far;
    const bool full_ot=view.full_heat_scope!=0;
    const auto reject=[&](const char *reason,unsigned at) {
        const auto *packet=at<count?&draws[at]:nullptr;
        std::fprintf(stderr,"Native boundary failure: boundary=renderer.effect.2d caller=bhDrawTrsEffect2D "
            "generation=%llu view_generation=%llu view_serial=%llu packet_generation=%llu packet_serial=%llu "
            "queue=%u count=%u reason=%s partial_writes=retained replay=refused\n",
            static_cast<unsigned long long>(generation),static_cast<unsigned long long>(view_generation),
            static_cast<unsigned long long>(view_serial),
            static_cast<unsigned long long>(packet?packet->source_generation:0),
            static_cast<unsigned long long>(packet?packet->source_view_serial:0),at,count,reason);
        return false;
    };
    if(owner.sprite_generation!=generation) {
        if(!renderer.texture_batch(recvx::QuadRenderer::effect_texture_slot,
            recvx::QuadRenderer::effect_texture_capacity,nullptr,0))return reject("texture-retire",0);
        owner.sprites={};owner.sprite_valid.fill(false);owner.sprite_generation=generation;
    }
    for(unsigned i=0;i<count;++i) {
        const auto &draw=draws[i];
        if(!draw.draw_enabled)continue;
        if(draw.texture_stream==UINT32_MAX || draw.source_filter>1u ||
            draw.blend_source!=8u || draw.blend_destination!=6u)return reject("material",i);
        if(!view_serial || view_generation!=generation ||
            draw.source_generation!=generation || draw.source_view_serial!=view_serial)
            return reject("source-view-serial",i);
        recvx::QuadRenderer::SourceDrawScope scope{};uint64_t draw_serial=0;
        if(full_ot && (!renderer.source_ot_active() ||
            !recvx_native_source_ot_identity(view,scope,draw_serial) ||
            scope!=recvx::QuadRenderer::SourceDrawScope::FullMain))
            return reject("source-full-ot-owner",i);
        /* Cache lanes are bounded GPU borrows, not an effect-count limit.
         * Every bind precedes its immediate submission; no vertex batch holds
         * a lane while later entries rebind the same lane. */
        const unsigned slot=i%recvx::QuadRenderer::effect_texture_capacity;
        if(draw.texture_stream==UINT32_MAX-1u || !owner.sprite_valid[slot] ||
            owner.sprites[slot].stream!=draw.texture_stream || owner.sprites[slot].slot!=draw.texture_slot) {
            RecvxNativeRoomEffectPresenter::Texture staged{draw.texture_stream,draw.texture_slot,{}};
            if(!acquire_effect_texture(renderer,generation,staged))return reject("texture-acquire",i);
            owner.sprites[slot]=std::move(staged);owner.sprite_valid[slot]=true;
        }
        bool desk=false;
        if(!renderer.texture_lease_bind(sprite_lease(owner,view,owner.sprites[slot],draw,desk),
            recvx::QuadRenderer::effect_texture_slot+slot))return reject("texture-bind",i);
        const bool ice_texture=renderer.source_ice_texture(
            static_cast<int>(recvx::QuadRenderer::effect_texture_slot+slot),view.camera.clip_ice!=0);
        /* Original njClipZ bounds are part of the plateau proof below;
         * do not apply it to an arbitrary host projection. */
        if(!clip_valid || !std::isfinite(clip_near) || !std::isfinite(clip_far) ||
            clip_near<1.0f || clip_far<=clip_near || clip_far>65535.0f)
            return reject("source-clip-owner",i);
        recvx::RoomVertex vertices[4]={};
        for(unsigned corner=0;corner<4;++corner) {
            /* The adopted draw service has already performed source Z
             * writeback. GS packet depth is admitted by the scoped draw seam. */
            if(!std::isfinite(draw.position[corner][2]) || draw.position[corner][2]<1.0f)
                return reject("source-z-writeback",i);
            /* Source GS origin1728 plus x is rasterized at512 in full,
             * independently of raw3D aspect. The FullMain OT holds the same
             * accepted presentation transform for its source2D replay. */
            vertices[corner]={draw.position[corner][0]/(full_ot?256.0f:320.0f)-1.0f,
                1.0f-draw.position[corner][1]/240.0f,65534.0f/65535.0f,
                0,0,1,draw.uv[corner][0],draw.uv[corner][1]};
            const uint32_t color=draw.corner_color[corner];
            for(unsigned channel=0;channel<4;++channel) {
                const unsigned shift=channel==3u?24u:16u-channel*8u;
                vertices[corner].tint[channel]=float((((color>>shift)&255u)+1u)>>1)/128.0f;
            }
        }
        if(desk)desk_coordinates(renderer,vertices);
        const uint16_t indices[6]={0,1,2,2,1,3};const float white[4]={1,1,1,1};
        if(full_ot) {
            if(draw.source_primitive!=UINT64_C(0x2E000000000000))
                return reject("source-full-primitive",i);
            uint32_t key=0;const char *reason=nullptr;
            if(recvx_cnk_packet_key_2d(view.depth_coefficients,draw.source_packet_last_z,ice_texture,&key,&reason))
                return reject(reason?reason:"source-full-key",i);
            const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*4u,true,
                generation,view_serial,draw_serial,scope,false,recvx::QuadRenderer::Source2DDomain::FullScene};
            if(!renderer.draw_source_packet(packet,vertices,4,indices,6,nullptr,white,
                static_cast<int>(recvx::QuadRenderer::effect_texture_slot+slot),true,draw.source_filter!=0,
                nullptr,nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,
                nullptr,true))return reject("source-full-ot-submit",i);
        } else if(!renderer.draw_room(vertices,4,indices,6,nullptr,white,
            static_cast<int>(recvx::QuadRenderer::effect_texture_slot+slot),true,draw.source_filter!=0,
            nullptr,nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,
            nullptr,nullptr,true))return reject("submit",i);
    }
    return !renderer.debug_errors() || reject("device-diagnostics",count);
}

#ifndef RECVX_DISTRIBUTION
// Sample the submitted quad, never a second projection from mutable effect work.
// Coordinates precede the presentation crop. OT acceptance says nothing about pixel visibility.
static void trace_effect_quad(RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorDrawViewContext &view, const RecvxEffect3DDraw &draw,
    const recvx::RoomVertex *vertices, const float *vp, uint64_t serial, uint32_t key)
{
    if (!owner.trace_effect_geometry || view.mirror_phase) return;
    unsigned bit=0;
    if (draw.id==2u && draw.type==1u) bit=1u;
    else if (draw.id==182u && draw.type==62u) bit=2u;
    else if (draw.id==19u) bit=4u;
    else if (draw.id==23u) bit=8u;
    else if (draw.id==24u) bit=16u;
    else if (draw.id==25u) bit=32u;
    else if (draw.id==130u) bit=64u;
    else return;
    if (draw.blend_source==11u) bit<<=8;
    if (owner.trace_view!=view.view_serial || owner.trace_generation!=view.generation) {
        owner.trace_view=view.view_serial;
        owner.trace_generation=view.generation;
        owner.trace_mask=0;
    }
    if (owner.trace_mask&bit) return;
    owner.trace_mask|=bit;
    float x[4]{},y[4]{},w[4]{};
    for (unsigned i=0;i<4u;++i) {
        const auto &v=vertices[i];
        x[i]=v.x*vp[0]+v.y*vp[4]+v.z*vp[8]+vp[12];
        y[i]=v.x*vp[1]+v.y*vp[5]+v.z*vp[9]+vp[13];
        w[i]=v.x*vp[3]+v.y*vp[7]+v.z*vp[11]+vp[15];
    }
    std::fprintf(stderr,"Native effect OT sample: room=%u/%u/%u generation=%llu view=%llu draw=%llu "
        "frame=%d tick=%u task=%d pc=0x%x cut=%u camera=%u/%u shoulder=%u id=%u/%u "
        "blend=%u/%u texture=%u/%u key=%u alpha0=%.4f clip_xyw="
        "%.3f,%.3f,%.3f/%.3f,%.3f,%.3f/%.3f,%.3f,%.3f/%.3f,%.3f,%.3f pixels=unverified\n",
        view.stage,view.room,view.room_case,static_cast<unsigned long long>(view.generation),
        static_cast<unsigned long long>(view.view_serial),static_cast<unsigned long long>(serial),
        view.frame,view.event_tick,view.task,view.script_pc,view.cut,view.event_camera_number,
        view.event_camera_key,unsigned(view.shoulder_view),unsigned(draw.id),unsigned(draw.type),
        unsigned(draw.blend_source),unsigned(draw.blend_destination),draw.texture_stream,
        unsigned(draw.texture_slot),key,vertices[0].tint[3],x[0],y[0],w[0],x[1],y[1],w[1],
        x[2],y[2],w[2],x[3],y[3],w[3]);
}
#endif

bool recvx_native_room_effect_present(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation, const RecvxEffect3DDraw *draws, unsigned count,
    const RecvxRoomCameraView &camera)
{
    if (!owner.renderer || (!draws && count) || (!generation && count)) return false;
    auto &renderer = *owner.renderer;
    /* Freeze the entry context identity by value: the getter points at
     * Monitor-owned storage, not an immutable per-call allocation.
     * Every source packet in this pass must match that same identity. */
    const auto *draw_view_context = recvx_monitor_draw_view_context();
    const RecvxMonitorDrawViewContext draw_view=draw_view_context?*draw_view_context:RecvxMonitorDrawViewContext{};
    const uint64_t draw_view_serial = draw_view.view_serial;
    const uint64_t draw_view_generation = draw_view.generation;
    const bool full_ot=draw_view.full_heat_scope!=0;
    owner.submitted_batches=0;
    owner.vertices.clear();owner.indices.clear();owner.lines.clear();
    int batch_slot=-1;
    bool batch_additive=false;
    bool batch_linear=true;
    bool line_additive=false;
    recvx::RoomFog batch_fog{};
    float batch_color[4]={1,1,1,1};
    const auto reject=[&](const char *reason,const RecvxEffect3DDraw *effect) {
        std::fprintf(stderr,"Native boundary failure: boundary=renderer.room-effect.%s generation=%llu "
            "effect=%u type=%u stream=%u local_slot=%u blend=%u/%u cached_textures=%u "
            "room=%u/%u/%u view_serial=%llu draw_serial=%llu game_frame=%u tick=%u task=%d script_pc=0x%x "
            "cut=%u event=%u camera=%u key=%u ot=%u\n",
            reason,static_cast<unsigned long long>(generation),
            effect?unsigned(effect->id):UINT32_MAX,effect?unsigned(effect->type):UINT32_MAX,
            effect?effect->texture_stream:UINT32_MAX,effect?unsigned(effect->texture_slot):UINT32_MAX,
            effect?unsigned(effect->blend_source):0u,effect?unsigned(effect->blend_destination):0u,
            owner.texture_count,draw_view.stage,draw_view.room,draw_view.room_case,
            static_cast<unsigned long long>(draw_view_serial),
            static_cast<unsigned long long>(recvx_monitor_effect_packet_serial(&draw_view)),
            draw_view.game_frame,draw_view.event_tick,draw_view.task,draw_view.script_pc,
            draw_view.cut,unsigned(draw_view.event_camera_active),draw_view.event_camera_number,
            draw_view.event_camera_key,renderer.source_ot_active()?1u:0u);
        return false;
    };
    const auto flush=[&]() {
        if(!owner.vertices.empty()) {
            if(!renderer.draw_room(owner.vertices.data(),static_cast<uint32_t>(owner.vertices.size()),
                owner.indices.data(),static_cast<uint32_t>(owner.indices.size()),camera.view_projection,batch_color,
                batch_slot,true,batch_linear,batch_fog.enabled?&batch_fog:nullptr,nullptr,false,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,batch_additive))return reject("sprite-submit",nullptr);
            owner.vertices.clear();owner.indices.clear();++owner.submitted_batches;
        }
        if(!owner.lines.empty()) {
            if(!renderer.draw_lines(owner.lines.data(),static_cast<unsigned>(owner.lines.size()),
                camera.view_projection,line_additive))return reject("line-submit",nullptr);
            owner.lines.clear();++owner.submitted_batches;
        }
        return true;
    };
    if (owner.generation != generation) {
        if (!renderer.texture_batch(recvx::QuadRenderer::room_effect_texture_slot,
                recvx::QuadRenderer::room_effect_texture_capacity, nullptr, 0)) return reject("texture-retire",nullptr);
        owner.textures={};
        owner.generation = generation;
        owner.texture_count = 0;
    }
    unsigned aircraft_mist_packets=0, crossed_flames=0;
    unsigned gas_packets[2]{};
    const RecvxEffect3DDraw *gas_sample[2]{};
    for (unsigned i = 0; i < count; ++i) {
        const auto &effect = draws[i];
        if (!effect.draw_enabled) continue;
        if(effect.id==203u)++aircraft_mist_packets;
        const bool source_packet=effect.bg_opaque || effect.source_trs;
        const bool snow=effect.id==219u;
        const bool gas_sheet=effect.id==128u;
        const bool room_dust_sprite=effect.id==161u || effect.id==171u || effect.id==216u;
        const bool particle_sprite=(effect.id==302u && !effect.line) || effect.id==365u ||
            effect.id==143u;
        const bool mince_sprite=effect.id==250u;
        const bool rap_blood=effect.id==309u || effect.id==311u;
        // bhEff_Sub398 also publishes world-space strips with ordinary 8/3 alpha.
        const bool scripted_sprite=effect.id==147u || effect.id==148u || effect.id==239u || effect.id==398u;
        // The zombie blood sprites use bhDrawTrsEffect3D and njDrawTextureSub3D.
        const bool zombie_blood_sprite=effect.id==362u || effect.id==363u ||
            effect.id==371u || effect.id==372u || effect.id==373u;
        const bool blood_sprite=effect.id==5u || effect.id==296u || mince_sprite || rap_blood ||
            zombie_blood_sprite;
        const bool albinoid_light=effect.id==353u;
        const bool albinoid_arc=effect.id==354u;
        const bool grenade_muzzle=effect.id==3u && effect.type==5u;
        const bool launcher_trail=effect.id==132u;
        const bool launcher_flash=effect.id==27u;
        const bool launcher_fragment=effect.id==22u;
        const bool grenade_sprite=effect.id==18u || effect.id==130u || effect.id==131u || launcher_trail;
        // bhEff019 and bhEff023, the bhDraw024/025 callbacks and room
        // explosions (158/164/165 -> 159) all emit njDrawTexture3DEx strips.
        // Order each layer with the room, including the grenade's ID2 puffs.
        const bool blast_sprite=effect.id==19u || effect.id==23u || effect.id==24u ||
            effect.id==25u || effect.id==159u ||
            (effect.id==2u && (effect.type==7u || effect.type==8u));
        const bool blast_smoke=(effect.id==19u || effect.id==24u) && effect.blend_source==11u;
        const bool shotgun_muzzle=effect.id==14u || (effect.id==3u && effect.type==3u);
        const bool world_fog=!source_packet && (effect.id==300u || effect.id==397u || effect.id==225u || gas_sheet ||
            scripted_sprite || room_dust_sprite || snow || blood_sprite || particle_sprite || albinoid_light ||
            shotgun_muzzle || grenade_muzzle || grenade_sprite || blast_sprite || launcher_flash ||
            launcher_fragment || effect.id==207u) && !effect.fog_override;
        if(world_fog && (!draw_view.valid || !draw_view_serial ||
            draw_view_generation!=generation))return reject("world-effect-fog-context",&effect);
        const bool fog_enabled=effect.fog_override || (world_fog && draw_view.movie_fog>0);
        const uint32_t fog_color=effect.fog_override?effect.fog_color:draw_view.fog.color;
        if(source_packet && (effect.source_filter>1u || effect.line || effect.triangle ||
            !effect.vertex_colors || effect.color!=UINT32_MAX || effect.fog_override ||
            effect.source_generation!=generation || effect.source_fog_enabled>1u ||
            (effect.bg_opaque && effect.source_trs) ||
            (effect.bg_opaque?(effect.blend_source!=8u || effect.blend_destination!=6u):
                !((effect.blend_source==8u && (effect.blend_destination==3u ||
                    effect.blend_destination==6u || effect.blend_destination==10u)) ||
                  (effect.blend_source==11u && effect.blend_destination==3u)))))
            return reject("source3d-material",&effect);
        /* The immutable packet, its projection/fog borrow and the GPU lease
         * bound below share one published context serial; a stale or missing
         * serial rejects before its bind, never falling back to live state. */
        if(source_packet && (!draw_view_serial || draw_view_generation!=generation ||
            !effect.source_view_serial || effect.source_view_serial!=draw_view_serial))
            return reject("source3d-view-serial",&effect);
        recvx::QuadRenderer::SourceDrawScope scope{};uint64_t draw_serial=0;
        if(source_packet && full_ot && (!renderer.source_ot_active() ||
            !recvx_native_source_ot_identity(draw_view,scope,draw_serial) ||
            scope!=recvx::QuadRenderer::SourceDrawScope::FullMain))
            return reject("source3d-full-ot-owner",&effect);
        if(effect.id==1u && renderer.silhouette_shadows())continue;
        if(effect.line) {
            if(effect.blend_source!=8u ||
                !(((effect.id==100u || effect.id==261u || effect.id==270u) && effect.blend_destination==10u) ||
                  ((effect.id==302u || effect.id==308u) && effect.blend_destination==6u)))return reject("line-blend",&effect);
            const bool additive=effect.blend_destination==10u;
            if(!owner.lines.empty() && line_additive!=additive && !flush())return false;
            if(!owner.vertices.empty() && !flush())return false;
            if(owner.lines.size()==8192u && !flush())return false;
            line_additive=additive;
            recvx::LineVertex vertices[2]={};
            for(unsigned j=0;j<2;++j)vertices[j]={
                effect.position[0]+effect.local_position[j][0],
                effect.position[1]+effect.local_position[j][1],
                effect.position[2]+effect.local_position[j][2],effect.corner_color[j]};
            owner.lines.insert(owner.lines.end(),vertices,vertices+2);
            continue;
        }
        if(effect.particle_polygon) {
            if((effect.id!=254u && effect.id!=217u) || effect.world_space || !std::isfinite(effect.scale[0]) ||
                effect.blend_source!=8u || effect.blend_destination!=6u || !flush())return reject("particle-polygon-state",&effect);
            const auto *vm=camera.view_matrix;
            const float z=effect.position[0]*vm[2]+effect.position[1]*vm[6]+effect.position[2]*vm[10]+vm[14];
            if(z>=0)continue;
            if(!std::isfinite(camera.screen_distance) || camera.screen_distance<=0)return reject("particle-polygon-camera",&effect);
            const float half=effect.scale[0]*(-z)/camera.screen_distance;
            recvx::RoomVertex vertices[4]={};
            for(unsigned j=0;j<4u;++j) {
                const float x=(j&1u)?half:-half,y=(j&2u)?-half:half;
                vertices[j].x=effect.position[0]+x*vm[0]+y*vm[1];
                vertices[j].y=effect.position[1]+x*vm[4]+y*vm[5];
                vertices[j].z=effect.position[2]+x*vm[8]+y*vm[9];
            }
            const uint16_t indices[6]={0,1,2,2,1,3};const uint32_t c=effect.color;
            const float color[4]={float(((c>>16)&255u)+1u)/128.0f,float(((c>>8)&255u)+1u)/128.0f,
                float((c&255u)+1u)/128.0f,float(((c>>24)+1u)/2u)/128.0f};
            if(effect.id==217u && renderer.source_ot_active()) {
                const float *vp=camera.view_projection;
                const float w=effect.position[0]*vp[3]+effect.position[1]*vp[7]+effect.position[2]*vp[11]+vp[15];
                if(!std::isfinite(w))return reject("cemetery-debris-depth",&effect);
                if(w<=0.0f)continue;
                RecvxCnkPacketVertex center{};
                center.stq[2]=1.0f/w;
                uint32_t key=0;const char *reason=nullptr;
                if(recvx_cnk_packet_key_3d(draw_view.depth_coefficients,&center,1,
                    renderer.source_ice_texture(-1,camera.clip_ice!=0),&key,&reason))
                    return reject(reason?reason:"cemetery-debris-ot-key",&effect);
                recvx::QuadRenderer::SourceDrawScope debris_scope{};uint64_t debris_serial=0;
                if(draw_view_generation!=generation || !draw_view_serial ||
                   !recvx_native_source_ot_identity(draw_view,debris_scope,debris_serial))
                    return reject("cemetery-debris-ot-identity",&effect);
                const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*2u,true,
                    generation,draw_view_serial,debris_serial,debris_scope};
                if(!renderer.draw_source_packet(packet,vertices,4,indices,6,camera.view_projection,color,
                    -1,true,false))return reject("cemetery-debris-ot-submit",&effect);
            } else if(!renderer.draw_room(vertices,4,indices,6,camera.view_projection,color,-1,true,false,
                nullptr,nullptr,false,recvx::QuadRenderer::TextureAlphaRange::Byte128,false))return reject("particle-polygon-submit",&effect);
            ++owner.submitted_batches;continue;
        }
        if(effect.triangle) {
            if((effect.id!=261u && effect.id!=270u && effect.id!=366u) || !effect.world_space || !effect.vertex_colors ||
               effect.blend_source!=8u || (effect.blend_destination!=10u &&
               !(effect.id==366u && effect.blend_destination==3u)))return reject("triangle-state",&effect);
            if(!flush())return false;
            // njDrawPolygon3D loads bytes / 256. Mode 0 multiplies RGB by
            // 128 and alpha by 256 before FTOI0. Untextured GS RGB is a
            // framebuffer byte, while the blend factor still uses alpha / 128.
            const unsigned rgb_shift=effect.id==261u?1u:0u;
            recvx::RoomVertex vertices[3]={};
            for(unsigned j=0;j<3;++j) {
                vertices[j].x=effect.local_position[j][0];
                vertices[j].y=effect.local_position[j][1];
                vertices[j].z=effect.local_position[j][2];
                const uint32_t c=effect.corner_color[j];
                vertices[j].tint[0]=float(((c>>16)&255u)>>rgb_shift)/255.0f;
                vertices[j].tint[1]=float(((c>>8)&255u)>>rgb_shift)/255.0f;
                vertices[j].tint[2]=float((c&255u)>>rgb_shift)/255.0f;
                vertices[j].tint[3]=float(c>>24)/128.0f;
            }
            const uint16_t indices[3]={0,1,2};const float white[4]={1,1,1,1};
            if(effect.id==261u && renderer.source_ot_active()) {
                // vu1DrawTriangleStripTransDouble -> Ps2AddPrim3DEx. Keep the
                // world triangle for near clipping; only bound Q for ordering.
                if(!draw_view.valid || draw_view_generation!=generation || !draw_view_serial ||
                   !recvx_native_source_ot_identity(draw_view,scope,draw_serial))
                    return reject("spotter-ot-identity",&effect);
                RecvxCnkPacketVertex corners[3]{};
                const float *vp=camera.view_projection;
                bool forward=false;
                for(unsigned j=0;j<3u;++j) {
                    const auto &v=vertices[j];
                    const float w=v.x*vp[3]+v.y*vp[7]+v.z*vp[11]+vp[15];
                    if(!std::isfinite(w))return reject("spotter-ot-depth",&effect);
                    if(w>0.0f)forward=true;
                    corners[j].stq[2]=1.0f/std::fmax(w,0.001f);
                }
                if(!forward)continue;
                uint32_t key=0;const char *reason=nullptr;
                if(recvx_cnk_packet_key_3d(draw_view.depth_coefficients,corners,3u,
                    renderer.source_ice_texture(-1,camera.clip_ice!=0),&key,&reason))
                    return reject(reason?reason:"spotter-ot-key",&effect);
                const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*3u,true,
                    generation,draw_view_serial,draw_serial,scope};
                if(!renderer.draw_source_packet(packet,vertices,3,indices,3,vp,white,
                    -1,true,false,nullptr,nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,
                    true,true))return reject("spotter-ot-submit",&effect);
            } else if(!renderer.draw_room(vertices,3,indices,3,camera.view_projection,white,
                -1,true,true,nullptr,nullptr,false,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,effect.blend_destination==10u))return reject("triangle-submit",&effect);
            ++owner.submitted_batches;
            continue;
        }
        // bhDraw024 alternates bright8/10 and delayed smoke11/3 within
        // one effect. Validate submitted blend intent, not an effect-ID guess.
        const bool supported_blend=(effect.blend_source==8u &&
            (effect.blend_destination==3u || effect.blend_destination==6u || effect.blend_destination==10u)) ||
            (effect.blend_source==11u && effect.blend_destination==3u) ||
            ((grenade_muzzle || launcher_trail) && effect.blend_source==9u && effect.blend_destination==10u);
        if (effect.texture_stream == UINT32_MAX || !supported_blend) return reject("sprite-material",&effect);
        const bool source_system=source_packet && effect.texture_stream==UINT32_MAX-1u;
        unsigned slot = 0;
        if(source_system)slot=owner.texture_count; // Reached live decode, never an old compatibility cache hit.
        for (; !source_system && slot < owner.texture_count; ++slot)
            if (owner.textures[slot].stream == effect.texture_stream &&
                owner.textures[slot].slot == effect.texture_slot) break;
        if (slot == owner.texture_count) {
            const bool append=slot<owner.textures.size();
            if(!append) {
                /* Logical queues do not own persistent GPU lanes. Complete
                 * prior ordinary/custom borrows before rebinding a cache lane. */
                if(!flush())return false;
                slot=i%static_cast<unsigned>(owner.textures.size());
            }
            RecvxNativeRoomEffectPresenter::Texture staged{effect.texture_stream,effect.texture_slot,{}};
            const bool system_texture = effect.texture_stream == UINT32_MAX - 1u;
            if (system_texture) {
                if(!effect_system_texture(renderer,effect.texture_slot,staged.lease))
                    return reject("texture-live-decode-upload",&effect);
            } else if(!renderer.room_model_texture_acquire(generation,effect.texture_stream,effect.texture_slot,
                    staged.lease))return reject("texture-acquire",&effect);
            /* No raw/decoded CPU pointer escapes this point. The lease owns
             * immutable device views; scratch lanes are only submission slots. */
            if(!renderer.texture_lease_bind(staged.lease,
                recvx::QuadRenderer::room_effect_texture_slot+slot))return reject("texture-bind",&effect);
            owner.textures[slot] = std::move(staged);
            if(append)++owner.texture_count;
            std::fprintf(stderr, "Native room effect texture published: generation=%llu stream=%u local_slot=%u gpu_slot=%u\n",
                static_cast<unsigned long long>(generation), effect.texture_stream,
                effect.texture_slot, recvx::QuadRenderer::room_effect_texture_slot + slot);
        }
        if(!renderer.texture_lease_bind(owner.textures[slot].lease,
            recvx::QuadRenderer::room_effect_texture_slot+slot))return reject("texture-borrow-retired",&effect);
        const float angle = float(effect.angle_z & 65535) * (6.283185307179586f / 65536.0f);
        const float sn = std::sin(angle), cs = std::cos(angle);
        float particle_fog=255.0f;
        if(world_fog && particle_sprite) {
            // njPtclDrawSprite copies the projected center's fog to both ends.
            const float *vp=camera.view_projection;
            const float z=effect.position[0]*vp[3]+effect.position[1]*vp[7]+effect.position[2]*vp[11]+vp[15];
            if(recvx_room_fog_sample(&draw_view.fog,z,fog_enabled,&particle_fog,nullptr,0))
                return reject("particle-sprite-fog-table",&effect);
        }
        recvx::RoomVertex vertices[4] = {};
        for (unsigned corner = 0; corner < 4; ++corner) {
            const float lx = effect.local_position[corner][0] * effect.scale[0];
            const float ly = effect.local_position[corner][1] * effect.scale[1];
            const float x = lx * cs - ly * sn, y = lx * sn + ly * cs;
            float world[3] = {};
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (effect.world_space)
                    world[axis] = effect.position[axis] + effect.local_position[corner][axis] * effect.scale[axis];
                else
                    world[axis] = effect.position[axis] + x * camera.view_matrix[axis * 4] +
                        y * camera.view_matrix[axis * 4 + 1];
            }
            vertices[corner] = {world[0], world[1], world[2], 0, 0, 1,
                effect.uv[corner][0], effect.uv[corner][1]};
            if(source_packet)vertices[corner].fog=effect.corner_fog[corner];
            else if(effect.fog_override)vertices[corner].fog=effect.fog_power;
            else if(particle_sprite)vertices[corner].fog=particle_fog;
            else if(world_fog) {
                const float view_z=world[0]*camera.view_projection[3]+
                    world[1]*camera.view_projection[7]+world[2]*camera.view_projection[11]+
                    camera.view_projection[15];
                if(recvx_room_fog_sample(&draw_view.fog,view_z,fog_enabled,
                    &vertices[corner].fog,nullptr,0))return reject("world-effect-fog-table",&effect);
            }
            if(effect.vertex_colors) {
                const uint32_t tint=effect.corner_color[corner];
                if(source_packet) {
                    /* Consume emitted RGBA words; the source already halves
                     * bytes. Applying ceil-half here would duplicate producer. */
                    for(unsigned channel=0;channel<4;++channel) {
                        if(effect.source_rgba[corner][channel]>128u)
                            return reject("source3d-rgba",&effect);
                        vertices[corner].tint[channel]=float(effect.source_rgba[corner][channel])/128.0f;
                    }
                } else {
                    vertices[corner].tint[0]=float((tint>>16)&255u)/255.0f;
                    vertices[corner].tint[1]=float((tint>>8)&255u)/255.0f;
                    vertices[corner].tint[2]=float(tint&255u)/255.0f;
                    vertices[corner].tint[3]=std::fmin(1.0f,float(tint>>24)/128.0f);
                }
            }
        }
        aircraft_background_texel_centres(draw_view,effect,vertices);
        cinematic_background_cover(renderer,draw_view,effect,vertices);
        const uint16_t indices[6] = {0, 1, 2, 2, 1, 3};
        const uint32_t c = effect.color;
        float color[4] = {float((c >> 16) & 255u) / 255.0f,
            float((c >> 8) & 255u) / 255.0f, float(c & 255u) / 255.0f,
            float(c >> 24) / 255.0f};
        if(particle_sprite || albinoid_light || albinoid_arc || zombie_blood_sprite) {
            // njPtclDrawSprite and both njDrawTextureSub3D variants use ceil(byte/2).
            for(unsigned channel=0;channel<4u;++channel) {
                const unsigned shift=channel==3u?24u:16u-channel*8u;
                color[channel]=float((((c>>shift)&255u)+1u)>>1)/128.0f;
            }
        }
        const int gpu_slot=recvx::QuadRenderer::room_effect_texture_slot+slot;
        const bool ice_texture=renderer.source_ice_texture(gpu_slot,camera.clip_ice!=0);
        /* GS alpha_tbl[8][3] == [8][6] ==0x44 (straight alpha).
         * [8][10]==0x48 is additive. Keep legacy callers' old mapping separate. */
        const bool attack_sprite=effect.id==149u || effect.id==252u || effect.id==259u ||
            (effect.id>=263u && effect.id<=265u) || effect.id==269u || effect.id==273u || effect.id==274u || effect.id==275u ||
            effect.id==350u || effect.id==351u || effect.id==397u;
        const bool aircraft_exhaust=effect.id==248u && effect.blend_source==8u && effect.blend_destination==3u;
        const bool source_alpha=source_packet || effect.id==253u || effect.id==267u || gas_sheet || effect.id==191u || effect.id==203u || effect.id==207u || effect.id==260u ||
            scripted_sprite || aircraft_exhaust || attack_sprite || room_dust_sprite || mince_sprite || zombie_blood_sprite ||
            grenade_muzzle || grenade_sprite || blast_sprite;
        const bool additive=effect.blend_destination==10u || (!source_alpha && effect.blend_destination==3u);
        if(snow) {
            // The source custom draw uses nearest filtering and ordinary 3D
            // OT insertion, with independent reciprocal depth for each flake.
            if(!effect.world_space || !effect.vertex_colors || source_packet ||
               effect.blend_source!=8u || effect.blend_destination!=6u ||
               !draw_view.valid || draw_view_generation!=generation || !draw_view_serial)
                return reject("snow-material-view-owner",&effect);
            if(!flush())return false;
            RecvxCnkPacketVertex corners[4]{};
            unsigned clip=15u;
            bool saturate_near=effect.type==1u || effect.type==3u;
            for(unsigned corner=0;corner<4u;++corner) {
                const auto &v=vertices[corner];
                const auto *vp=camera.view_projection;
                const float w=v.x*vp[3]+v.y*vp[7]+v.z*vp[11]+vp[15];
                const float x=v.x*vp[0]+v.y*vp[4]+v.z*vp[8]+vp[12];
                const float y=v.x*vp[1]+v.y*vp[5]+v.z*vp[9]+vp[13];
                if(!std::isfinite(w) || !std::isfinite(x) || !std::isfinite(y))
                    return reject("snow-projection-numeric",&effect);
                if(w<=0.0f)break;
                // Ps2AddPrim3D tests view Z in the fixed GS clip domain.
                const float gs_clip_z=(w-2048.0625f)+w*0.062501907f;
                saturate_near=saturate_near && w<camera.clip_near &&
                    gs_clip_z>=-2047.0f && gs_clip_z<=2047.0f;
                corners[corner].stq[2]=1.0f/w;
                clip&=(x < -w ? 1u : 0u) | (x > w ? 2u : 0u) |
                      (y < -w ? 4u : 0u) | (y > w ? 8u : 0u);
                const uint32_t tint=effect.corner_color[corner];
                vertices[corner].tint[3]=float(((tint>>24)+1u)>>1)/128.0f;
            }
            if(clip || corners[3].stq[2]<=0.0f)continue;
            const float *snow_projection=camera.view_projection;
            float saturated_projection[16];
            if(saturate_near) {
                // Facing flakes share view depth. Preserve clip X/Y/W and true
                // reciprocal depth for the OT; saturate only the packed GS Z.
                std::memcpy(saturated_projection,snow_projection,sizeof(saturated_projection));
                constexpr float max_gs_depth=65534.0f/65535.0f;
                for(unsigned row=0;row<16u;row+=4u)
                    saturated_projection[row+2u]=saturated_projection[row+3u]*max_gs_depth;
                snow_projection=saturated_projection;
            }
            recvx::RoomFog snow_fog{};
            snow_fog.enabled=fog_enabled;
            snow_fog.color=fog_color;
            snow_fog.far_z=draw_view.fog.far_z;
            if(renderer.source_ot_active()) {
                uint32_t key=0;const char *reason=nullptr;
                if(recvx_cnk_packet_key_3d(draw_view.depth_coefficients,corners,4u,ice_texture,&key,&reason))
                    return reject(reason?reason:"snow-ot-key",&effect);
                recvx::QuadRenderer::SourceDrawScope snow_scope{};uint64_t serial=0;
                if(!recvx_native_source_ot_identity(draw_view,snow_scope,serial))
                    return reject("snow-ot-identity",&effect);
                const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*4u,true,
                    generation,draw_view_serial,serial,snow_scope};
                if(!renderer.draw_source_packet(packet,vertices,4,indices,6,snow_projection,color,
                    gpu_slot,true,false,&snow_fog,nullptr,true,
                    recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,
                    nullptr,false,true))return reject("snow-ot-submit",&effect);
            } else if(!renderer.draw_room(vertices,4,indices,6,snow_projection,color,
                gpu_slot,true,false,&snow_fog,nullptr,true,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,
                nullptr,nullptr,false,true))return reject("snow-submit",&effect);
            ++owner.submitted_batches;continue;
        }
        if((effect.id==301u || mince_sprite || effect.id==256u || effect.id==267u || gas_sheet || effect.id==191u || effect.id==203u || effect.id==207u ||
            effect.id==303u || effect.id==305u || effect.id==306u || effect.id==307u || effect.id==260u || effect.id==225u ||
            scripted_sprite || attack_sprite || room_dust_sprite || shotgun_muzzle || rap_blood ||
            grenade_muzzle || grenade_sprite || blast_sprite || launcher_flash || launcher_fragment ||
            (albinoid_arc && renderer.source_ot_active())) && !source_packet) {
            /* Actor-owned quads use the room texture and the same OT as
             * room geometry. Immediate draws would precede that geometry.
             * The original 8/3 blend is straight alpha. */
            if(!flush())return false;
            if((effect.blend_source!=8u && !grenade_muzzle && !blast_smoke && !launcher_trail) ||
               (effect.blend_destination!=3u && effect.blend_destination!=6u && effect.blend_destination!=10u) ||
               !draw_view.valid || draw_view_generation!=generation || !draw_view_serial)
                return reject("jet-material-view-owner",&effect);
            const float white[4]={1,1,1,1};
            for(unsigned corner=0;corner<4u;++corner) {
                const uint32_t tint=effect.vertex_colors?effect.corner_color[corner]:effect.color;
                vertices[corner].tint[0]=float((((tint>>16)&255u)+1u)>>1)/128.0f;
                vertices[corner].tint[1]=float((((tint>>8)&255u)+1u)>>1)/128.0f;
                vertices[corner].tint[2]=float(((tint&255u)+1u)>>1)/128.0f;
                vertices[corner].tint[3]=float(((tint>>24)+1u)>>1)/128.0f;
            }
            recvx::RoomFog sprite_fog{};
            sprite_fog.enabled=fog_enabled;
            sprite_fog.color=fog_color;
            sprite_fog.far_z=draw_view.fog.far_z;
            const recvx::RoomFog *fog=world_fog?&sprite_fog:nullptr;
            // E12 / E14 turn even world-space flames towards cam.mtx. Use
            // three fixed world axes anchored at the same feet. Retain the
            // original four corners for the OT key. Charge all emitted vertices.
            recvx::RoomVertex flame[12];
            constexpr uint16_t crossed_indices[]={0,1,2,2,1,3,4,5,6,6,5,7,8,9,10,10,9,11};
            const bool fire=effect.id==263u || effect.id==269u;
            bool crossed=false;
            if(fire && draw_view.shoulder_view && !draw_view.event_camera_active &&
               !draw_view.mirror_phase && !full_ot && crossed_flames<48u) {
                const auto &base=effect.position;
                const auto &vp=camera.view_projection;
                const float depth=base[0]*vp[3]+base[1]*vp[7]+base[2]*vp[11]+vp[15];
                const float dx=vertices[1].x-vertices[0].x, dz=vertices[1].z-vertices[0].z;
                const float radius=0.5f*std::sqrt(dx*dx+dz*dz);
                const float rise=vertices[0].y-vertices[2].y;
                if(depth>radius+0.1f && depth<18.0f && radius>0.005f && std::fabs(rise)>0.01f) {
                    constexpr float axes[][2]={{1,0},{0.5f,0.8660254f},{-0.5f,0.8660254f}};
                    for(unsigned plane=0;plane<3;++plane)for(unsigned corner=0;corner<4;++corner) {
                        auto &v=flame[plane*4+corner];
                        v=vertices[corner];
                        const bool tip=corner<2;
                        const float half_width=radius*(tip?0.74f:1.0f);
                        const float side=(corner&1u)?half_width:-half_width;
                        v.x=base[0]+side*axes[plane][0];
                        v.z=base[2]+side*axes[plane][1];
                        v.y=vertices[2].y+(tip?rise*(1.0f-0.08f*float(plane)):0.0f);
                        v.tint[3]*=0.68f;
                    }
                    crossed=true;
                    ++crossed_flames;
                }
            }
            const auto *geometry=crossed?flame:vertices;
            const auto *topology=crossed?crossed_indices:indices;
            const unsigned vertex_count=crossed?12u:4u,index_count=crossed?18u:6u;
            const bool linear=rap_blood ? effect.source_filter!=0u :
                effect.id!=260u && effect.id!=25u && !launcher_flash;
            const auto source_blend=blast_smoke ?
                recvx::QuadRenderer::SourceBlend::DestinationAttenuate : recvx::QuadRenderer::SourceBlend::Existing;
            if(renderer.source_ot_active()) {
                RecvxCnkPacketVertex corners[4]{};
                float depth_sum=0.0f;
                for(unsigned corner=0;corner<4u;++corner) {
                    const auto &v=vertices[corner];
                    const float w=v.x*camera.view_projection[3]+v.y*camera.view_projection[7]+
                        v.z*camera.view_projection[11]+camera.view_projection[15];
                    /* The ordinary source draw drops a quad whose corner is
                     * behind the eye. Keep this a normal drop, not an error. */
                    if(!std::isfinite(w))return reject("jet-projection-numeric",&effect);
                    if(gas_sheet)depth_sum+=w;
                    else {
                        if(w<=0.0f) { corners[0].stq[2]=-1.0f;break; }
                        corners[corner].stq[2]=1.0f/w;
                    }
                }
                if(corners[0].stq[2]<0.0f)continue;
                uint32_t key=0;const char *reason=nullptr;
                // Double1P clips individual triangles and orders by the mean
                // view Z of the original strip. D3D clips this world quad.
                const int keyed=gas_sheet?recvx_cnk_packet_key_view_z(depth_sum*0.25f,ice_texture,&key,&reason):
                    recvx_cnk_packet_key_3d(draw_view.depth_coefficients,corners,4u,ice_texture,&key,&reason);
                if(keyed)return reject(reason?reason:"effect-ot-key",&effect);
                recvx::QuadRenderer::SourceDrawScope jet_scope{};uint64_t jet_serial=0;
                if(!recvx_native_source_ot_identity(draw_view,jet_scope,jet_serial))
                    return reject("jet-ot-identity",&effect);
                recvx::QuadRenderer::SourcePacket packet{key,80u+48u*vertex_count,true,
                    generation,draw_view_serial,jet_serial,jet_scope};
                if(blast_sprite || effect.id==18u || effect.id==131u) {
                    packet.blast=true;
                    packet.eye_x=camera.source_view.eye[0];
                    packet.eye_z=camera.source_view.eye[2];
                }
                if(!renderer.draw_source_packet(packet,geometry,vertex_count,topology,index_count,camera.view_projection,white,
                    gpu_slot,true,linear,fog,nullptr,true,
                    recvx::QuadRenderer::TextureAlphaRange::Byte128,additive,true,
                    nullptr,false,true,false,source_blend))return reject("jet-ot-submit",&effect);
#ifndef RECVX_DISTRIBUTION
                trace_effect_quad(owner,draw_view,effect,geometry,camera.view_projection,jet_serial,key);
#endif
            } else if(!renderer.draw_room(geometry,vertex_count,topology,index_count,camera.view_projection,white,
                gpu_slot,true,linear,fog,nullptr,true,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,additive,true,
                nullptr,nullptr,false,true,source_blend))return reject("jet-submit",&effect);
            if(gas_sheet) {
                const unsigned lane=effect.type ? 1u : 0u;
                ++gas_packets[lane];
                if(!gas_sample[lane])gas_sample[lane]=&effect;
            }
            ++owner.submitted_batches;continue;
        }
        if(source_packet) {
            const auto source_blend=effect.blend_source==11u ?
                recvx::QuadRenderer::SourceBlend::DestinationAttenuate : recvx::QuadRenderer::SourceBlend::Existing;
            if(!flush())return false;
            /* Standard gameplay OT uses alpha>=128 Z writes with
             * FB_ONLY for alpha-fail. Reuse the explicit per-draw
             * translation; global OT bucket equivalence stays open. */
            recvx::RoomFog source_fog{};
            source_fog.enabled=effect.source_fog_enabled!=0;
            source_fog.color=effect.source_fog_color;
            source_fog.far_z=draw_view.fog.far_z;
            /* Use the same effective VP as the source C/fog borrow, including
             * heat. The renderer applies world framing and temporal jitter. */
            if(full_ot) {
                if(effect.source_primitive!=UINT64_C(0x3E000000000000))
                    return reject("source3d-full-primitive",&effect);
                RecvxCnkPacketVertex raw_corners[4]{};
                for(unsigned corner=0;corner<4u;++corner)
                    raw_corners[corner].stq[2]=effect.source_packet_q[corner];
                uint32_t key=0;const char *reason=nullptr;
                if(recvx_cnk_packet_key_3d(draw_view.depth_coefficients,raw_corners,4u,ice_texture,&key,&reason))
                    return reject(reason?reason:"source3d-full-key",&effect);
                const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*4u,true,
                    generation,draw_view_serial,draw_serial,scope};
                if(!renderer.draw_source_packet(packet,vertices,4,indices,6,effect.source_view_projection,color,
                    gpu_slot,true,effect.source_filter!=0,&source_fog,nullptr,true,
                    recvx::QuadRenderer::TextureAlphaRange::Byte128,additive,true,
                    nullptr,false,true,false,source_blend))return reject("source3d-full-ot-submit",&effect);
#ifndef RECVX_DISTRIBUTION
                trace_effect_quad(owner,draw_view,effect,vertices,effect.source_view_projection,draw_serial,key);
#endif
            } else if(!renderer.draw_room(vertices,4,indices,6,effect.source_view_projection,color,
                gpu_slot,true,effect.source_filter!=0,&source_fog,nullptr,true,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,additive,true,
                nullptr,nullptr,false,true,source_blend))
                return reject("source3d-submit",&effect);
            ++owner.submitted_batches;continue;
        }
        // bhEff_PtclSpriteDrawB selects point filtering before drawing ID302.
        // Flush at material changes to preserve adjacent primitive order.
        const bool linear=!particle_sprite;
        if((!owner.lines.empty() || (!owner.vertices.empty() &&
            (batch_slot!=gpu_slot || batch_additive!=additive || batch_linear!=linear ||
             std::memcmp(batch_color,color,sizeof(color)) ||
             batch_fog.enabled!=fog_enabled || batch_fog.material_override!=(effect.fog_override!=0) ||
             (fog_enabled && batch_fog.color!=fog_color) ||
             owner.vertices.size()+4u>65532u))) && !flush())return false;
        batch_slot=gpu_slot;batch_additive=additive;batch_linear=linear;
        batch_fog.enabled=fog_enabled;batch_fog.color=fog_color;
        batch_fog.material_override=effect.fog_override!=0;
        batch_fog.far_z=draw_view.fog.far_z;
        std::memcpy(batch_color,color,sizeof(color));
        const auto first=static_cast<uint16_t>(owner.vertices.size());
        owner.vertices.insert(owner.vertices.end(),vertices,vertices+4);
        for(auto index:indices)owner.indices.push_back(static_cast<uint16_t>(first+index));
    }
    if(draw_view.valid && draw_view.stage==0u && draw_view.room==15u &&
       !draw_view.room_case && draw_view.game_frame%30u==0u) {
        for(unsigned lane=0;lane<2u;++lane) {
            const auto *sample=gas_sample[lane];
            if(!sample)continue;
            std::fprintf(stderr,"Native gas presentation: room=0/15/0 generation=%llu view=%llu "
                "game_frame=%u frame=%d task=%d script_pc=0x%x lane=%s packets=%u stream=%u slot=%u argb=0x%08x\n",
                static_cast<unsigned long long>(generation),static_cast<unsigned long long>(draw_view_serial),
                draw_view.game_frame,draw_view.frame,draw_view.task,draw_view.script_pc,
                lane ? "sheet" : "jet",gas_packets[lane],
                sample->texture_stream,static_cast<unsigned>(sample->texture_slot),sample->color);
        }
    }
    if(draw_view.valid && draw_view.stage==5u && draw_view.room==0u &&
       draw_view.room_case==1u && draw_view.frame%120==0)
        std::fprintf(stderr,"Native aircraft mist presentation: generation=%llu frame=%d camera=%u packets=%u owner=original203-texture60\n",
            static_cast<unsigned long long>(generation),draw_view.frame,
            draw_view.event_camera_number,aircraft_mist_packets);
    if(!flush())return false;
    return renderer.debug_errors() == 0 || reject("device-diagnostics",nullptr);
}

bool recvx_native_room_effect_frame_present3d(RecvxNativeRoomEffectPresenter &owner)
{
    auto &frame=effect_frame_active(owner);
    if(!owner.renderer || frame.state!=EffectFrameState::Presenting || frame.present_phase!=0u ||
       !effect_frame_committed(owner))
        return effect_frame_refuse(owner,"present3d-phase")==0;
    auto &renderer=*owner.renderer;
    for(const auto &command:frame.draws3d) {
        const auto &draw=command.draw;
        if(!effect_frame_token(frame,command.token,draw.texture_stream,draw.texture_slot) ||
           draw.source_generation!=frame.view.generation || draw.source_view_serial!=frame.view.view_serial ||
           draw.source_draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) || draw.source_filter>1u ||
           draw.line || draw.triangle || !draw.world_space || !draw.vertex_colors ||
           draw.color!=UINT32_MAX || draw.fog_override ||
           draw.source_fog_enabled>1u ||
           (command.family==1u ? (!draw.source_trs || draw.bg_opaque ||
               !((draw.blend_source==8u && (draw.blend_destination==3u ||
                   draw.blend_destination==6u || draw.blend_destination==10u)) ||
                 (draw.blend_source==11u && draw.blend_destination==3u))) :
               (!draw.bg_opaque || draw.source_trs || draw.blend_source!=8u || draw.blend_destination!=6u)))
            return effect_frame_refuse(owner,"present3d-packet")==0;
        const auto &lease=frame.leases[static_cast<size_t>(command.token-1)].lease;
        /* A lane is rebound only after the previous immediate draw submitted. */
        const unsigned slot=recvx::QuadRenderer::room_effect_texture_slot;
        if(!renderer.texture_lease_bind(lease,slot))
            return effect_frame_refuse(owner,"present3d-lease-bind")==0;
        const bool ice_texture=renderer.source_ice_texture(static_cast<int>(slot),frame.view.camera.clip_ice!=0);
        recvx::RoomVertex vertices[4]{};
        for(unsigned corner=0;corner<4u;++corner) {
            const float *position=draw.local_position[corner];
            vertices[corner]={draw.position[0]+position[0]*draw.scale[0],
                draw.position[1]+position[1]*draw.scale[1],draw.position[2]+position[2]*draw.scale[2],
                0,0,1,draw.uv[corner][0],draw.uv[corner][1]};
            vertices[corner].fog=draw.corner_fog[corner];
            for(unsigned channel=0;channel<4u;++channel) {
                if(draw.source_rgba[corner][channel]>128u)
                    return effect_frame_refuse(owner,"present3d-rgba")==0;
                vertices[corner].tint[channel]=float(draw.source_rgba[corner][channel])/128.0f;
            }
        }
        aircraft_background_texel_centres(frame.view,draw,vertices);
        cinematic_background_cover(renderer,frame.view,draw,vertices);
        const uint16_t indices[6]={0,1,2,2,1,3};const float white[4]={1,1,1,1};
        recvx::RoomFog fog{};fog.enabled=draw.source_fog_enabled!=0;fog.color=draw.source_fog_color;
        fog.far_z=frame.view.fog.far_z;
        const auto source_blend=draw.blend_source==11u ?
            recvx::QuadRenderer::SourceBlend::DestinationAttenuate : recvx::QuadRenderer::SourceBlend::Existing;
        if(renderer.source_ot_active()) {
            if(draw.source_primitive!=UINT64_C(0x3E000000000000))
                return effect_frame_refuse(owner,"present3d-primitive")==0;
            RecvxCnkPacketVertex raw[4]{};
            for(unsigned corner=0;corner<4u;++corner)raw[corner].stq[2]=draw.source_packet_q[corner];
            uint32_t key=0;const char *reason=nullptr;
            if(recvx_cnk_packet_key_3d(frame.view.depth_coefficients,raw,4u,ice_texture,&key,&reason))
                return effect_frame_refuse(owner,reason?reason:"present3d-key")==0;
            recvx::QuadRenderer::SourceDrawScope scope{};uint64_t serial=0;
            if(!recvx_native_source_ot_identity(frame.view,scope,serial) || serial!=draw.source_draw_serial)
                return effect_frame_refuse(owner,"present-packet-scope")==0;
            const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*4u,true,
                draw.source_generation,draw.source_view_serial,draw.source_draw_serial,scope};
            if(!renderer.draw_source_packet(packet,vertices,4,indices,6,draw.source_view_projection,white,
                static_cast<int>(slot),true,draw.source_filter!=0,&fog,nullptr,true,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,draw.blend_destination==10u,true,
                nullptr,false,true,false,source_blend))return effect_frame_refuse(owner,"present3d-ot-submit")==0;
#ifndef RECVX_DISTRIBUTION
            trace_effect_quad(owner,frame.view,draw,vertices,draw.source_view_projection,serial,key);
#endif
        } else if(!renderer.draw_room(vertices,4,indices,6,draw.source_view_projection,white,
            static_cast<int>(slot),true,draw.source_filter!=0,&fog,nullptr,true,
            recvx::QuadRenderer::TextureAlphaRange::Byte128,draw.blend_destination==10u,true,
            nullptr,nullptr,false,true,source_blend))return effect_frame_refuse(owner,"present3d-submit")==0;
    }
    if(renderer.debug_errors())return effect_frame_refuse(owner,"present3d-device")==0;
    frame.present_phase=1;
    return true;
}

bool recvx_native_room_effect_frame_present2d(RecvxNativeRoomEffectPresenter &owner)
{
    auto &frame=effect_frame_active(owner);
    if(!owner.renderer || frame.state!=EffectFrameState::Presenting || frame.present_phase!=1u ||
       !effect_frame_committed(owner))
        return effect_frame_refuse(owner,"present2d-phase")==0;
    auto &renderer=*owner.renderer;
    for(const auto &command:frame.draws2d) {
        const auto &draw=command.draw;
        if(!effect_frame_token(frame,command.token,draw.texture_stream,draw.texture_slot) ||
           draw.source_generation!=frame.view.generation || draw.source_view_serial!=frame.view.view_serial ||
           draw.source_draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) || draw.source_filter>1u ||
           draw.blend_source!=8u || draw.blend_destination!=6u)
            return effect_frame_refuse(owner,"present2d-packet")==0;
        const unsigned slot=recvx::QuadRenderer::effect_texture_slot;
        const auto &source=frame.leases[static_cast<size_t>(command.token-1)];
        bool desk=false;
        if(!renderer.texture_lease_bind(sprite_lease(owner,frame.view,source,draw,desk),slot))
            return effect_frame_refuse(owner,"present2d-lease-bind")==0;
        const bool ice_texture=renderer.source_ice_texture(static_cast<int>(slot),frame.view.camera.clip_ice!=0);
        /* Keep the established bind -> clip-value refusal boundary. */
        const auto &camera=frame.view.camera;
        if(!camera.valid || !std::isfinite(camera.clip_near) || !std::isfinite(camera.clip_far) ||
           camera.clip_near<1.0f || camera.clip_far<=camera.clip_near || camera.clip_far>65535.0f)
            return effect_frame_refuse(owner,"present2d-source-clip")==0;
        recvx::RoomVertex vertices[4]{};
        for(unsigned corner=0;corner<4u;++corner) {
            if(!std::isfinite(draw.position[corner][2]) || draw.position[corner][2]<1.0f)
                return effect_frame_refuse(owner,"present2d-source-z")==0;
            vertices[corner]={draw.position[corner][0]/(frame.view.screen_width*0.5f)-1.0f,
                1.0f-draw.position[corner][1]/240.0f,65534.0f/65535.0f,
                0,0,1,draw.uv[corner][0],draw.uv[corner][1]};
            const uint32_t color=draw.corner_color[corner];
            for(unsigned channel=0;channel<4u;++channel) {
                const unsigned shift=channel==3u?24u:16u-channel*8u;
                vertices[corner].tint[channel]=float((((color>>shift)&255u)+1u)>>1)/128.0f;
            }
        }
        if(desk)desk_coordinates(renderer,vertices);
        const uint16_t indices[6]={0,1,2,2,1,3};const float white[4]={1,1,1,1};
        if(renderer.source_ot_active()) {
            if(draw.source_primitive!=UINT64_C(0x2E000000000000))
                return effect_frame_refuse(owner,"present2d-primitive")==0;
            uint32_t key=0;const char *reason=nullptr;
            if(recvx_cnk_packet_key_2d(frame.view.depth_coefficients,draw.source_packet_last_z,ice_texture,&key,&reason))
                return effect_frame_refuse(owner,reason?reason:"present2d-key")==0;
            recvx::QuadRenderer::SourceDrawScope scope{};uint64_t serial=0;
            if(!recvx_native_source_ot_identity(frame.view,scope,serial) || serial!=draw.source_draw_serial)
                return effect_frame_refuse(owner,"present-packet-scope")==0;
            const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*4u,true,
                draw.source_generation,draw.source_view_serial,draw.source_draw_serial,scope,false,
                (frame.view.full_heat_scope || frame.view.mirror_phase)?recvx::QuadRenderer::Source2DDomain::FullScene:
                    recvx::QuadRenderer::Source2DDomain::OrdinaryUI};
            if(!renderer.draw_source_packet(packet,vertices,4,indices,6,nullptr,white,static_cast<int>(slot),
                true,draw.source_filter!=0,nullptr,nullptr,true,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,nullptr,true))
                return effect_frame_refuse(owner,"present2d-ot-submit")==0;
        } else if(!renderer.draw_room(vertices,4,indices,6,nullptr,white,static_cast<int>(slot),
            true,draw.source_filter!=0,nullptr,nullptr,true,
            recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,nullptr,nullptr,true))
            return effect_frame_refuse(owner,"present2d-submit")==0;
    }
    for(const auto &command:frame.draws_crane) {
        const auto &draw=command.draw;
        const bool textured=(draw.primitive&UINT64_C(0x8000000000000))!=0;
        if(!renderer.source_ot_active() || draw.generation!=frame.view.generation ||
           draw.view_serial!=frame.view.view_serial || draw.draw_serial!=recvx_monitor_effect_packet_serial(&frame.view) ||
           !effect_frame_token(frame,command.token,draw.texture_stream,draw.texture_slot) ||
           draw.filter>1u || draw.blend_source!=8u || draw.blend_destination!=6u ||
           draw.count!=(textured?4u:3u) ||
           draw.primitive!=(textured?UINT64_C(0x2e800000000000):UINT64_C(0x26800000000000)))
            return effect_frame_refuse(owner,"present-crane-packet")==0;
        const unsigned slot=recvx::QuadRenderer::effect_texture_slot;
        if(textured && !renderer.texture_lease_bind(frame.leases[static_cast<size_t>(command.token-1)].lease,slot))
            return effect_frame_refuse(owner,"present-crane-lease-bind")==0;
        recvx::RoomVertex vertices[4]{};
        for(unsigned i=0;i<draw.count;++i) {
            const auto &input=draw.vertices[i];
            if(!std::isfinite(input.xyz[0]) || !std::isfinite(input.xyz[1]) ||
               !std::isfinite(input.xyz[2]) || input.xyz[2]==0.0f)
                return effect_frame_refuse(owner,"present-crane-depth")==0;
            const float depth=frame.view.depth_coefficients[0]+
                frame.view.depth_coefficients[1]/input.xyz[2];
            if(!std::isfinite(depth))return effect_frame_refuse(owner,"present-crane-depth-numeric")==0;
            vertices[i]={(input.xyz[0]-1728.0f)/(frame.view.screen_width*0.5f)-1.0f,
                1.0f-(input.xyz[1]-1808.0f)/240.0f,depth<0.0f?0.0f:depth>65534.0f?1.0f:depth/65535.0f,
                0,0,1,input.stq[0],input.stq[1]};
            for(unsigned channel=0;channel<4u;++channel) {
                const uint32_t maximum=channel==3u?128u:(textured?127u:255u);
                if(input.rgba[channel]>maximum)return effect_frame_refuse(owner,"present-crane-rgba")==0;
                vertices[i].tint[channel]=float(input.rgba[channel])/128.0f;
            }
        }
        const uint16_t indices[6]={0,1,2,0,2,3};const float white[4]={1,1,1,1};
        uint32_t key=0;const char *key_reason=nullptr;
        const float last_z=draw.vertices[draw.count-1u].xyz[2];
        const bool ice_texture=renderer.source_ice_texture(textured?static_cast<int>(slot):-1,
            frame.view.camera.clip_ice!=0);
        if(recvx_cnk_packet_key_2d(frame.view.depth_coefficients,last_z,ice_texture,&key,&key_reason))
            return effect_frame_refuse(owner,key_reason?key_reason:"present-crane-key")==0;
        recvx::QuadRenderer::SourceDrawScope scope{};uint64_t serial=0;
        if(!recvx_native_source_ot_identity(frame.view,scope,serial) || serial!=draw.draw_serial)
            return effect_frame_refuse(owner,"present-crane-scope")==0;
        // bhDraw137 emits five full-width scanline bands before the reticle and readouts.
        // Fit only their X coordinates to the wide canvas, preserving the original texture phase.
        if(draw.effect_id==137u && draw.subdraw<5u && textured &&
           scope==recvx::QuadRenderer::SourceDrawScope::OrdinaryMain &&
           frame.view.screen_width==640.0f && renderer.wide_scene()) {
            const auto rect=renderer.artwork_rect();
            vertices[0].x=vertices[3].x=rect.left/320.0f-1.0f;
            vertices[1].x=vertices[2].x=rect.right/320.0f-1.0f;
        }
        const recvx::QuadRenderer::SourcePacket packet{key,80u+48u*draw.count,true,
            draw.generation,draw.view_serial,draw.draw_serial,scope,true,
            (frame.view.full_heat_scope || frame.view.mirror_phase)?recvx::QuadRenderer::Source2DDomain::FullScene:
                recvx::QuadRenderer::Source2DDomain::OrdinaryUI};
        if(!renderer.draw_source_packet(packet,vertices,draw.count,indices,
            draw.count==3u?3u:6u,nullptr,white,textured?static_cast<int>(slot):-1,true,draw.filter!=0u,
            nullptr,nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,false,true,
            nullptr,true,false))
            return effect_frame_refuse(owner,"present-crane-submit")==0;
    }
    if(renderer.debug_errors())return effect_frame_refuse(owner,"present2d-device")==0;
    frame.present_phase=2;
    return true;
}

bool recvx_native_room_model_frame_present(RecvxNativeRoomEffectPresenter &owner,unsigned phase)
{
    auto &frame=owner.frame;
    if(!owner.renderer || frame.state!=EffectFrameState::Presenting || !frame.view.model_snapshot_scope ||
       phase>1u || frame.model_present_phase!=phase || frame.model_capture_phase!=2u ||
       (phase==0u?frame.present_phase!=0u:frame.present_phase!=2u) || !effect_frame_committed(owner))
        return effect_frame_refuse(owner,"model-presentation-phase")==0;
    auto &renderer=*owner.renderer;
    recvx::QuadRenderer::SourceDrawScope main_scope{};uint64_t main_serial=0;
    if(!recvx_native_source_ot_identity(frame.view,main_scope,main_serial))return false;
    RecvxRoomCameraView reflected{};
    const auto &plane=frame.view.mirror_plane;
    if(recvx_camera_project_mirror(&frame.view.camera,plane.position,plane.normal,
        frame.view.aspect,0,&reflected))return effect_frame_refuse(owner,"model-mirror-camera")==0;
    for(const auto &model:frame.models[phase]) {
        {
            recvx::QuadRenderer::MotionScope motion(renderer,model.motion_identity);
            recvx::QuadRenderer::ShadowCasterScope caster(renderer,model.shadow_caster,model.shadow_group,
                model.has_anchor?model.anchor:nullptr,model.has_posed_anchor?model.posed_anchor:nullptr);
            for(const auto &batch:model.batches)
                if(!recvx_native_cnk_batch_submit(renderer,batch,frame.view.camera,frame.view))
                    return effect_frame_refuse(owner,"model-normal-prefix")==0;
        }
        if(model.cnk && !(model.model_flags&0x40u)) {
            if(!model.mirror_ordinal || !model.mirror_serial ||
               !renderer.begin_source_model_mirror(frame.sample,frame.view.generation,frame.view.view_serial,
                   main_serial,main_scope,model.mirror_serial,model.mirror_ordinal))
                return effect_frame_refuse(owner,"model-mirror-begin")==0;
            recvx::QuadRenderer::MotionScope motion(renderer,model.motion_identity^0x1000000000ull);
            // Keep the color in source order but never submit a second caster.
            recvx::QuadRenderer::ShadowCasterScope caster(renderer,false);
            for(const auto &batch:model.batches)
                if(!recvx_native_cnk_batch_submit(renderer,batch,reflected,frame.view))
                    return effect_frame_refuse(owner,"model-mirror-prefix")==0;
            if(!renderer.end_source_model_mirror(model.mirror_serial,model.mirror_ordinal))
                return effect_frame_refuse(owner,"model-mirror-end")==0;
        }
    }
    ++frame.model_present_phase;return true;
}

bool recvx_native_room_mirror_frame_present(RecvxNativeRoomEffectPresenter &owner)
{
    auto &main=owner.frame;auto &mirror=owner.mirror;
    if(!owner.renderer || main.state!=EffectFrameState::Presenting || !main.view.mirror_draw_serial ||
       main.model_present_phase!=2u || main.present_phase!=2u || mirror.state!=EffectFrameState::Published ||
       mirror.model_capture_phase!=1u || owner.mirror_presenting || owner.mirror_building)
        return effect_frame_refuse(owner,"final-mirror-phase")==0;
    recvx::QuadRenderer::SourceDrawScope scope{};uint64_t serial=0;
    if(!recvx_native_source_ot_identity(main.view,scope,serial) ||
       !owner.renderer->begin_source_final_mirror(main.sample,main.view.generation,main.view.view_serial,
           serial,scope,mirror.view.mirror_draw_serial))
        return effect_frame_refuse(owner,"final-mirror-begin")==0;
    mirror.state=EffectFrameState::Presenting;owner.mirror_presenting=true;
    for(const auto &model:mirror.models[0]) {
        recvx::QuadRenderer::MotionScope motion(*owner.renderer,model.motion_identity);
        for(const auto &batch:model.batches)
            if(!recvx_native_cnk_batch_submit(*owner.renderer,batch,mirror.view.camera,mirror.view))
                return effect_frame_refuse(owner,"final-mirror-room-prefix")==0;
    }
    if(!recvx_native_room_effect_frame_present3d(owner) || !recvx_native_room_effect_frame_present2d(owner))return false;
    mirror.state=EffectFrameState::Consumed;owner.mirror_presenting=false;return true;
}
