// Main world presentation only. Never modify the camera's published fog,
// original lights, gameplay visibility, or material/packet ownership.
namespace {
// Keep the same scenery through each pan, including pauses and the held last
// key. Only the main static draw list uses this copy of the PS2 hide words.
// Node numbers and camera coverage: ENDING-PROPS-01 (US/JP room models).
void keep_ending_scenery(const RecvxMonitorDrawViewContext &view,
    const RecvxRoomResourceView &room,RecvxRoomCameraView &draw_camera)
{
    if(view.stage!=9u || view.room_case || !view.event_camera_active ||
       view.mirror_phase || view.shoulder_view || draw_camera.hidden_object_words ||
       draw_camera.cut_index!=UINT32_MAX)return;

    const auto keep=[&](std::initializer_list<unsigned> nodes) {
        for(unsigned node:nodes)
            draw_camera.hidden_objects[node/32u]&=~(0x80000000u>>(node&31u));
    };
    const unsigned evc=view.event_camera_number;
    if(view.room==36u && room.event_camera_count==14u &&
       room.model.object_count==94u && room.model_size==298816u) {
        // Corridor sweep and reverse angle. Leave the near partition hidden.
        if(evc==12u)keep({1,2,3,25,26,49,55,73,75});
        if(evc==3u)keep({3});
        return;
    }
    // The two confrontation sequences share geometry, but not EVC numbers.
    if(room.model.object_count!=109u || room.model_size!=351360u)return;
    if(view.room==35u && room.event_camera_count==50u) {
        switch(evc) {
        case 0: keep({1,12,13,15,17,25,26,27,42,75,102}); break;
        case 1: keep({100}); break;
        case 2: keep({0,8,62,63,70,79,99}); break;
        case 5: keep({12,13,14,15,29,30,39,40,41,42,59,60,61,62,63,89,101}); break;
        case 11: keep({1,17,41,47,48,49,50,51,65,66,67,68,82,87}); break;
        case 17: keep({89,96,97}); break;
        }
    } else if(view.room==37u && room.event_camera_count==64u) {
        // EVC 0 starts against node 74. Preserve that cutaway.
        switch(evc) {
        case 0: keep({0,1,2}); break;
        case 1: keep({26,27,81,83,85,88,91,94,95,96,97,98,99,100}); break;
        case 15: keep({42,44,45,46,47,65,66,67,68}); break;
        case 38: keep({7,18,22,23,75,101}); break;
        case 40: keep({65}); break;
        case 50: keep({75}); break;
        case 58: keep({12,13,14,15}); break;
        case 60: keep({9,10,11,44,45,46,47,54,55,56,65,66,67,68,91}); break;
        }
    }
}

struct FogRoom {
    unsigned key, variant_bytes, first, cuts, events;
};
// Keep the historical measurement layout. Both views use the classic column.
struct FogPair { unsigned char classic, legacy_shoulder; };
#include "visibility_table.inc"

// Event can select the destination case while Game still draws the source
// RDX. Fog and fixture tables describe the bound resource, not that request.
unsigned room_visibility_key(const RecvxMonitorDrawViewContext &view,const RecvxRoomResourceView &room)
{
    if(view.stage>9 || view.room>99)return UINT32_MAX;
    unsigned room_case=view.room_case;
    if(room.text_archive_entry) {
        const auto *entry=recvx_room_directory_entry(room.text_archive_entry-1u);
        if(!entry || entry->stage!=view.stage || entry->room!=view.room)return UINT32_MAX;
        room_case=entry->room_case;
    }
    return room_case<=9u ? view.stage*1000u+view.room*10u+room_case : UINT32_MAX;
}

const FogRoom *room_fog_profile(const RecvxMonitorDrawViewContext &view,const RecvxRoomResourceView &room)
{
    const unsigned key=room_visibility_key(view,room);
    if(key==UINT32_MAX)return nullptr;
    // Both outdoor confrontations use the authored Antarctic fog and fades.
    if(key==9350u || key==9370u)return nullptr;
    // Keep the active scenario fog and its fade. Neutral lighting in these
    // same rooms still uses the normal visibility table on return.
    const unsigned rgb=view.fog.color & 0xffffffu;
    const unsigned red=rgb>>16,green=(rgb>>8)&255u,blue=rgb&255u;
    if(view.stage==6u && ((view.room==9u && green>red+48u && green>blue+32u) ||
       (view.room==6u && red>blue+24u && green>blue+24u)))return nullptr;
    const auto *row=std::lower_bound(std::begin(fog_rooms),std::end(fog_rooms),key,
        [](const FogRoom &entry,unsigned value){return entry.key<value;});
    if(row==std::end(fog_rooms) || row->key!=key)return nullptr;
    if(row+1!=std::end(fog_rooms) && row[1].key==key &&
       (room.size==row[1].variant_bytes || (row->cuts!=row[1].cuts && room.counts[0]==row[1].cuts)))++row;
    if(row->cuts!=room.counts[0] || row->events!=room.event_camera_count)return nullptr;
    const bool event=view.event_camera_active!=0;
    const unsigned index=event?view.event_camera_number:view.cut;
    if(index>=(event?row->events:row->cuts))return nullptr;
    return row;
}

bool antarctic_fog_override(unsigned key)
{
    return key==6000u || key==6060u || key==9000u;
}

float room_fog_reduction(const RecvxMonitorDrawViewContext &view,const RecvxRoomResourceView &room)
{
    if(view.shoulder_view && !view.event_camera_active)return view.shoulder_fog_reduction;
    const auto *row=room_fog_profile(view,room);
    if(!row)return 0;
    if(antarctic_fog_override(row->key))return 0.20f;
    const bool event=view.event_camera_active!=0;
    const unsigned index=event?view.event_camera_number:view.cut;
    const auto &pair=fog_shots[row->first+(event?row->cuts:0)+index];
    return 1.0f-0.01f*float(pair.classic);
}

// Freeze the range and reduction together before model and effect capture.
// Only immutable CUT data is cached. Recheck scenario protection every frame.
int prepare_shoulder_fog(void *context,const RecvxMonitorDrawViewContext *view,
                         const RecvxRoomResourceView *room,RecvxRoomFogState *fog,float *reduction)
{
    auto &state=*static_cast<WindowState *>(context);
#ifdef RECVX_INPUT
    if(!state.keyboard.reduced_fog)return 0;
#endif
    const auto *row=room_fog_profile(*view,*room);
    if(!row || !row->cuts)return 0;
    auto &cache=state.shoulder_fog;
    if(cache.generation!=view->generation) {
        WindowState::ShoulderFog next{};
        uint32_t enabled=0;
        char error[128]{};
        if(recvx_room_mean_cut_fog(room,&next.mean,&enabled,error,sizeof(error))!=RECVX_ROOM_OK) {
            std::fprintf(stderr,"Native boundary=camera.shoulder-fog room=%u/%u/%u generation=%llu "
                "view=%llu cut=%u reason=%s\n",view->stage,view->room,view->room_case,
                static_cast<unsigned long long>(view->generation),static_cast<unsigned long long>(view->view_serial),
                view->cut,error);
            return -1;
        }
        unsigned sum=0;
        for(unsigned i=0;i<row->cuts;++i)sum+=fog_shots[row->first+i].classic;
        next.reduction=antarctic_fog_override(row->key)?0.20f:1.0f-0.01f*float(sum)/float(row->cuts);
        // A disabled CUT contributes clear visibility, never a placeholder
        // distance (often -4000) or white colour to the room mean.
        if(enabled && enabled<row->cuts) {
            const float coverage=float(enabled)/float(row->cuts);
            for(float &power:next.mean.table)power=255.0f-(255.0f-power)*coverage;
        }
        next.generation=view->generation;
        cache=next;
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Native shoulder fog: room=%u/%u/%u generation=%llu view=%llu frame=%d "
            "cut=%u enabled=%u/%u near=%.3f far=%.3f base_rgb=%06x retained_pct=%.3f\n",
            view->stage,view->room,row->key%10u,static_cast<unsigned long long>(view->generation),
            static_cast<unsigned long long>(view->view_serial),view->frame,view->cut,enabled,row->cuts,
            cache.mean.near_z,cache.mean.far_z,cache.mean.color&0xffffffu,100.0f*(1.0f-cache.reduction));
#endif
    }
    if(!cache.mean.valid)return 0;
    *fog=cache.mean;
    *reduction=cache.reduction;
    return 1;
}

#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
#include "room_lighting.inc"
#include "chest_lamp.inc"

void flashlight_click(WindowState::Flashlight &lamp) try
{
    // Short spring contact followed by the softer latch impact. Independent
    // deterministic noise avoids touching game RNG or occupying a PS2 SE port.
    std::vector<int16_t> pcm(2880);
    uint32_t noise=73;
    float previous=0;
    for(size_t i=0;i<pcm.size();++i) {
        noise=noise*1664525u+1013904223u;
        const float sample=float(noise>>16)/32768.0f-1;
        const float t=float(i)/48000.0f;
        const float second=t-(lamp.enabled?0.013f:0.019f);
        const float impact=std::exp(-340*t)+(second<0?0:0.64f*std::exp(-190*second));
        const float tone=std::sin(t*(lamp.enabled?17300.0f:12300.0f));
        pcm[i]=static_cast<int16_t>(7800.0f*impact*(sample-previous+0.46f*tone));
        previous=sample;
    }
    auto voice=std::make_unique<recvx::PcmVoice>();
    std::string error;
    if(!voice->open(48000,error) || !voice->play(pcm,0.32f,error)) {
        fprintf(stderr,"Flashlight switch sound unavailable: %s\n",error.c_str());
        return;
    }
    lamp.click=std::move(voice);
} catch (const std::bad_alloc &) {
    // The switch already changed. Only its optional PC sound failed.
    fputs("Flashlight switch sound unavailable: allocation failed\n", stderr);
}

void update_flashlight(WindowState &state,HWND window,recvx::QuadRenderer &renderer,
    const RecvxMonitorDrawViewContext &view,recvx::QuadRenderer::WorldVisibility &output,
    ChestLamp &mount,bool flash)
{
    auto &lamp=state.flashlight;
    if(!state.state_session || !state.keyboard.shoulder_view || state.playing_title_demo) {
        lamp={};
        return;
    }
    if(lamp.click && (lamp.click->completed_buffers() || !lamp.click->healthy()))lamp.click.reset();
    if(!view.shoulder_view || view.event_camera_active || view.full_heat_scope) {
        lamp.cover_serial=0;
        lamp.votes=0;lamp.sampled=false;
        return;
    }
    if(lamp.generation!=view.generation) {
        // Retain the physical switch between rooms. Never carry a measurement
        // across the transition or click again on entry into another dark room.
        lamp.generation=view.generation;
        lamp.cover_serial=lamp.serial=lamp.measurement=0;lamp.votes=0;lamp.sampled=false;
    }
    const bool playing=view.shoulder_hud && view.shoulder_hp>0 && !state.suspended &&
        !state.console.open() && GetForegroundWindow()==window && !recvx_monitor_inventory_ui_active() &&
        !recvx_monitor_options_active() && !recvx_monitor_door_active() && !recvx_monitor_map_frame() &&
        !recvx_monitor_pointer_modal() && !recvx_monitor_typewriter_menu();
    if(playing) {
        const bool manual=lamp.manual_generation && lamp.manual_generation==view.generation;
        if(!manual && !flash) {
            output.meter_generation=view.generation;
            output.meter_serial=view.view_serial;
        }
        if(lamp.serial!=view.view_serial) {
            lamp.serial=view.view_serial;
            float reading=0;
            if(!manual && !flash && renderer.room_brightness(view.generation,lamp.measurement,reading) &&
               lamp.measurement<view.view_serial && view.view_serial-lamp.measurement<=6) {
                lamp.brightness=lamp.sampled?lamp.brightness+0.42f*(reading-lamp.brightness):reading;
                lamp.sampled=true;
                // Pre-grade SDR side strips. Hysteresis and consecutive
                // readings reject short flashes and small changes at doors.
                constexpr float switch_on=0.145f,switch_off=0.20f;
                const bool change=lamp.enabled?lamp.brightness>switch_off:lamp.brightness<switch_on;
                lamp.votes=change?lamp.votes+1:0;
                if(lamp.votes>=(lamp.enabled?5u:3u)) {
                    lamp.enabled=!lamp.enabled;lamp.votes=0;
                    flashlight_click(lamp);
                }
            }
            lamp.strength=std::clamp(lamp.strength+(lamp.enabled?0.23f:-0.15f),0.0f,1.0f);
        }
    }
    else {
        lamp.votes=0;lamp.sampled=false;
    }
    flashlight_pose(lamp,view,mount,output,darkside::lamp_offset(renderer));
}
#endif

struct RoomVisibilityScope {
    recvx::QuadRenderer &renderer;
    bool active=true;
    float beam=0;
    bool meter=false;
    unsigned light_count=0;
    bool attached=false;
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
    ChestLamp mount{};
#endif
    RoomVisibilityScope(recvx::QuadRenderer &target,HWND window,
                        const RecvxMonitorDrawViewContext &view,const RecvxRoomResourceView &room)
        :renderer(target)
    {
        recvx::QuadRenderer::WorldVisibility output{};
#ifdef RECVX_INPUT
        auto *state=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA));
        // Captured shoulder geometry and its reduction belong to the same Game tick.
        if((view.shoulder_view && !view.event_camera_active) || (state && state->keyboard.reduced_fog))
            output.fog_reduction=room_fog_reduction(view,room);
#ifdef RECVX_TITLE_STATE
        if(state) {
            const bool flash=room_lighting(*state,view,room,output);
            update_flashlight(*state,window,renderer,view,output,mount,flash);
            light_count=unsigned(output.lights.count);
            attached=mount.mounted;
        }
#endif
#else
        (void)window;
        output.fog_reduction=room_fog_reduction(view,room);
#endif
        beam=output.beam;meter=output.meter_serial!=0;
        renderer.world_visibility(output);
    }
    void restore() {
        if(active)renderer.world_visibility({});
        active=false;
    }
    ~RoomVisibilityScope(){restore();}
};
}
