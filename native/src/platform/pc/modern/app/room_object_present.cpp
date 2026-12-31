#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "platform/pc/modern/app/room_object_present.h"
#include "wardrobe.h"
#include "cinematic_rig.h"
#include "darkside.h"
#include "platform/pc/modern/app/ui_art.h"
#include "platform/pc/modern/app/cnk_packet_present.h"
#include "cnk_geometry.h"
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/system_flow.h"
#include "versions/ps2/runtime/weapon_fire.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/cnk_strip_host.h"
#include "versions/ps2/runtime/player_control.h"
#include <windows.h>
#include "story_cast.h"
#include "platform/pc/modern/client_paths.h"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <filesystem>
#include <fstream>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

namespace {
#include "steve_finish.inc"

// Fit to the bridge of the nose in head-local bind space. Restrict the
// search to the center of the face, below the bangs and above the jaw.
struct MaskLandmark {
    float y=0.0f,z=-0.35f;
    void include(float x,float height,float depth) {
        if(std::abs(x)<0.08f && height>0.12f && height<0.65f && depth<z) {
            y=height;
            z=depth;
        }
    }
};
}

#include "wardrobe_draw.inc"
#include "darkside_draw.inc"

void recvx_native_room_single_faces(std::vector<recvx::RoomVertex> &triangles,
    std::vector<uint16_t> &indices,const float view[16],uint8_t strip_flags,bool simple)
{
    // PS2 Easy/EasyMulti select modes 0/1 (DoubleMain); only
    // Simple/SimpleMulti select modes 2/3 (SingleMain). Flag 0x10
    // forces DoubleMain in all four modes. See ps2_NinjaCnk.c.
    if(!simple || (strip_flags&0x10u))return;
    size_t kept=0;
    for(size_t i=0;i+2<triangles.size();i+=3) {
        unsigned away=0;
        for(unsigned j=0;j<3;++j) {
            const auto &v=triangles[i+j];
            if(v.nx*view[2]+v.ny*view[6]+v.nz*view[10]>0.0f)++away;
        }
        if(away==3)continue;
        for(unsigned j=0;j<3;++j)triangles[kept++]=triangles[i+j];
    }
    triangles.resize(kept);indices.resize(kept);
    for(size_t i=0;i<kept;++i)indices[i]=static_cast<uint16_t>(i);
}

static bool camera_single_lighting(bool blue, float intensity, const RecvxRoomCameraView &camera,
    recvx::RoomLighting &lighting)
{
    if(!camera.valid)return false;
    const float toward[3]={blue?-0.35f:0.0f,blue?0.15f:-0.3f,blue?-0.5f:-0.7f};
    recvx::RoomLighting prepared{};
    for(unsigned axis=0;axis<3;++axis) {
        prepared.ambient[axis]=blue?0.5f:0.2f;
        prepared.directional_rgb[axis]=intensity*(blue && axis<2u?0.3f:1.0f);
        // njCnkSetEasy/SimpleLight stores -xyz in camera space without normalization.
        // Move its dot-product operand into the renderer's world-normal space.
        for(unsigned column=0;column<3;++column) {
            const float coefficient=camera.view_matrix[axis*4+column];
            if(!std::isfinite(coefficient))return false;
            prepared.direction[axis]+=coefficient*toward[column];
        }
        if(!std::isfinite(prepared.direction[axis]))return false;
    }
    lighting=prepared;return true;
}

bool recvx_native_auxiliary_lighting(unsigned stage, const RecvxRoomCameraView &camera,
    recvx::RoomLighting &lighting)
{
    return camera_single_lighting(stage==7u,stage==7u?4.0f:1.0f,camera,lighting);
}

bool recvx_native_half_single_lighting(const RecvxRoomCameraView &camera, recvx::RoomLighting &lighting)
{
    // bhSetEasyDirLight steady half light. Drawing batches never advances lamp 0.
    return camera_single_lighting(false,0.6f,camera,lighting);
}

bool recvx_native_material_lighting(const RecvxMonitorLightFrame &frame,
    const RecvxRoomStateView &room, uint32_t ambient_material, unsigned ambient_slot,
    float intensity, recvx::RoomLighting &lighting, bool character_shadows)
{
    const unsigned count = character_shadows ? frame.shadow_point_count : frame.point_count;
    const auto *points = character_shadows ? frame.shadow_points : frame.points;
    if (!frame.valid || count > 3u || ambient_slot >= 4u) return false;
    lighting = {};
    for (unsigned axis = 0; axis < 3; ++axis) {
        lighting.ambient[axis] = room.ambient[ambient_slot][axis] *
            ((ambient_material >> (16u - axis * 8u)) & 255u) / 255.0f;
        if (frame.has_directional) {
            lighting.direction[axis] = -frame.directional.work_direction[axis];
            lighting.directional_rgb[axis] = intensity * frame.directional.work_color[axis];
        }
    }
    lighting.count = count;
    for (unsigned i = 0; i < lighting.count; ++i) {
        const auto &source = points[i].light;
        for (unsigned axis = 0; axis < 3; ++axis) {
            lighting.points[i].position[axis] = source.work_position[axis];
            lighting.points[i].rgb[axis] = intensity * source.work_color[axis];
        }
        lighting.points[i].near_range = source.work_near_range;
        lighting.points[i].far_range = source.work_far_range;
        lighting.points[i].source_record = points[i].record;
        lighting.points[i].source_type = source.type;
        lighting.points[i].source_event = points[i].event != 0;
    }
    return true;
}

// 美日盘剧情手模，含 bhPlyHandChange 直接改挂的手。仅凭腕节点或尺寸会误隐藏道具。
static unsigned scene_hand_side(unsigned id)
{
    switch (id) {
    case 1128: case 1131: case 1138: case 1142: case 1148: case 1149: case 1151: case 1152: case 1155:
    case 1000: case 1012: case 1014: case 1028: case 1029: case 1032: case 1044: case 1049:
    case 1072: case 1073: case 1074: case 1077: case 1088: case 1090: case 1098: case 1099:
    case 1100: case 1102: case 1103: case 1104: case 1106: case 1107: case 1118: case 1120:
    case 1122: case 1171: case 1172: case 1175: case 1176: case 1178: case 1180: case 1182:
        return 1u;
    case 1133: case 1134: case 1136: case 1137: case 1143: case 1147: case 1156: case 1157: case 1160: case 1163:
    case 1020: case 1036: case 1037: case 1064: case 1080: case 1083: case 1084: case 1093:
    case 1095: case 1108: case 1109: case 1112: case 1113: case 1114: case 1115: case 1116:
    case 1117: case 1123: case 1124: case 1125: case 1170: case 1173: case 1179: case 1181:
        return 2u;
    default: return 0u;
    }
}

namespace {
bool gas_mask_shift(const RecvxRoomRuntimeView &room,const RecvxPlayerResource &player,
                    bool wii,float (&shift)[3])
{
    const auto &source=player.models[0];
    if(!player.model_count || !source.work || source.model.object_count!=RECVX_PLAYER_BODY_JOINTS ||
       source.work!=room.player_model_work || room.player_model_work_count!=source.model.object_count)return false;
    const auto &body=player.appearance_data?player.appearance:source;
    const int mapped=player.appearance_data?player.appearance_target_nodes[5]:5;
    if(!body.skin || !body.bind_vertices || mapped<0 || unsigned(mapped)>=body.model.object_count ||
       body.skin->node_count!=body.model.object_count)return false;
    const auto *base=source.work[5].matrix;
    float head[16]{};
    MaskLandmark nose;
    if(wii) {
        if(mapped!=5)return false;
        const auto *work=source.work;
        RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS]{};
        RecvxRoomObjectWork projected[RECVX_PLAYER_APPEARANCE_JOINTS]{};
        if(player.appearance_data) {
            if(recvx_player_appearance_pose(&player,pose,projected))return false;
            work=projected;
        }
        if(!darkside::mask_head(*body.skin,work,head,nose))return false;
    } else {
        if(recvx_player_appearance_joint(&player,source.work,source.model.object_count,5u,head))return false;
        for(unsigned i=0;i<body.skin->vertex_count;++i) {
            const auto &v=body.bind_vertices[i];
            if(body.skin->bone_nodes[v.packed_weight>>24]==unsigned(mapped))
                nose.include(v.position[0],v.position[1],v.position[2]);
        }
    }
    // SYSTEM[10] Claire, measured in the same head-local frame. Keep the
    // source item's rotation, local offset, scale and removal animation.
    const float dy=nose.y!=0.0f?nose.y-0.456355f:0.0f;
    const float dz=nose.y!=0.0f?nose.z+1.105946f:0.0f;
    for(unsigned axis=0;axis<3u;++axis) {
        shift[axis]=head[12+axis]-base[12+axis]+head[4+axis]*dy+head[8+axis]*dz;
        if(!std::isfinite(shift[axis]))return false;
    }
    return true;
}
}

void recvx_native_player_fade(recvx::RoomFog &material,const RecvxMonitorDrawViewContext &view,
    const RecvxRoomCameraView &camera,const recvx::QuadRenderer &renderer)
{
    if(!view.shoulder_view || !(view.shoulder_fade>0.0f) || view.event_camera_active ||
       view.mirror_phase || view.full_heat_scope || renderer.source_target_active() ||
       view.generation!=recvx_monitor_room_generation())return;

    // The published chest and neck already follow the installed rig. Use the
    // same pose even if the ponytail or a linked item is drawn before the skin.
    material.shoulder_fade=view.shoulder_fade;
    const float *eye=camera.source_view.eye;
    std::copy_n(eye,3,material.shoulder_eye);
    if(!view.chest_valid)return;
    const auto &chest=view.chest_joints[0];
    const auto &neck=view.chest_joints[1];
    float length2=0.0f;
    for(unsigned k=0;k<3u;++k) {
        const float delta=neck[k]-chest[k];
        length2+=delta*delta;
    }
    if(!(length2>0.0001f) || !std::isfinite(length2))return;
    std::copy_n(chest,3,material.shoulder_chest);
    std::copy_n(neck,3,material.shoulder_neck);
    material.shoulder_neck[3]=1.0f/length2;
    const float *vp=camera.view_projection;
    const auto depth=[&](const float *joint) {
        return joint[0]*vp[3]+joint[1]*vp[7]+joint[2]*vp[11]+vp[15];
    };
    material.shoulder_chest[3]=std::min(depth(chest),depth(neck));
    const float dx=eye[0]-neck[0],dz=eye[2]-neck[2];
    material.shoulder_eye[3]=std::clamp((5.5f-std::sqrt(dx*dx+dz*dz))*0.7f,0.0f,1.0f);
}

bool recvx_native_room_object_present(recvx::QuadRenderer &renderer, RecvxNativeRoomObjectPresenter &owner,
    const RecvxRoomResourceView &room, const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog, unsigned index, bool item, unsigned stored_group, bool general_purpose_water)
{
    recvx::QuadRenderer::MotionScope motion(renderer,(item?0x300000000ull:0x200000000ull)+index);
    const auto *runtime=recvx_monitor_room_runtime();
    const auto *view_context=recvx_monitor_model_draw_view_context();
    static unsigned prop_trace_calls[16] = {};
    if (index < 16u && index == 5u && prop_trace_calls[index] < 4u) {
        fprintf(stderr, "Native cinematic prop entry: object=%u runtime=%p object_count=%u owner_generation=%llu owner_draw_frames=%u event_camera=%u\n",
            index, (const void *)runtime, runtime ? runtime->object_count : 0u,
            (unsigned long long)owner.generation, owner.draw_frames,
            runtime && runtime->event_camera_active ? 1u : 0u);
        ++prop_trace_calls[index];
    }
    if (!runtime || (item ? runtime->item_count : runtime->object_count)<=index) return true;
    if (!view_context) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context caller=room-object-present reason=completed-game-view-unavailable\n");
        return false;
    }
    const auto &entity=item ? runtime->items[index] : runtime->objects[index];
    const auto &state=item ? runtime->item_state[index] : runtime->object_state[index];
    const bool linked=(state.flags & 0x80u)!=0;
    const bool stored_special=!item && stored_group==2u;
    /* bhDrawObjItm selects ambient/light by the stored group. Link controls
     * parent borrowing, not normal/half-light classification. Standalone
     * callers retain their existing independent lighting contract. */
    const bool half_light=!item && (stored_group<3u ? stored_group!=0u : linked);
    if (index == 5 && owner.draw_frames < 3u) {
        recvx_system_frame_log("Native cinematic prop state: object=5 id=%u flags=0x%08x status=0x%08x "
            "model_flags=0x%08x position=%.3f,%.3f,%.3f angles=%d,%d,%d "
            "camera_cut=%u event_camera=%u\n",
            entity.id, state.flags, state.status_flags, state.model_flags,
            state.position[0], state.position[1], state.position[2],
            state.angles[0], state.angles[1], state.angles[2], camera.cut_index,
            runtime->event_camera_active);
    }
    char error[192]={};
    if(!stored_special && entity.parameter1>3u) {
        fprintf(stderr,"Native boundary failure: boundary=object.draw-mode caller=bhPutModel kind=%s object=%u mode=%u\n",
            item?"item":"object",index,unsigned(entity.parameter1));
        return false;
    }
    const auto reject=[&](const char *boundary) {
        fprintf(stderr,"Native boundary failure: boundary=%s caller=room-object-present room=%u/%u generation=%llu kind=%s object=%u id=%u camera=%u model_offset=0x%08x model_size=%u flags=0x%08x status=0x%08x reason=%s renderer=%s\n",
            boundary,unsigned(sys->stg_no),unsigned(sys->rom_no),(unsigned long long)recvx_monitor_room_generation(),
            item?"item":"object",index,entity.id,camera.cut_index,entity.model_data_offset,entity.model_size,
            state.flags,state.status_flags,error,renderer.error());
        return false;
    };
    RecvxRoomEntityState draw_state=state;
    RecvxRoomObjectDrawContext context={};
    if(!recvx_monitor_object_draw_context(&context))return false;
    if(renderer.source_target_active() || view_context->full_heat_scope) {
        context.cut=camera.cut_index;
        context.game_flags|=0x80u;
        context.shoulder_main_view=0;
    }
    if(!item && stored_group<2u) {
        RecvxRoomLinkedObjectDraw draw={};
        if(recvx_room_stored_object_draw_gate(runtime,index,stored_group,&context,&draw,error,sizeof(error)))
            return reject("object.stored-draw.gate");
        if(!draw.visible)return true;
        draw_state=draw.state;
    } else if(stored_special) {
        RecvxRoomLinkedObjectDraw draw={};
        if(recvx_room_stored_special_draw_gate(runtime,index,&context,&draw,error,sizeof(error)))
            return reject("object.stored-special.gate");
        if(!draw.visible)return true;
        if(entity.parameter1>3u) {
            snprintf(error,sizeof(error),"special model draw mode=%u required",unsigned(entity.parameter1));
            return reject("object.draw-mode");
        }
        draw_state=draw.state;
    } else if (item) {
        RecvxRoomLinkedObjectDraw draw={};
        if(recvx_room_object_draw_gate(runtime,index,1,&context,&draw,error,sizeof(error))) {
            fprintf(stderr,"Native cinematic item draw rejected: item=%u reason=%s\n",index,error);
            return false;
        }
        static unsigned item_gate_samples=0;
        if ((item_gate_samples++%30u)==0)
            fprintf(stderr,"Native cinematic item gate: item=%u id=%u parent=%u node=%u link_valid=%u flags=0x%08x status=0x%08x model_flags=0x%08x visible=%u scope=production-owner\n",
                index,entity.id,state.linked_enemy_slot,state.link_node,state.link_valid,
                state.flags,state.status_flags,state.model_flags,draw.visible);
        static unsigned item_context_samples=0;
        if ((item_context_samples++%120u)==0)
            fprintf(stderr,"Native cinematic item context: item=%u id=%u part_flags=0x%08x game_flags=0x%08x camera_flags=0x%08x cut=%u sleep=%u source_visible=%u\n",
                index,entity.id,context.part_flags,context.game_flags,context.camera_flags,
                context.cut,context.sleep_count,draw.visible);
        if(!draw.visible) return true;
        draw_state=draw.state;
    } else if (linked) {
        RecvxRoomLinkedObjectDraw draw={};
        if(recvx_room_object_draw_gate(runtime,index,0,&context,&draw,error,sizeof(error))) {
            fprintf(stderr,"Native linked object draw rejected: object=%u reason=%s\n",index,error);
            return false;
        }
        if (index==11 || index==13) {
            static unsigned gate_samples[2]={};
            const unsigned sample_index=index==11?0:1;
            if ((gate_samples[sample_index]++%30u)==0)
                fprintf(stderr,"Native cinematic attachment gate: object=%u id=%u parent=%u node=%u link_valid=%u flags=0x%08x model_flags=0x%08x visible=%u scope=production-owner\n",
                    index,entity.id,state.linked_enemy_slot,state.link_node,state.link_valid,
                    state.flags,state.model_flags,draw.visible);
        }
        if(!draw.visible) return true;
        draw_state=draw.state;
    } else {
        /* bhDrawObjItm submits every ordinary room object selected by the
         * source object work list.  The old native presenter admitted only
         * RM_0000's two diagnostic props and RM_0030's temporary surface
         * family, which silently dropped authored objects in later rooms
         * (including RM_0050's locked wire gate).  Use the shared source
         * visibility/matrix owner for every non-linked object; no room id is
         * part of the draw gate. */
        RecvxRoomLinkedObjectDraw draw={};
        if(recvx_room_object_draw_gate(runtime,index,0,&context,&draw,error,sizeof(error))) {
            fprintf(stderr,"Native room object rejected: object=%u id=%u reason=%s\n",index,entity.id,error);
            return false;
        }
        if (!draw.visible) return true;
        draw_state=draw.state;
    }
    RecvxRoomLightView special_light={};
    /* bhDrawSpObject reads the actual ordinary room table after CUT/type,
     * before bhPutModel reaches its texture/model consumers. */
    if(stored_special && recvx_room_object_special_light(runtime,index,&special_light)) {
        snprintf(error,sizeof(error),"special signed room light selector required");
        return reject("object.special-light.owner");
    }
    RecvxMldBlockView accepted_model={};
    int root_present=0;
    if(recvx_room_entity_model_view(runtime,item?1:0,index,&accepted_model,
        &root_present,error,sizeof(error))) return reject("object.model.owner");
    if(!runtime->object_work_bound) {
        snprintf(error,sizeof(error),"live room model work owner required");
        return reject("object.model.owner");
    }
    /* Source object lists exclude NULL roots and items skip bhPutModel. A
     * non-NULL/count0 still reaches texture/mirror/light side effects. */
    if(!root_present) return true;
    if(!entity.model_object_count) {
        snprintf(error,sizeof(error),"non-NULL zero-node bhPutModel side effects required");
        return reject("object.model.zero-node-draw");
    }
    if (!room.data || !entity.pose || !entity.model_object_count ||
        !entity.node_flags.values || entity.node_flags.count<entity.model_object_count ||
        entity.model_data_offset>room.size || !entity.model_size ||
        entity.model_size>room.size-entity.model_data_offset) {
        fprintf(stderr,"Native room object rejected: object=%u reason=invalid-model-range-or-node-owner\n",index);
        return false;
    }
    uint32_t stream=UINT32_MAX;
    RecvxRoomResourceView model=room;
    model.data=room.data+entity.model_data_offset;model.size=entity.model_size;
    if(model.data!=accepted_model.data || model.size!=accepted_model.size) {
        snprintf(error,sizeof(error),"presenter room differs from accepted MDL owner");
        return reject("object.model.owner");
    }
    model.model=accepted_model;
    if (!entity.material_data || entity.material_size!=accepted_model.size ||
        recvx_effect_parse_mld(entity.material_data,entity.material_size,&model.model) ||
        model.model.object_count!=accepted_model.object_count ||
        model.model.object_offset!=accepted_model.object_offset) {
        snprintf(error,sizeof(error),"current room material byte authority required");
        return reject("object.material.owner");
    }
    model.data=entity.material_data;model.size=entity.material_size;
    if(recvx_room_entity_texture_stream(runtime,item?1:0,index,&stream,error,sizeof(error)))return reject("object.texture.owner");
    // The source aliases the first owner's TEXLIST. Only its accepted count is needed here.
    const RecvxModelTexture *accepted_textures = nullptr;
    unsigned accepted_count = 0;
    if (!recvx_monitor_room_model_textures(stream,&accepted_textures,&accepted_count))
        return reject("object.texture.range");
    static_assert(recvx::QuadRenderer::room_object_shared_texture_capacity ==
        std::extent_v<decltype(RecvxRoomTextureSet::textures)>,
        "PS2 object scratch range must hold the accepted MLD texture list");
    /* Small early objects retain their dedicated ranges. All other objects,
       including a larger model in an early record, borrow a full MLD range.
       Capacity is a host allocation choice, never a source visibility gate. */
    const bool shared_texture_range=item || index<4u || index>14u ||
        accepted_count>recvx::QuadRenderer::object_texture_capacity;
    const unsigned texture_capacity=shared_texture_range ?
        recvx::QuadRenderer::room_object_shared_texture_capacity :
        recvx::QuadRenderer::object_texture_capacity;
    const unsigned first_texture=shared_texture_range ? recvx::QuadRenderer::room_object_shared_texture_slot :
        index==4u ? recvx::QuadRenderer::object_texture_slot :
        index==5u ? recvx::QuadRenderer::chair_texture_slot :
        recvx::QuadRenderer::linked_object_texture_slot+(index-6u)*recvx::QuadRenderer::object_texture_capacity;
    if (accepted_count>texture_capacity) {
        snprintf(error,sizeof(error),"stream=%u textures=%u capacity=%u first_slot=%u",
            stream,accepted_count,texture_capacity,first_texture);
        return reject("object.texture.range");
    }
    // 独立头饰只跟随被替换的本人。1127 与 1174 在同一头节点交替挂接。
    const bool scene_glasses = entity.id == 1127u || entity.id == 1174u;
    if (!item && index >= 4u && linked && state.link_valid && state.link_parent_kind == RECVX_ROOM_LINK_ENEMY &&
        state.link_node == 5u && (entity.id == 1200u || scene_glasses)) {
        const unsigned slot = state.link_parent_index == 0u && state.linked_enemy_slot != UINT32_MAX ?
            state.linked_enemy_slot : state.link_parent_index;
        if (slot < runtime->enemy_pool_count && slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
            const unsigned id = runtime->actor_state[slot].id;
            const int replaced = recvx_monitor_cinematic_player(id, nullptr, nullptr);
            if (replaced < 0) return reject("object.cinematic.head-owner");
            if ((replaced || recvx::story_cast::Session::find(id) || (id==91u && darkside::actor_parts(renderer,*runtime,slot))) &&
                ((id == 91u && entity.id == 1200u) ||
                 (scene_glasses && (id == 47u || id == 49u || id == 97u))) &&
                !recvx_room_actor_graph_morph_active(runtime, slot)) {
                if (!recvx_room_actor_graph_link_parent_valid(runtime, state.link_enemy_identity, slot))
                    return reject("object.cinematic.head-parent");
                return true;
            }
        }
    }
    const bool player_link=!item && index>=4u && linked && state.link_valid &&
        state.link_parent_kind==RECVX_ROOM_LINK_PLAYER;
    if(player_link && entity.id==1200u && state.link_node==5u &&
       darkside::player_parts(renderer))return true;
    // 剧情手模独立于装备槽。按实际挂接的腕侧读取已安装外观的手部权重。
    const unsigned hand_side = !item && index >= 4u && linked && state.link_valid &&
        state.link_offset[0] == 0.0f && state.link_offset[1] == 0.0f && state.link_offset[2] == 0.0f ?
        scene_hand_side(entity.id) : 0u;
    const auto *hand_owner = hand_side ? recvx_monitor_player_resource() : nullptr;
    const bool overlay = hand_owner && hand_owner->appearance_data;
    bool wii_hand = false, hide_hand = false, fit_hand = false;
    if (player_link && (state.link_node == 9u || state.link_node == 13u)) {
        wii_hand = darkside::player_parts(renderer);
        if (!wii_hand && overlay && hand_side == (state.link_node == 9u ? 1u : 2u) &&
            recvx_monitor_player_body_visible()) {
            hide_hand = (hand_owner->appearance_skinned_hands & hand_side) != 0;
            fit_hand = !hide_hand && entity.model_object_count == 1u;
        }
    }
    if (!item && index >= 4u && linked && state.link_valid && state.link_parent_kind == RECVX_ROOM_LINK_ENEMY) {
        const unsigned slot = state.link_parent_index == 0u && state.linked_enemy_slot != UINT32_MAX ?
            state.linked_enemy_slot : state.link_parent_index;
        if (slot < runtime->enemy_pool_count && slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
            const unsigned id = runtime->actor_state[slot].id;
            const unsigned wrist = id > 90u ? 18u : 9u;
            if (state.link_node == wrist || state.link_node == wrist + 4u) {
                wii_hand = darkside::actor_parts(renderer, *runtime, slot);
                const auto *npc = recvx::story_cast::Session::find(id);
                const auto *actor_body = npc ? npc->resource.get() : hand_owner;
                if (!wii_hand && actor_body && actor_body->appearance_data &&
                    hand_side == (state.link_node == wrist ? 1u : 2u) &&
                    (actor_body->appearance_skinned_hands & hand_side) &&
                    !recvx_room_actor_graph_morph_active(runtime, slot)) {
                    const int replaced = recvx_monitor_cinematic_player(id, nullptr, nullptr);
                    if (replaced < 0) return reject("object.cinematic.hand-owner");
                    hide_hand = npc || replaced != 0;
                }
                if ((wii_hand || hide_hand) && !recvx_room_actor_graph_link_parent_valid(runtime, state.link_enemy_identity, slot))
                    return reject(wii_hand ? "object.darkside.hand-parent" : "object.cinematic.hand-parent");
            }
        }
    }
    // bhObjLinkSetPlyItem retains the parent and node after detach.
    const bool worn_mask=item && entity.id==0x27u && linked && state.link_valid &&
        state.link_parent_kind==RECVX_ROOM_LINK_PLAYER && !state.link_parent_index && state.link_node==5u;
    const bool wii_mask=worn_mask && darkside::player_parts(renderer);
    const bool worn_head=worn_mask || (player_link && !state.link_parent_index &&
        state.link_node==5u && (entity.id==1200u || scene_glasses));
    recvx::RoomFog head_fog=fog;
    if(worn_head)recvx_native_player_fade(head_fog,*view_context,camera,renderer);
    RecvxNativeCnkModelScope model_snapshot((item?0x300000000ull:0x200000000ull)+index,
        draw_state.model_flags,(accepted_model.status&0x80u)!=0);
    const uint64_t generation=recvx_monitor_room_generation();
    if (!generation) return false;
    const bool new_generation = owner.generation != generation;
    if (new_generation) {
        owner.geometry.clear();
        owner.geometry.resize(entity.model_object_count);
        owner.material_bytes.clear();
        owner.draw_frames=0;
        owner.yaw_valid=false;
        owner.camera_sample_valid=false;
        fprintf(stderr,"Native room object texture owner: object=%u stream=%u textures=%u first_slot=%u kind=%s publication=pending lifetime=startup-session\n",index,stream,accepted_count,first_texture,item?"item":"object");
    }
    if (!renderer.room_model_bind(generation,stream,first_texture,texture_capacity))
        return reject("object.texture.submit");
    /* Presenter generation denotes a successful binding of Monitor-published
     * textures; no decoder or device upload runs in this draw path. */
    owner.generation=generation;
    if (new_generation) {
        fprintf(stderr,"Native room object texture publication: object=%u textures=%u first_slot=%u capacity=%u kind=%s scope=%s\n",
            index,accepted_count,first_texture,texture_capacity,
            item?"item":"object",shared_texture_range?"resident-owner-shared-binding":"room-generation");
    }
    /* Read the same lock-preserved work written by Game and explicit Event
     * model calls. Presentation never evaluates a root/tree or initializes
     * a frozen/first-frame model. The borrow lasts only for this call. */
    const RecvxRoomObjectWork *work=entity.object_work;
    if(!work || entity.model_object_count>256u || !runtime->object_work_bound ||
        view_context->generation!=generation || generation!=recvx_monitor_room_generation()) {
        snprintf(error,sizeof(error),"current room model work publication required");
        return reject("object.model.work-owner");
    }
    /* bhPutModel evaluates an installed SKIN after its texture binding, using
     * the same frozen source pose/work as this draw. Only the synchronous
     * result is derived here; bind vertices stay with the room material owner. */
    std::vector<RecvxRoomSkinVertex> skin_vertices;
    const bool skin_active=!item && entity.skin_size && (accepted_model.status&0x80u);
    if(skin_active) {
        if(!entity.skin || !entity.skin_vertices || !entity.skin_data_offset ||
            entity.skin_data_offset>room.size || entity.skin_size>room.size-entity.skin_data_offset ||
            entity.skin->data!=room.data+entity.skin_data_offset || entity.skin->size!=entity.skin_size ||
            entity.skin->node_count!=entity.model_object_count || !entity.skin->vertex_count) {
            snprintf(error,sizeof(error),"installed room SKIN/bind vertex owner required");
            return reject("object.skin.owner");
        }
        if(draw_state.model_flags&0x100u) {
            snprintf(error,sizeof(error),"object npCalcSkinFM source consumer required");
            return reject("object.skin.face-mode");
        }
        skin_vertices.resize(entity.skin->vertex_count);
        if(recvx_room_skin_evaluate(entity.skin,entity.skin_vertices,entity.pose,work,
            entity.model_object_count,0,draw_state.position,skin_vertices.data(),skin_vertices.size(),
            error,sizeof(error))) return reject("object.skin.evaluate");
        if(new_generation) fprintf(stderr,
            "Native object SKIN evaluated: object=%u id=%u nodes=%u groups=%u vertices=%u generation=%llu owner=room-material/work output=synchronous-draw\n",
            index,entity.id,entity.skin->node_count,entity.skin->group_count,entity.skin->vertex_count,
            (unsigned long long)generation);
    }
    float mask_shift[3]{};
    const auto *wearer=worn_mask?recvx_monitor_player_resource():nullptr;
    const auto look=wearer?recvx_monitor_live_appearance():RECVX_PLAYER_APPEARANCE_ORIGINAL;
    const bool fit_mask=wearer && (wii_mask || wearer->appearance_data ||
        look==RECVX_PLAYER_APPEARANCE_CHRIS || look==RECVX_PLAYER_APPEARANCE_STEVE ||
        look==RECVX_PLAYER_APPEARANCE_WESKER);
    if(fit_mask && !gas_mask_shift(*runtime,*wearer,wii_mask,mask_shift))
        return reject("item.gas-mask.head");
    const auto matrix_valid=[&](unsigned node) {
        for(unsigned component=0;component<16u;++component)
            if(!std::isfinite(work[node].matrix[component])) {
                snprintf(error,sizeof(error),"node=%u matrix component=%u nonfinite",node,component);
                return false;
            }
        return true;
    };
    const bool gate_moved=!linked && owner.yaw_valid && owner.previous_yaw!=draw_state.angles[1];
    owner.previous_yaw=draw_state.angles[1];
    owner.yaw_valid=true;
    if (owner.geometry.size() != entity.model_object_count)
        owner.geometry.resize(entity.model_object_count);
    const bool event_camera = view_context->event_camera_active != 0;
    const uint32_t camera_number = event_camera ? view_context->event_camera_number : camera.cut_index;
    const uint32_t camera_key = event_camera ? view_context->event_camera_key : 0u;
    const bool camera_changed = !owner.camera_sample_valid ||
        owner.sampled_event_camera != event_camera || owner.sampled_camera != camera_number ||
        owner.sampled_key != camera_key;
#ifndef RECVX_DISTRIBUTION
    static const bool object_trace=[]() {
        char *value=nullptr;size_t length=0;
        _dupenv_s(&value,&length,"RECVX_ROOM_OBJECT_TRACE");
        const bool enabled=value && *value;free(value);return enabled;
    }();
    const bool sample_frame=(owner.draw_frames++%30u)==0 || camera_changed;
    // The two node captures are mutually exclusive. Re-read the requested path on each eligible draw.
    const bool medicine_frame = !item && index == 14u && event_camera && camera_number == 35u && sample_frame;
    const bool chair_frame = !item && index == 5u && event_camera && camera_changed &&
        (camera_number == 32u || (camera_number == 33u && camera_key == 2u));
    wchar_t *stem = nullptr;
    if (medicine_frame || chair_frame) {
        size_t length = 0;
        _wdupenv_s(&stem, &length, medicine_frame ? L"RECVX_MEDICINE_NODE_STEM" : L"RECVX_CHAIR_NODE_STEM");
    }
    auto free_stem = [](wchar_t *value) noexcept { std::free(value); };
    const std::unique_ptr<wchar_t, decltype(free_stem)> capture_stem(stem, free_stem);
    const bool capture_medicine = medicine_frame && capture_stem && *capture_stem;
    const bool capture_chair = chair_frame && capture_stem && *capture_stem;
    const bool sample=(object_trace && sample_frame) || capture_medicine || capture_chair;
#else
    ++owner.draw_frames;
    constexpr bool sample = false;
#endif
    // Even an empty vector allocates an iterator proxy in MSVC Debug.
    constexpr size_t capture_bytes = 640u * 480u * 4u;
    std::unique_ptr<uint8_t[]> before;
    if (sample) {
        before = std::make_unique<uint8_t[]>(capture_bytes);
        if (!renderer.readback(before.get(), capture_bytes)) return false;
    }
    const bool water=!item && entity.type==5u && !skin_active;
#ifndef RECVX_DISTRIBUTION
    const bool time_water=water && (owner.draw_frames-1u)%120u==0u;
    LARGE_INTEGER water_begin{};
    if(time_water)QueryPerformanceCounter(&water_begin);
    const char *geometry_update="reuse";
#endif
    /* The room MLD remains authoritative. Type 5 can retain the last
     * validated strip topology when only vertex payloads or UVs change. */
    if(owner.material_bytes.size()!=model.size ||
        std::memcmp(owner.material_bytes.data(),model.data,model.size)) {
        const bool refreshed=water && owner.geometry.size()==1u && owner.geometry[0] &&
            recvx_room_refresh_water_geometry(&model,owner.material_bytes.data(),
                owner.material_bytes.size(),owner.geometry[0].get());
#ifndef RECVX_DISTRIBUTION
        geometry_update=refreshed?"refresh":"decode";
#endif
        if(!refreshed) {
            owner.geometry.clear();owner.geometry.resize(entity.model_object_count);
        }
        owner.material_bytes.assign(model.data,model.data+model.size);
    }
    unsigned submitted=0, clip_visible_corners=0, clip_forward_corners=0;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    for(unsigned node=0;node<entity.model_object_count;++node) {
        RecvxMldObjectView object={};
        if(recvx_effect_mld_object(&model.model,node,&object)) return false;
        if(object.model_offset==UINT32_MAX || (entity.node_flags.values[node]&8u)) continue;
        if (!owner.geometry[node]) {
            auto decoded = recvx::cnk::decode_node(model, node, error, sizeof(error));
            if (!decoded) {
                fprintf(stderr,"Native boundary failure: boundary=cnk.surface.decode caller=room-object-present room=%u/%u generation=%llu kind=%s object=%u id=%u node=%u model_offset=0x%08x model_size=%u camera=%u reason=%s\n",
                    unsigned(sys->stg_no),unsigned(sys->rom_no),(unsigned long long)generation,
                    item?"item":"object",index,entity.id,node,entity.model_data_offset,entity.model_size,camera.cut_index,error);
                return false;
            }
            owner.geometry[node] = std::move(decoded);
        }
        RecvxRoomGeometry *geometry = owner.geometry[node].get();
        if (!recvx::cnk::valid_counts(*geometry)) return reject("object.surface.geometry-count");
        const RecvxRoomSkinGroup *skin_group=nullptr;
        if(skin_active) {
            for(const auto &candidate:entity.skin->groups) {
                if(!candidate.vertex_count || candidate.owner_node!=node) continue;
                if(skin_group) {
                    snprintf(error,sizeof(error),"node=%u has multiple SKIN geometry owners",node);
                    return reject("object.skin.group");
                }
                skin_group=&candidate;
            }
            if(skin_group && (skin_group->vertex_count!=geometry->vertex_count ||
                skin_group->first_vertex>skin_vertices.size() ||
                skin_group->vertex_count>skin_vertices.size()-skin_group->first_vertex)) {
                snprintf(error,sizeof(error),"node=%u SKIN/CNK vertex extent mismatch",node);
                return reject("object.skin.group");
            }
        }
        /* Validate only the matrix this visible node now consumes. Earlier
         * nodes and their accepted packet/resource prefixes stay submitted. */
        if(!matrix_valid(node)) return reject("object.model.matrix");
        const float *m = work[node].matrix;
        float fitted[16]{};
        if(fit_mask) {
            std::copy_n(m,16u,fitted);
            for(unsigned axis=0;axis<3u;++axis) {
                fitted[12+axis]+=mask_shift[axis];
                if(!std::isfinite(fitted[12+axis]))return reject("item.gas-mask.matrix");
            }
            m=fitted;
        }
        if (!node && (wii_hand || hide_hand || fit_hand)) {
            RecvxCnkModelView part{};
            if (recvx_effect_mld_model(&model.model, &object, &part))
                return reject(wii_hand ? "object.darkside.hand-root" : "object.cinematic.hand-root");
            // 只处理手掌根网格。保留大件组合模型以及枪械、打火机等子节点。
            if (part.radius > 0.0f && part.radius < 1.25f &&
                (entity.model_object_count == 1u || object.child_offset != UINT32_MAX)) {
                if (wii_hand || hide_hand) continue;
                // 无手的外观只平移玩家的独立刚性手模。替身直接沿用剧情世界关节。
                if (!skin_active && fit_hand) {
                    if (!hand_owner || !hand_owner->model_count) return reject("object.cinematic.hand-owner");
                    const auto &body = hand_owner->models[0];
                    float wrist[16];
                    if (!body.work || body.model.object_count != RECVX_PLAYER_BODY_JOINTS ||
                        recvx_player_appearance_joint(hand_owner, body.work, body.model.object_count,
                            state.link_node, wrist)) return reject("object.cinematic.hand-wrist");
                    std::copy_n(m, 16u, fitted);
                    for (unsigned i = 12u; i < 15u; ++i) {
                        fitted[i] += wrist[i] - body.work[state.link_node].matrix[i];
                        if (!std::isfinite(fitted[i])) return reject("object.cinematic.hand-matrix");
                    }
                    m = fitted;
                }
            }
        }
#ifndef RECVX_DISTRIBUTION
        if (capture_medicine) {
            const auto &pose = entity.pose[node];
            fprintf(stderr, "Native medicine node: object=%u node=%u eval=0x%08x vertices=%u batches=%u "
                "position=%.4f,%.4f,%.4f world=%.4f,%.4f,%.4f camera=%u key=%u sample=%u\n",
                index, node, entity.node_flags.values[node], geometry->vertex_count, geometry->batch_count,
                pose.position[0], pose.position[1], pose.position[2], work[node].matrix[12],
                work[node].matrix[13], work[node].matrix[14], camera_number, camera_key, owner.draw_frames);
            for (unsigned b = 0; b < geometry->batch_count; ++b) {
                const auto &batch = geometry->batches[b];
                fprintf(stderr, "Native medicine material: node=%u batch=%u texture=%u indices=%u strip=0x%02x "
                    "diffuse=0x%08x ambient=0x%08x\n", node, b, batch.texture_word & 0xfffu,
                    batch.index_count, batch.strip_flags, batch.diffuse_bgra, batch.ambient_bgra);
            }
        }
#endif
        const bool sample_chair_node = sample && !item && index == 5u;
        std::unique_ptr<uint8_t[]> node_before;
        if (sample_chair_node) {
            node_before = std::make_unique<uint8_t[]>(capture_bytes);
            if (!renderer.readback(node_before.get(), capture_bytes)) return false;
            const auto &pose = entity.pose[node];
            fprintf(stderr, "Native chair node: node=%u eval=0x%08x model=0x%08x vertices=%u batches=%u "
                "position=%.4f,%.4f,%.4f angles=%d,%d,%d child=%u sibling=%u camera=%u key=%u\n",
                node, entity.node_flags.values[node], object.model_offset,
                geometry->vertex_count, geometry->batch_count, pose.position[0], pose.position[1],
                pose.position[2], pose.angles[0], pose.angles[1], pose.angles[2],
                pose.child, pose.sibling, camera_number, camera_key);
            for (unsigned b = 0; b < geometry->batch_count; ++b) {
                const auto &batch = geometry->batches[b];
                fprintf(stderr, "Native chair material: node=%u batch=%u indices=%u texture=0x%04x "
                    "strip=0x%04x diffuse=0x%08x ambient=0x%08x\n",
                    node, b, batch.index_count, batch.texture_word, batch.strip_flags,
                    batch.diffuse_bgra, batch.ambient_bgra);
            }
        }
        const auto *fog_state=view_context->fog.valid ? &view_context->fog : nullptr;
        const bool object_fog_disabled=!stored_special && (draw_state.model_flags&0x10u) && (view_context->state_flags&2u);
        const bool fog_enabled=fog.enabled && !object_fog_disabled;
        if (!node_scratch.begin(*geometry)) return reject("object.surface.storage");
        const auto prepare_vertex = [&](unsigned vertex_index, recvx::RoomVertex &v) {
            if (skin_group) {
                const auto &skin = skin_vertices[skin_group->first_vertex + vertex_index];
                v = {skin.position[0] + draw_state.position[0],
                     skin.position[1] + draw_state.position[1],
                     skin.position[2] + draw_state.position[2],
                     skin.normal[0], skin.normal[1], skin.normal[2]};
            } else {
                v = recvx::cnk::rigid(geometry->vertices[vertex_index], m);
            }
            if (!recvx::cnk::sample_fog(v, camera, fog_state, fog_enabled, error, sizeof(error))) {
                fprintf(stderr,"Native boundary failure: boundary=object.fog.sample caller=room-object-present room=%u/%u object=%u node=%u enabled=%u published=%u reason=%s\n",
                    unsigned(sys->stg_no),unsigned(sys->rom_no),index,node,unsigned(fog_enabled),
                    unsigned(fog_state!=nullptr),error);
                return false;
            }
            return true;
        };
        for(unsigned b=0;b<geometry->batch_count;++b) {
            const auto &batch=geometry->batches[b];unsigned texture=batch.texture_word&0xfffu;
            const bool textured=recvx_room_primitive_textured(batch.primitive_opcode);
            if((textured && (texture>=accepted_count || (batch.texture_word&0x2000u) ||
                (batch.texture_word>>14)>1)) || batch.index_count>65535 || (batch.material_blend!=0x25u && batch.material_blend!=0x21u)) {
                fprintf(stderr,"Native boundary failure: boundary=cnk.surface.material caller=room-object-present room=%u/%u generation=%llu kind=%s object=%u id=%u node=%u batch=%u opcode=0x%02x texture=0x%04x textures=%u blend=0x%02x indices=%u\n",
                    unsigned(sys->stg_no),unsigned(sys->rom_no),(unsigned long long)generation,
                    item?"item":"object",index,entity.id,node,b,batch.primitive_opcode,batch.texture_word,accepted_count,batch.material_blend,batch.index_count);
                return false;
            }
            unsigned invalid_corner = UINT32_MAX;
            if (!node_scratch.expand(*geometry, b, prepare_vertex, &invalid_corner)) {
                if (invalid_corner != UINT32_MAX) return reject("object.surface.vertex-index");
                return false;
            }
            const auto *corners = node_scratch.corners();
            if (sample) {
                for (unsigned i = 0; i < batch.index_count; ++i) {
                    const auto &v = corners[i];
                    float clip[4] = {};
                    for (unsigned component = 0; component < 4; ++component)
                        clip[component] = v.x * camera.view_projection[component] +
                            v.y * camera.view_projection[4u + component] +
                            v.z * camera.view_projection[8u + component] +
                            camera.view_projection[12u + component];
                    if (clip[3] > 0.0f) ++clip_forward_corners;
                    if (clip[3] > 0.0f && std::abs(clip[0]) <= clip[3] &&
                        std::abs(clip[1]) <= clip[3] && clip[2] >= 0.0f && clip[2] <= clip[3])
                        ++clip_visible_corners;
                }
            }
            unsigned diffuse=batch.diffuse_bgra;
            /* Diffuse and ambient now derive from the same source material bytes. */
            const float color[4]={((diffuse>>16)&255)/255.f,((diffuse>>8)&255)/255.f,
                (diffuse&255)/255.f,(diffuse>>24)/255.f};
            recvx::RoomLighting lighting={};
            const auto *light_frame=view_context && view_context->light.valid ? &view_context->light : nullptr;
            const bool auxiliary=(renderer.source_target_active() || (view_context && view_context->full_heat_scope));
            const bool lit=(stored_special || auxiliary || light_frame) && recvx_native_material_uses_lighting(batch.primitive_opcode, batch.strip_flags);
            if(lit && auxiliary && !recvx_native_auxiliary_lighting(unsigned(uint8_t(sys->stg_no)),camera,lighting))
                return reject("object.auxiliary-light.owner");
            // bhDrawObjItm sets half light before the special group. With GM 0x80,
            // bhPutModel maps 0/1 to Easy/Simple single. draw_tp 0 only writes
            // EasyMulti, and 1/3 write Easy, leaving Simple unchanged. Only
            // draw_tp 2 consumes its own Easy override below.
            // General-purpose water is submitted outside bhDrawObjItm.
            const bool inherit_half=stored_special && !general_purpose_water && !auxiliary &&
                (view_context->game_flags&0x80u) && entity.parameter1!=2u;
            if(lit && inherit_half && !recvx_native_half_single_lighting(camera,lighting))
                return reject("object.half-single-light.owner");
            if(lit && !auxiliary && !inherit_half && !(stored_special && entity.parameter1==2u) &&
                (!light_frame || !recvx_native_material_lighting(*light_frame,runtime->state,
                batch.ambient_bgra,item?runtime->state.ambient_item:half_light?runtime->state.ambient_character:runtime->state.ambient_object,
                half_light?0.5f:1.0f,lighting))) {
                snprintf(error,sizeof(error),"light valid=%u points=%u ambient_slot=%u",unsigned(light_frame!=nullptr),light_frame?light_frame->point_count:0u,
                    item?runtime->state.ambient_item:half_light?runtime->state.ambient_character:runtime->state.ambient_object);
                return reject("object.light.owner");
            }
            if(lit && stored_special && entity.parameter1==0u && !(view_context->game_flags&0x80u)) {
                /* EasyMulti replaces light1 only; retain half-light points
                 * and character ambient from the preceding group. */
                lighting.direction[0]=-special_light.vx;
                lighting.direction[1]=-special_light.vy;
                lighting.direction[2]=-special_light.vz;
                lighting.directional_rgb[0]=special_light.r;
                lighting.directional_rgb[1]=special_light.g;
                lighting.directional_rgb[2]=special_light.b;
            } else if(lit && stored_special && entity.parameter1==2u) {
                /* Original nonzero branch writes Easy single (not Simple).
                 * bhPutModel draw2 consumes that slot; no point/half lights. */
                lighting={};
                lighting.direction[0]=-special_light.vx;
                lighting.direction[1]=-special_light.vy;
                lighting.direction[2]=-special_light.vz;
                lighting.directional_rgb[0]=special_light.r;
                lighting.directional_rgb[1]=special_light.g;
                lighting.directional_rgb[2]=special_light.b;
                for(unsigned axis=0;axis<3u;++axis)
                    lighting.ambient[axis]=0.2f;
            }
            if(lit && !auxiliary && item && (draw_state.item_highlight_flags&0x80u) &&
                recvx_room_item_highlight_light(&draw_state,lighting.item_direction,lighting.item_rgb))
                return reject("item.highlight.light");
            if(lit && !auxiliary && item && (draw_state.item_highlight_flags&0x80u)) {
                /* bhDrawObjItm replaces light1 with the pulse direction/color.
                 * Keep ambient/point slots; do not add the old directional. */
                std::fill_n(lighting.directional_rgb,3,0.0f);
                lighting.has_item_light=true;
            }
            struct SingleFaceFilter {
                const float *view;uint8_t flags;bool simple;
            } face_filter{camera.view_matrix,batch.strip_flags,(entity.parameter1&1u)!=0};
            const auto filter=[](void *opaque,uint32_t,const recvx::RoomVertex triangle[3],
                std::vector<recvx::RoomVertex> &output)->bool {
                const auto &f=*static_cast<SingleFaceFilter *>(opaque);
                unsigned away=0;
                if(f.simple && !(f.flags&0x10u))for(unsigned corner=0;corner<3u;++corner) {
                    const auto &v=triangle[corner];
                    if(v.nx*f.view[2]+v.ny*f.view[6]+v.nz*f.view[10]>0.0f)++away;
                }
                if(away!=3u)output.insert(output.end(),triangle,triangle+3u);
                return true;
            };
            RecvxNativeCnkMaterial material{};std::copy_n(color,4,material.color);
            material.texture_slot=textured?int(first_texture+texture):-1;
            material.linear=textured && (batch.texture_word>>14)!=0;
            material.fog=object_fog_disabled?nullptr:&fog;
            if(worn_head && head_fog.shoulder_fade>0.0f) {
                head_fog.enabled=fog_enabled;
                material.fog=&head_fog;
            }
            material.lighting=lit?&lighting:nullptr;
            material.camera_half_light=lit && inherit_half;
            material.camera_light=lit && (auxiliary || inherit_half);
            material.lighting_stage=view_context->stage;
            material.additive=batch.material_blend==0x21u;
            material.alpha_depth_write=!item && linked;
            material.source_control_flags=!stored_special && (draw_state.model_flags&8u)?0x2500u:0x100u;
            material.source_draw_type=entity.parameter1;
            material.direct_water=general_purpose_water;
            material.filter_legacy_only=true;
            submitted+=batch.index_count;
            const auto triangle_filter=(!face_filter.simple || (face_filter.flags&0x10u))?nullptr:+filter;
            if(!recvx_native_cnk_packet_present(renderer,*geometry,b,corners,batch.index_count,
                camera,*view_context,material,triangle_filter,&face_filter))return reject("object.surface.submit");
        }
#ifndef RECVX_DISTRIBUTION
        if (capture_medicine || capture_chair) {
            wchar_t capture_path[1024] = {};
            const int path_result = capture_chair ?
                swprintf_s(capture_path, L"%ls_camera%u_key%u_sample%u_node%u.ppm",
                    capture_stem.get(), camera_number, camera_key, owner.draw_frames, node) :
                swprintf_s(capture_path, L"%ls_sample%u_node%u.ppm",
                    capture_stem.get(), owner.draw_frames, node);
            if (path_result < 0) return false;
            if (GetFileAttributesW(capture_path) == INVALID_FILE_ATTRIBUTES) {
                std::vector<uint8_t> pixels(640u * 480u * 4u);
                FILE *file = nullptr;
                if (!renderer.readback(pixels.data(), pixels.size()) ||
                    _wfopen_s(&file, capture_path, L"wb") || !file) return false;
                bool saved = fprintf(file, "P6\n640 480\n255\n") > 0;
                for (size_t p = 0; saved && p < pixels.size(); p += 4)
                    saved = fwrite(pixels.data() + p, 1, 3, file) == 3;
                saved = fclose(file) == 0 && saved;
                fprintf(stderr, "Native entity node capture: object=%u node=%u sample=%u saved=%u path=%ls "
                    "scope=incremental-production-draw parity=unverified\n",
                    index, node, owner.draw_frames, saved ? 1u : 0u, capture_path);
                if (!saved) return false;
            }
        }
#endif
        if (sample_chair_node) {
            std::vector<uint8_t> node_after(capture_bytes);
            if (!renderer.readback(node_after.data(), node_after.size())) return false;
            unsigned changed = 0, min_x = 640, min_y = 480, max_x = 0, max_y = 0;
            for (unsigned p = 0; p < 640u * 480u; ++p) {
                if (!memcmp(node_before.get() + p * 4, node_after.data() + p * 4, 3)) continue;
                ++changed;
                min_x = (std::min)(min_x, p % 640u); max_x = (std::max)(max_x, p % 640u);
                min_y = (std::min)(min_y, p / 640u); max_y = (std::max)(max_y, p / 640u);
            }
            fprintf(stderr, "Native chair node pixels: node=%u changed=%u bounds=%u,%u..%u,%u "
                "camera=%u key=%u scope=before-actor-draw parity=unverified\n",
                node, changed, min_x, min_y, max_x, max_y, camera_number, camera_key);
        }
    }
    if(sample) {
        std::vector<uint8_t> after(capture_bytes);
        if(!renderer.readback(after.data(),after.size())) return false;
        unsigned changed=0,min_x=640,min_y=480,max_x=0,max_y=0;
        for(unsigned p=0;p<640u*480u;++p) if(memcmp(before.get()+p*4,after.data()+p*4,3)) {
            ++changed;min_x=std::min(min_x,p%640u);max_x=std::max(max_x,p%640u);
            min_y=std::min(min_y,p/640u);max_y=std::max(max_y,p/640u);
        }
        fprintf(stderr,"Native room object readback: object=%u id=%u cut=%u changed_rgb_pixels=%u bounds=%u,%u..%u,%u event_camera=%u camera=%u key=%u camera_changed=%u kind=%s scope=isolated-pre-fade parity=unverified\n",
            index,entity.id,camera.cut_index,changed,min_x,min_y,max_x,max_y,
            event_camera?1u:0u,camera_number,camera_key,camera_changed?1u:0u,item?"item":"object");
        owner.sampled_camera=camera_number;
        owner.sampled_key=camera_key;
        owner.sampled_event_camera=event_camera;
        owner.camera_sample_valid=true;
    }
    if(sample) fprintf(stderr,"Native room object submitted: object=%u id=%u stream=%u indices=%u clip_forward_corners=%u clip_visible_corners=%u linked=%u parent=%u node=%u position=%.3f,%.3f,%.3f camera_position=%.3f,%.3f,%.3f event_camera=%u light=%s pixel_acceptance=pending\n",
        index,entity.id,stream,submitted,clip_forward_corners,clip_visible_corners,
        linked?1u:0u,state.linked_enemy_slot,state.link_node,
        draw_state.matrix[12],draw_state.matrix[13],draw_state.matrix[14],
        camera.px,camera.py,camera.pz,runtime && runtime->event_camera_active ? 1u : 0u,
        linked?"half-character":(index==5?"cinematic-prop-object-ambient":"object-ambient"));
    if (sample && index == 5) {
        float minimum[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
        float maximum[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
        for (unsigned node = 0; node < entity.model_object_count; ++node) {
            RecvxMldObjectView object = {};
            if (recvx_effect_mld_object(&model.model, node, &object) || object.model_offset == UINT32_MAX)
                continue;
            if (!owner.geometry[node]) {
                auto decoded = recvx::cnk::decode_node(model, node, error, sizeof(error));
                if (!decoded) continue;
                /* Diagnostic sampling follows the production cache contract:
                 * only a successful decode publishes a reusable node. */
                owner.geometry[node] = std::move(decoded);
            }
            RecvxRoomGeometry *geometry = owner.geometry[node].get();
            if(!matrix_valid(node)) return reject("object.model.matrix");
            const float *m = work[node].matrix;
            for (unsigned v = 0; v < geometry->vertex_count; ++v) {
                const auto &s = geometry->vertices[v];
                const float point[3] = {
                    s.x*m[0]+s.y*m[4]+s.z*m[8]+m[12],
                    s.x*m[1]+s.y*m[5]+s.z*m[9]+m[13],
                    s.x*m[2]+s.y*m[6]+s.z*m[10]+m[14]};
                for (unsigned axis = 0; axis < 3; ++axis) {
                    minimum[axis] = (std::min)(minimum[axis], point[axis]);
                    maximum[axis] = (std::max)(maximum[axis], point[axis]);
                }
            }
        }
        fprintf(stderr,"Native cinematic chair bounds: object=5 world_min=%.3f,%.3f,%.3f world_max=%.3f,%.3f,%.3f scope=production-matrix pixel_acceptance=pending\n",
            minimum[0],minimum[1],minimum[2],maximum[0],maximum[1],maximum[2]);
    }
    if(gate_moved && !item && !matrix_valid(0u)) return reject("object.model.matrix");
#ifndef RECVX_DISTRIBUTION
    if(gate_moved && !item) fprintf(stderr,"Native prison gate motion submitted: draw_frame=%u yaw=%d matrix_xz=%.6f,%.6f,%.6f,%.6f indices=%u scope=production-draw parity=unverified\n",
        owner.draw_frames,draw_state.angles[1],work[0].matrix[0],work[0].matrix[2],
        work[0].matrix[8],work[0].matrix[10],submitted);
#endif
    if(!model_snapshot.finish())return false;
#ifndef RECVX_DISTRIBUTION
    if(time_water && submitted) {
        LARGE_INTEGER water_end{}, frequency{};
        QueryPerformanceCounter(&water_end);
        if(QueryPerformanceFrequency(&frequency) && frequency.QuadPart>0)
            fprintf(stderr,"Native water geometry timing: room=%u/%u generation=%llu object=%u id=%u "
                "indices=%u cache=%s direct=%u wall_ms=%.3f scope=%s\n",
                view_context->stage,view_context->room,static_cast<unsigned long long>(generation),
                index,unsigned(entity.id),submitted,geometry_update,unsigned(general_purpose_water),
                1000.0*static_cast<double>(water_end.QuadPart-water_begin.QuadPart)/
                    static_cast<double>(frequency.QuadPart),
                RecvxNativeCnkCaptureScope::active()?"snapshot-capture":"presenter-before-shadow-replay");
    }
#endif
    return true;
}


const RecvxRoomGeometry *RecvxNativeRoomGeometryCache::get(uint64_t current,
    const RecvxRoomResourceView &view, unsigned node, char *error, size_t error_size, Model *&checked_model)
{
    if(generation!=current) { models.clear();generation=current;hits=misses=0;checked_model=nullptr; }
    const auto &m=view.model;
    if(!m.data || !m.size || node>=m.object_count)return nullptr;
    Model *model=nullptr;
    for(auto &entry:models) {
        const auto &v=entry.view;
        if(v.data==m.data && v.size==m.size && v.status==m.status &&
            v.object_count==m.object_count && v.texture_offset==m.texture_offset &&
            v.object_offset==m.object_offset) {model=&entry;break;}
    }
    // 只在一次同步遍历内复用整块字节核对结果。扩容可能移动所有模型。
    if (!model || checked_model != model) {
        checked_model = nullptr;
        try {
            if (!model) {
                model = &models.emplace_back();
                model->view = m;
            }
            if (model->bytes.size() != m.size || std::memcmp(model->bytes.data(), m.data, m.size)) {
                // 确保每个节点槽均可用，再发布新内容。任一分配失败也能从空槽重试。
                model->nodes.resize(m.object_count);
                for (auto &slot : model->nodes) slot.reset();
                model->bytes.assign(m.data, m.data + m.size);
            }
        } catch (const std::bad_alloc &) {
            if (error && error_size) std::snprintf(error, error_size, "room geometry cache allocation failed");
            return nullptr;
        }
        checked_model = model;
    }
    auto &geometry=model->nodes[node];
    if(geometry) {++hits;return geometry.get();}
    geometry = recvx::cnk::decode_node(view, node, error, error_size);
    if (!geometry) {
        checked_model = nullptr;
        return nullptr;
    }
    ++misses;
    return geometry.get();
}

namespace {
#include "steve_remains.inc"

struct PlayerHeadDraw {
    const RecvxRoomGeometry *geometry;
    const RecvxRoomSkinVertex *skin;
    const RecvxRoomSkinView *binding;
    uint32_t head_nodes;
    unsigned neck_node;
    unsigned rigid_node;
    unsigned blended_edges;
    bool detached_surface;
    unsigned first_index, index_count;
    float pivot[3], axis[3], cut[3];
    RecvxHunterDecapitationView flight;
    StevePoint basis[3], target[3], lateral;
    std::vector<RecvxHeadCutSegment> *seam;

    bool joint_at(unsigned offset,unsigned &joint) const
    {
        if(!skin) {joint=rigid_node;return true;}
        const unsigned vertex=geometry->indices[first_index+offset];
        if(vertex>=geometry->vertex_count)return false;
        const unsigned bone=skin[vertex].packed_weight>>24;
        if(bone>=binding->bone_count)return false;
        joint=binding->bone_nodes[bone];
        return true;
    }

    bool is_head(unsigned joint) const
    {
        return joint<32u && (head_nodes&(1u<<joint))!=0u;
    }

    float distance(const recvx::RoomVertex &v) const
    {
        return (v.x-cut[0])*axis[0]+(v.y-cut[1])*axis[1]+(v.z-cut[2])*axis[2];
    }

    void orient(const float *head)
    {
        // Undo the body's current death pose. Retain the orientation at impact
        // for free flight, or use the claw frame directly for a carried head.
        const auto &f=flight;
        const StevePoint spin{f.direction[1],0,-f.direction[0]};
        const float c=std::cos(f.roll),s=std::sin(f.roll);
        for(unsigned i=0;i<3u;++i) {
            const auto v=steve_point(f.head_basis+4u*i);
            basis[i]=steve_unit(steve_point(head+4u*i),v);
            target[i]=f.hold?steve_point(f.hold_matrix+4u*i):
                v*c+steve_cross(spin,v)*s+spin*((1.0f-c)*steve_dot(spin,v));
        }
        if(f.hold) {
            // RM7130 hand 8. Fingers 10..12 start at local X=1.73,
            // curve toward -Y, thumb 9 lies on -Z. Face forward is
            // local -Z on the player's skull. Keep its crown toward the tips.
            const auto finger=steve_unit(target[0],{1,0,0});
            target[2]=steve_unit(target[1],{0,1,0});
            target[0]=steve_unit(steve_cross(finger,target[2]),{1,0,0});
            target[1]=steve_cross(target[2],target[0]);
            for(unsigned axis_index=0;axis_index<3u;++axis_index) {
                flight.hold_matrix[12u+axis_index]+=
                    1.22f*flight.hold_matrix[axis_index]-
                    (0.18f+0.82f*RECVX_HUNTER_HEAD_RADIUS)*flight.hold_matrix[4u+axis_index]-
                    0.07f*flight.hold_matrix[8u+axis_index];
            }
        }
    }

    StevePoint rotate(StevePoint v) const
    {
        return target[0]*steve_dot(v,basis[0])+target[1]*steve_dot(v,basis[1])+
               target[2]*steve_dot(v,basis[2]);
    }
};

recvx::RoomVertex detached_head_vertex(recvx::RoomVertex vertex,const PlayerHeadDraw &draw)
{
    const auto &f=draw.flight;
    const auto center=steve_point(f.hold?f.hold_matrix+12:f.center);
    const auto local=steve_point(vertex)-steve_point(draw.pivot)-draw.basis[1]*RECVX_HUNTER_HEAD_RADIUS;
    steve_set(vertex,center+draw.rotate(local));
    const auto n=draw.rotate({vertex.nx,vertex.ny,vertex.nz});
    vertex.nx=n.x;vertex.ny=n.y;vertex.nz=n.z;
    if(f.hold) {
        vertex.tint[0]*=0.92f;vertex.tint[1]*=0.35f;vertex.tint[2]*=0.32f;
    }
    return vertex;
}

bool player_head_triangle(void *context,uint32_t offset,const recvx::RoomVertex triangle[3],
    std::vector<recvx::RoomVertex> &output)
{
    auto &draw=*static_cast<PlayerHeadDraw *>(context);
    if(offset>draw.index_count || draw.index_count-offset<3u)return false;
    bool head=false;
    for(unsigned corner=0;!head && corner<3u;++corner) {
        unsigned joint=0;
        if(!draw.joint_at(offset+corner,joint))return false;
        head=joint==draw.neck_node || draw.is_head(joint);
    }
    if(!head) {
        output.insert(output.end(),triangle,triangle+3u);
        return true;
    }

    recvx::RoomVertex body[4], detached[4], seam[2];
    unsigned body_count=0, head_count=0, seam_count=0;
    for(unsigned edge=0;edge<3u;++edge) {
        const auto &a=triangle[edge],&b=triangle[(edge+1u)%3u];
        const float da=draw.distance(a),db=draw.distance(b);
        if(da<=0.0f)body[body_count++]=a;
        if(da>=0.0f)detached[head_count++]=a;
        if((da<0.0f && db>0.0f) || (da>0.0f && db<0.0f)) {
            const float t=da/(da-db);
            const auto mix=[t](float from,float to) { return from+(to-from)*t; };
            recvx::RoomVertex v={mix(a.x,b.x),mix(a.y,b.y),mix(a.z,b.z),
                mix(a.nx,b.nx),mix(a.ny,b.ny),mix(a.nz,b.nz),mix(a.u,b.u),mix(a.v,b.v),mix(a.fog,b.fog)};
            for(unsigned i=0;i<4u;++i)v.tint[i]=mix(a.tint[i],b.tint[i]);
            body[body_count++]=v;
            detached[head_count++]=v;
            if(seam_count<2u)seam[seam_count++]=v;
        } else if(da==0.0f && seam_count<2u)seam[seam_count++]=a;
    }
    for(unsigned i=1;i+1u<body_count;++i)
        output.insert(output.end(),{body[0],body[i],body[i+1u]});
    if(head_count>=3u)draw.detached_surface=true;
    for(unsigned i=0;i<head_count;++i)detached[i]=detached_head_vertex(detached[i],draw);
    for(unsigned i=1;i+1u<head_count;++i)
        output.insert(output.end(),{detached[0],detached[i],detached[i+1u]});
    if(seam_count==2u && draw.seam)draw.seam->push_back({seam[0],seam[1]});
    return true;
}

// Blended packets are projected and depth sorted from signed strips. Split
// before capture so neither the OT nor a second view can reconnect the cut.
bool player_cut_blend(const RecvxRoomGeometry &source,unsigned batch_index,const recvx::RoomVertex *corners,
    recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,const RecvxRoomFogState *fog_state,
    const RecvxMonitorDrawViewContext &view,const RecvxNativeCnkMaterial &material,
    PlayerHeadDraw *head_cut,SteveDraw *axe)
{
    if((head_cut==nullptr)==(axe==nullptr))return false;
    const auto &batch=source.batches[batch_index];
    if(source.strip_record_count>RECVX_ROOM_GEOMETRY_MAX_STRIPS ||
       (axe && (axe->levels.size()!=batch.index_count ||
                (axe->legs && axe->lower.size()!=batch.index_count))))return false;
    try {
        static thread_local auto scratch=std::make_unique<RecvxRoomGeometry>();
        auto &mesh=*scratch;
        mesh.batch_count=1;
        mesh.batches[0]=batch;
        mesh.batches[0].first_index=0;
        mesh.strip_record_count=mesh.strip_corner_count=0;
        std::vector<recvx::RoomVertex> points,split;
        points.reserve(batch.index_count);
        const auto flush=[&]() {
            if(points.empty())return true;
            mesh.index_count=mesh.batches[0].index_count=static_cast<uint32_t>(points.size());
            mesh.strip_count=mesh.strip_record_count;
            for(auto &v:points)
                if(!recvx::cnk::sample_fog(v,camera,fog_state,material.fog && material.fog->enabled,
                                           nullptr,0))return false;
            if(!recvx_native_cnk_packet_present(renderer,mesh,0u,points.data(),mesh.index_count,
                                                camera,view,material))return false;
            points.clear();
            mesh.strip_record_count=mesh.strip_corner_count=0;
            return true;
        };
        const auto append=[&](const recvx::RoomVertex *vertices,uint32_t count,int32_t signed_count) {
            if(points.size()+count>RECVX_ROOM_GEOMETRY_MAX_INDICES && !flush())return false;
            // Each strip consumes at least three expanded corners.
            mesh.strips[mesh.strip_record_count++]={static_cast<uint32_t>(points.size()),count,signed_count,0u};
            mesh.strip_corner_count+=count/3u+2u;
            points.insert(points.end(),vertices,vertices+count);
            return true;
        };
        uint32_t consumed=0;
        for(uint32_t record=0;record<source.strip_record_count;++record) {
            const auto &strip=source.strips[record];
            if(strip.batch_index!=batch_index)continue;
            const int64_t n=strip.source_count;
            const auto length=n<0?-n:n;
            if(length<3 || length>static_cast<int64_t>(RECVX_ROOM_GEOMETRY_MAX_INDICES) ||
               strip.index_count!=3u*(static_cast<uint32_t>(length)-2u) || strip.first_index!=batch.first_index+consumed ||
               strip.index_count>batch.index_count-consumed)return false;
            if(!recvx_room_primitive_textured(batch.primitive_opcode) &&
               length>static_cast<int64_t>(RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS))return false;
            if(axe) {
                const int part=axe->part_at(axe->levels[consumed]);
                bool intact=part!=SteveDraw::on_cut;
                for(unsigned i=1;intact && i<strip.index_count;++i)
                    intact=axe->part_at(axe->levels[consumed+i])==part;
                if(intact) {
                    const bool fixed=!part && axe->legs;
                    const auto &pose=fixed?*axe->legs:*axe;
                    const auto *base=(fixed?axe->lower.data():corners)+consumed;
                    split.assign(base,base+strip.index_count);
                    for(auto &v:split)steve_set(v,pose.move(steve_point(v),part));
                    if(!append(split.data(),strip.index_count,strip.source_count))return false;
                } else {
                    for(unsigned i=0;i<strip.index_count;i+=3u) {
                        split.clear();
                        axe->triangle(consumed+i,corners+consumed+i,split);
                        if(split.size()>3u)++axe->blended_cuts;
                        for(size_t k=0;k<split.size();k+=3u)
                            if(!append(split.data()+k,3u,3))return false;
                    }
                }
                consumed+=strip.index_count;
                continue;
            }
            auto &draw=*head_cut;
            bool all_head=true,all_neck_or_head=true,any_neck_or_head=false;
            bool above=false,below=false;
            const auto *first=corners+consumed;
            for(unsigned i=0;i<strip.index_count;++i) {
                unsigned joint=0;
                if(!draw.joint_at(consumed+i,joint))return false;
                const bool head=draw.is_head(joint);
                const bool related=head || joint==draw.neck_node;
                all_head=all_head && head;
                all_neck_or_head=all_neck_or_head && related;
                any_neck_or_head=any_neck_or_head || related;
                const float d=draw.distance(first[i]);
                above=above || d>=0.0f;
                below=below || d<=0.0f;
            }
            // Keep hair and facial strips intact even when they hang below
            // the neck. A material may also contain unrelated body strips.
            if(all_head || (all_neck_or_head && !below)) {
                split.clear();
                for(unsigned i=0;i<strip.index_count;++i)split.push_back(detached_head_vertex(first[i],draw));
                first=split.data();
                draw.detached_surface=true;
            } else if(any_neck_or_head && above) {
                // The decoder already applied signed winding to each triple.
                // Include neck-only edges shared with opaque skin in the cap.
                for(unsigned i=0;i<strip.index_count;i+=3u) {
                    split.clear();
                    if(!player_head_triangle(&draw,consumed+i,first+i,split))return false;
                    for(size_t k=0;k<split.size();k+=3u)
                        if(!append(split.data()+k,3u,3))return false;
                }
                consumed+=strip.index_count;
                continue;
            }
            if(!append(first,strip.index_count,strip.source_count))return false;
            consumed+=strip.index_count;
        }
        return consumed==batch.index_count && flush();
    } catch(const std::bad_alloc &) {return false;}
}

#include "leg_bones.inc"
#include "neck_remains.inc"

bool align_appearance(SteveDraw &draw,const RecvxPlayerResource &resource,const RecvxRoomObjectWork *work)
{
    const auto *map=resource.appearance_target_nodes;
    for(unsigned n:{2u,5u,7u,11u})
        if(static_cast<unsigned>(map[n])>=resource.appearance.model.object_count)return false;
    draw.align_body(work,map);
    return true;
}

bool steve_display_pose(SteveDraw &draw,const RecvxPlayerResource &resource,
                        RecvxRoomObjectPose *pose,RecvxRoomObjectWork *work)
{
    const bool appearance=resource.appearance_data!=nullptr;
    if(appearance) {
        if(recvx_player_appearance_pose(&resource,pose,work) ||
           !align_appearance(draw,resource,work))return false;
    } else {
        const auto &model=resource.models[0];
        if(!model.pose || !model.work || model.model.object_count>RECVX_PLAYER_APPEARANCE_JOINTS ||
           model.model.object_count<22u)return false;
        std::copy_n(model.pose,model.model.object_count,pose);
        std::copy_n(model.work,model.model.object_count,work);
    }
    return draw.pose_crawl(resource,appearance,pose,work);
}

} // namespace

#include "leg_remains.inc"

// EN17 stores positions and faces only. Use the same local material and
// facet normals in the room and the item viewer, with separate light owners.
static void axe_corners(const recvx::art::AxeMesh &mesh,StevePoint origin,StevePoint blade,
    StevePoint handle,float scale,std::vector<recvx::RoomVertex> &corners)
{
    const auto side=steve_cross(blade,handle);
    corners.reserve(std::size(mesh.triangles)*3u);
    for(const auto &face:mesh.triangles) {
        const auto a=steve_point(mesh.nodes[face[0]]);
        const auto b=steve_point(mesh.nodes[face[1]]);
        const auto c=steve_point(mesh.nodes[face[2]]);
        const auto local=steve_cross(b-a,c-a);
        const auto n=steve_unit(blade*local.x+side*local.y+handle*local.z,side);
        const bool wood=a.z+b.z+c.z>-40.0f;
        for(const auto index:face) {
            const auto p=steve_point(mesh.nodes[index]);
            const auto pos=origin+(blade*p.x+side*p.y+handle*p.z)*scale;
            recvx::RoomVertex v{pos.x,pos.y,pos.z,n.x,n.y,n.z};
            if(wood) {
                const float grain=1.0f+0.09f*std::sin(18.0f*p.x+9.0f*p.y+0.3f*p.z);
                v.tint[0]=0.48f*grain;
                v.tint[1]=0.29f*grain;
                v.tint[2]=0.15f*grain;
            } else {
                // The two bevels meet at the thin outer rim. Keep that edge
                // brighter than the forged faces and the central socket.
                const float width=std::abs(p.x);
                const float steel=width<0.4f?0.36f:
                    std::abs(p.y)<0.02f?0.76f:0.43f+0.035f*width;
                v.tint[0]=steel*0.89f;
                v.tint[1]=steel*0.95f;
                v.tint[2]=steel;
            }
            corners.push_back(v);
        }
    }
}

bool recvx_native_axe_preview(recvx::QuadRenderer &renderer,const RecvxItemDisplayCamera &camera,
    const float *projection,const recvx::RoomLighting &lighting,const recvx::RoomScissor &scissor)
{
    const auto *mesh=recvx::art::axe_mesh();
    if(!mesh)return false;
    // DrawSubItem starts item 8 at Z(198) X(270). Express a 31 degree
    // rising shaft in that basis, before any pad/mouse rotation. The axe
    // has its own dimensions, independent of the knife node and its scale.
    float view[16];
    recvx_player_matrix_multiply(camera.cmat1,camera.rotmat,view);
    const auto x=steve_point(view),z=steve_point(view+8);
    constexpr float sine=0.7547096f,cosine=0.6560590f; // 31 + (198 - 180)
    const auto handle=x*cosine-z*sine;
    const auto blade=x*(-sine)-z*cosine;
    constexpr float scale=0.0975f;
    const auto origin=steve_point(view+12)+handle*(6.65f*scale);
    std::vector<recvx::RoomVertex> corners;
    axe_corners(*mesh,origin,blade,handle,scale,corners);
    const auto count=static_cast<uint32_t>(corners.size());
    const float white[4]={1,1,1,1};
    return renderer.draw_room(corners.data(),count,recvx::cnk::linear_indices(),count,projection,
        white,-1,true,false,nullptr,&lighting,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,
        false,true,&scissor);
}

bool recvx_native_axe(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const float *matrix,const float *ground)
{
    const auto *mesh=recvx::art::axe_mesh();
    const auto *view=recvx_monitor_model_draw_view_context();
    if(!mesh || !view || (!matrix && !ground))return false;
    const auto blade=matrix?steve_point(matrix+4):StevePoint{0,0,1};
    const auto handle=matrix?steve_point(matrix)*(-0.83205f)+steve_point(matrix+8)*0.55470f:StevePoint{1,0,0};
    const auto origin=matrix?steve_point(matrix+12):steve_point(ground)+handle*(7.0f*0.222f);
    recvx::RoomLighting light{};
    const bool auxiliary=renderer.source_target_active() || view->full_heat_scope;
    if(auxiliary) {
        if(!recvx_native_auxiliary_lighting(view->stage,camera,light))return false;
    } else if(view->light.valid) {
        const auto *room=recvx_monitor_room_runtime();
        if(!room || !recvx_native_material_lighting(view->light,room->state,0xffffffffu,
            matrix?room->state.ambient_character:room->state.ambient_item,matrix?0.5f:1.0f,light))return false;
    }
    std::vector<recvx::RoomVertex> corners;
    axe_corners(*mesh,origin,blade,handle,0.222f,corners);
    return submit_remains(renderer,camera,fog,fog_state,corners,-1,true,
        auxiliary || view->light.valid ? &light : nullptr);
}

bool recvx_native_spotter_smoke(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const float origin[3],unsigned age)
{
    const auto center=steve_point(origin);
    const auto *m=camera.view_matrix;
    const StevePoint right{m[0],m[4],m[8]},up{m[1],m[5],m[9]};
    std::vector<recvx::RoomVertex> particles;
    const auto point=[&](StevePoint p,float value,float alpha,bool arc) {
        recvx::RoomVertex v{};
        steve_set(v,p);v.ny=1.0f;
        v.tint[0]=arc?0.43f:value;v.tint[1]=arc?0.82f:value;v.tint[2]=arc?1.0f:value;
        v.tint[3]=alpha;particles.push_back(v);
    };
    for(unsigned n=0;n<7u;++n) {
        const unsigned tick=(age+n*9u)%63u;
        if(tick>=age)continue;
        const float t=float(tick)/63.0f,phase=float(n)*2.4f+t*6.0f;
        const auto p=center+StevePoint{0.8f*t*std::cos(phase),0.65f+5.0f*t,0.7f*t*std::sin(phase)};
        const float radius=0.38f+0.91f*t;
        const auto edge=[&](float angle) {
            return p+right*(radius*std::cos(angle))+up*(radius*std::sin(angle));
        };
        for(unsigned k=0;k<10u;++k) {
            point(p,0.12f,0.66f*(1.0f-t),false);
            point(edge(float(k)*0.62831853f),0.23f,0.0f,false);
            point(edge(float(k+1u)*0.62831853f),0.23f,0.0f,false);
        }
    }
    if(age<38u || age%93u<5u)for(unsigned n=0;n<4u;++n) {
        const float angle=float(age/2u)*1.83f+float(n)*1.5708f;
        const auto radial=right*std::cos(angle)+up*std::sin(angle);
        auto prev=center+radial*0.95f;
        for(unsigned k=1;k<=5u;++k) {
            const auto p=center+radial*(0.95f+0.28f*float(k))+
                up*(0.31f*std::sin(float(k)*2.6f+angle));
            const auto width=right*0.05f+up*0.045f;
            point(prev-width,1,1,true);point(prev+width,1,1,true);point(p-width,1,1,true);
            point(p-width,1,1,true);point(prev+width,1,1,true);point(p+width,1,1,true);
            prev=p;
        }
    }
    recvx::QuadRenderer::ShadowCasterScope caster(renderer,false);
    return submit_remains(renderer,camera,fog,fog_state,particles,-1,true);
}

bool recvx_native_neck_present(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    const std::vector<RecvxHeadCutSegment> &seam,const RecvxActorHeadGoreView &plane)
{
    return neck_present(renderer,camera,fog,fog_state,seam,steve_point(plane.normal),
                        steve_point(plane.lateral),steve_point(plane.origin),nullptr,&plane);
}

bool recvx_native_steve_hand_pose(const RecvxSteveFinishView &finish,
    const RecvxRoomEntityState &entity,const RecvxPlayerResource &resource,
    const RecvxWeaponHand &hand,unsigned index,RecvxRoomObjectWork *output)
{
    if(!resource.model_count || !resource.models[0].work || !hand.geometry || !hand.work ||
       !hand.model.object_count || hand.model.object_count>256u || !hand.node_flags.values ||
       hand.node_flags.count!=hand.model.object_count ||
       resource.models[0].model.object_count<22u || index>1u || !output)return false;
    SteveDraw draw{};
    draw.state=finish;
    draw.prepare(resource.models[0].work,entity);
    RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    if(!steve_display_pose(draw,resource,pose,work))return false;
    const unsigned source=9u+4u*index;
    const int wrist=resource.appearance_data?resource.appearance_target_nodes[source]:static_cast<int>(source);
    const float *anchor=wrist>=0?work[wrist].matrix:resource.models[0].work[source].matrix;
    const float sign=index?-1.0f:1.0f;
    const auto point=steve_point(anchor+12);
    const auto palm=draw.move(point,(finish.kind==1u || finish.split_age)?(index?-2:2):1);
    output[0]=hand.work[0];
    float *m=output[0].matrix;
    if(draw.plant>0.0f) {
        // The right and left hand meshes extend down local +X and -X.
        // Roll the palm onto the floor as the wrist reaches forward.
        const auto x=steve_unit(steve_point(m)*(1.0f-draw.plant)+draw.reach*(sign*draw.plant),draw.reach*sign);
        const auto z=steve_unit(StevePoint{-x.z,0,x.x},{1,0,0});
        const StevePoint y={x.y*z.z,x.z*z.x-x.x*z.z,-x.y*z.x};
        m[0]=x.x;m[1]=x.y;m[2]=x.z;
        m[4]=-y.x;m[5]=-y.y;m[6]=-y.z;
        m[8]=z.x;m[9]=z.y;m[10]=z.z;
    }
    m[12]=palm.x;m[13]=palm.y;m[14]=palm.z;
    const auto bottom=[&](const RecvxRoomGeometry &mesh,const float *basis) {
        float low=FLT_MAX;
        const auto *vertices=finish.relaxed && &mesh==hand.geometry && mesh.vertex_count==43u?
            finish.relaxed[index]:mesh.vertices;
        for(unsigned i=0;i<mesh.vertex_count;++i) {
            const auto &v=vertices[i];
            low=std::min(low,v.x*basis[1]+v.y*basis[5]+v.z*basis[9]+basis[13]);
        }
        return low;
    };
    m[13]+=std::max(0.0f,draw.root.y+0.02f-bottom(hand.geometry[0],m));
    if(finish.kind==1u || hand.model.object_count<2u)return true;

    // Keep attachment transforms relative to the installed hand. Move the
    // whole assembly together, without linking the drop to a moving actor.
    float inverse[16];
    if(recvx_player_matrix_inverse(hand.work[0].matrix,inverse))return false;
    const auto release=steve_point(finish.release[index]);
    const float age=static_cast<float>(finish.age);
    const float time=std::clamp(age/16.0f,0.0f,1.0f);
    const float yaw=static_cast<float>(finish.yaw)*0.0000958738f;
    const float angle=yaw+sign*(0.45f+1.8f*steve_ease(time));
    const float c=std::cos(angle),s=std::sin(angle);
    const float roll=(1.0f-steve_ease(time))*1.2f;
    const float a=std::cos(roll),b=std::sin(roll);
    const float base[16]={c,0,-s,0, s*b,a,c*b,0, s*a,-b,c*a,0, 0,0,0,1};
    float low=FLT_MAX;
    for(unsigned n=1;n<hand.model.object_count;++n) {
        output[n]=hand.work[n];
        float relative[16];
        recvx_player_matrix_multiply(inverse,hand.work[n].matrix,relative);
        recvx_player_matrix_multiply(base,relative,output[n].matrix);
        if(!(hand.node_flags.values[n]&8u))
            low=std::min(low,bottom(hand.geometry[n],output[n].matrix));
    }
    if(low==FLT_MAX)return true;
    const float bounce=std::clamp((age-16.0f)/6.0f,0.0f,1.0f);
    const float height=draw.ground.y+0.035f-low;
    const float distance=sign*(3.6f*time+0.45f*bounce);
    for(unsigned n=1;n<hand.model.object_count;++n) {
        auto *matrix=output[n].matrix;
        matrix[12]+=release.x+distance*std::cos(yaw);
        matrix[13]+=height+std::max(0.0f,release.y-height)*(1.0f-time*time)
                    +3.0f*time*(1.0f-time)+1.1f*bounce*(1.0f-bounce);
        matrix[14]+=release.z-distance*std::sin(yaw);
    }
    return true;
}

// A replacement has no ObjItm slot. Sample the original hair chain once per
// Game frame and rebuild this view's tree without editing the shared model.
static bool project_npc_ponytail(const RecvxCinematicHeadView &head, const RecvxRoomRuntimeView &room,
    RecvxRoomEntityState &local, RecvxPlayerModel &body, RecvxRoomObjectPose *pose,
    char *error, size_t error_size)
{
    const auto *view = recvx_monitor_model_draw_view_context();
    auto *tail = recvx::story_cast::Session::ponytail(head, room);
    if (!view || !tail || view->generation != tail->owner.room_generation || !head.pose ||
        !std::isfinite(head.scale) || head.scale <= 0.0f || body.model.object_count != 4u)
        return false;

    // bhObjClpn mode 0 keeps the translated tie point but clears the head
    // rotation. The source collision radii and segment lengths use model units.
    local.flags |= 0x1000u;
    if (recvx_room_entity_matrix(&local, head.work, 6u, error, error_size)) return false;
    const auto &actor = room.actor_state[head.slot];
    const bool reset = (actor.flags2 & 2u) != 0;
    const bool first = !tail->initialized;
    bool sampled = false;
    if (first || tail->frame != view->game_frame) {
        const bool restart = first || view->game_frame != tail->frame + 1u || (reset && !tail->reset);
        const bool enabled = (view->special_flags & 4u) &&
            (!(head.entity->status_flags & 0x01000000u) || view->player_sleep_count);
        if (restart || enabled) {
            RecvxRoomObjectWork parent_work[6];
            std::copy_n(head.work, 6, parent_work);
            auto *joint = parent_work[5].matrix;
            recvx::cinematic_rig::scale_basis(joint, 1.0f / head.scale);
            for (unsigned k = 12; k < 15u; ++k) joint[k] /= head.scale;
            if (restart) {
                // No previous O_WORK after install, a hidden interval or a cut.
                // Seed at the tie instead of injecting a velocity from world zero.
                tail->motion = {};
                tail->chain = {};
                std::copy_n(local.matrix, 16, tail->root);
                for (unsigned k = 12; k < 15u; ++k) tail->root[k] /= head.scale;
                std::copy_n(tail->root + 12, 3, tail->motion.position);
                for (unsigned i = 0; i < 4u; ++i) {
                    auto *segment = tail->chain.segments[i];
                    std::copy_n(tail->motion.position, 3, segment);
                    segment[1] -= 0.5f * static_cast<float>(i+1u);
                }
            }
            const RecvxPlayerHairParent parent{head.pose, parent_work, 6u, head.entity, &actor, nullptr, nullptr};
            if (recvx_player_hair_project(&parent, tail->root, &tail->motion, &tail->chain,
                    error, error_size)) return false;
            sampled = true;
            tail->reset = reset;
            if (restart) {
                recvx_system_frame_log("Native NPC ponytail: generation=%llu slot=%u slot_generation=%llu "
                    "game_frame=%u id=%u look=%s motion=%u flags2=0x%x pitch=%d yaw=%d\n",
                    static_cast<unsigned long long>(tail->owner.room_generation), head.slot,
                    static_cast<unsigned long long>(tail->owner.slot_generation), view->game_frame,
                    head.id, recvx_player_appearance_name(head.npc->choice), actor.motion_number, actor.flags2,
                    tail->chain.angles[0][0], tail->chain.angles[0][1]);
            }
        }
        tail->frame = view->game_frame;
        tail->initialized = true;
    }
    std::copy_n(body.pose, 4, pose);
    for (unsigned i = 0; i < 4u; ++i) {
        pose[i].angles[0] = tail->chain.angles[i][0];
        pose[i].angles[1] = tail->chain.angles[i][1];
    }
    body.pose = pose;
    recvx::cinematic_rig::scale_basis(local.matrix, head.scale);
    if (recvx_room_calc_tree_ordered(pose, 4u, body.work, local.matrix, error, error_size)) return false;
    if (sampled) {
        // Next bhCalcHair reads model 4's previous O_WORK, not the head joint.
        std::copy_n(body.work[0].matrix, 16, tail->root);
        for (unsigned k = 12; k < 15u; ++k) tail->root[k] /= head.scale;
    }
    return true;
}

bool recvx_native_player_model_present(recvx::QuadRenderer &renderer,
                        const RecvxRoomCameraView &camera,
                        const recvx::RoomFog &fog,
                        const RecvxRoomFogState *fog_state, unsigned model_index, bool stored, unsigned egg_slot,
                        const RecvxCinematicHeadView *cinematic_head)
{
    // Body, hair and face attachments are one shadow subject.  Keep a single
    // source group so each character owns one independently selected light.
    const bool egg=egg_slot!=UINT32_MAX;
    if (cinematic_head && (egg || model_index != 4u || !cinematic_head->work || !cinematic_head->entity))
        return false;
    const uint64_t motion_id = cinematic_head ? 0x100000000ull + cinematic_head->slot :
        egg ? 0x100000000ull + egg_slot : 0x400000000ull;
    recvx::QuadRenderer::MotionScope motion(renderer, motion_id);
    if (!egg && model_index != 4 && !recvx_monitor_player_body_visible()) return true;
    auto *npc = cinematic_head ? cinematic_head->npc : nullptr;
    if (!npc && model_index == 4 && !recvx_monitor_player_hair()) return !stored;
    const auto *resource = npc ? npc->resource.get() : recvx_monitor_player_resource();
    const auto *runtime = recvx_monitor_room_runtime();
    if (!resource || !runtime || !resource->model_count) return false;
    if (model_index >= resource->model_count) return false;
    const bool appearance = !egg && model_index == 0u && resource->appearance_data;
    if (!egg && model_index == 4u && resource->appearance_data) {
        const auto *hair = recvx_monitor_player_hair();
        if (hair && (hair->flags & 0x80u) && !hair->enemy_room) return true;
    }
    RecvxRoomActorState egg_actor={};RecvxRoomEntityState egg_entity={};
    if(egg) {
        unsigned ordinal=0;
        const int found=recvx_room_actor_graph_egg_view(runtime,egg_slot,&ordinal,&egg_actor,&egg_entity);
        if(found<0 || (found && ordinal!=model_index))return false;
        if(!found)return true;
        const auto *phase=recvx_monitor_model_draw_view_context();
        if(!phase)return false;
        if(!(phase->part_flags&2u) || !recvx_room_actor_render_enabled(&egg_entity,phase->state_flags) ||
           ((phase->game_flags&0x4000u) && (egg_entity.model_flags&0x40u)))return true;
    }
    SteveDraw steve{},legs{};
    const bool steve_active=!cinematic_head && !egg && (model_index==0u || model_index==4u) &&
        recvx_room_steve_finish(runtime,&steve.state) &&
        resource->models[0].work && resource->models[0].model.object_count>=22u;
    if(steve_active) {
        steve.hair=model_index==4u;
        steve.prepare(resource->models[0].work,runtime->player_state);
    }
    PlayerHeadDraw head_draw{};
    std::vector<RecvxHeadCutSegment> head_seam;
    const bool severed=!cinematic_head && !egg && recvx_room_actor_graph_hunter_decapitation(runtime,&head_draw.flight);
    const auto *attached=severed && model_index==4u?recvx_monitor_player_hair():nullptr;
    const bool move_attachment=attached && (attached->flags&0x80u) && !attached->enemy_room;
    if(move_attachment) {
        const auto &player=resource->models[0];
        if(!player.work || player.model.object_count<=5u)return false;
        const float *head=player.work[5].matrix;
        std::copy_n(head+12,3,head_draw.pivot);
        head_draw.orient(head);
    }
    auto body = appearance ? resource->appearance : resource->models[model_index];
    RecvxRoomObjectPose appearance_pose[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    RecvxRoomObjectWork appearance_work[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    const bool crawling=steve_active && !steve.hair && steve.state.kind==2u && steve.state.grounded;
    if (appearance || crawling) {
        if(crawling) {
            if(!steve_display_pose(steve,*resource,appearance_pose,appearance_work))return false;
        } else if (recvx_player_appearance_pose(resource, appearance_pose, appearance_work)) return false;
        if(steve_active && appearance && !crawling && !align_appearance(steve,*resource,appearance_work))return false;
        body.pose = appearance_pose;
        body.work = appearance_work;
    }
    if(egg) {
        const RecvxRoomObjectPose *pose=nullptr;const RecvxRoomObjectWork *work=nullptr;
        if(recvx_room_actor_graph_egg_pose(runtime,egg_slot,&pose,&work))return false;
        body.pose=const_cast<RecvxRoomObjectPose *>(pose);body.work=const_cast<RecvxRoomObjectWork *>(work);
    }
    const int head_node = appearance ? resource->appearance_target_nodes[5] : 5;
    bool cut_head=false;
    if(severed && model_index==0u && body.work && body.pose &&
        body.model.object_count<=32u && head_node>=0 && static_cast<unsigned>(head_node)<body.model.object_count) {
        const float *head=body.work[head_node].matrix;
        std::copy_n(head+12,3,head_draw.pivot);
        const unsigned head_index = static_cast<unsigned>(head_node);
        head_draw.head_nodes = 1u << head_index;
        if (appearance) {
            for (unsigned node = head_index + 1u; node < body.model.object_count; ++node) {
                const unsigned parent = resource->appearance_parents[node];
                if (parent<node && (head_draw.head_nodes & (1u << parent)))head_draw.head_nodes |= 1u << node;
            }
        }
        for(unsigned node=0;node<head_index;++node) {
            unsigned child=body.pose[node].child;
            while(child<body.model.object_count && child!=head_index) {
                const unsigned sibling=body.pose[child].sibling;
                if(sibling<=child)break;
                child=sibling;
            }
            if(child!=head_index)continue;
            head_draw.neck_node=node;
            head_draw.lateral=steve_point(body.work[node].matrix);
            const float *neck=body.work[node].matrix+12;
            for(unsigned axis=0;axis<3u;++axis)head_draw.axis[axis]=head_draw.pivot[axis]-neck[axis];
            break;
        }
        const float length=std::sqrt(head_draw.axis[0]*head_draw.axis[0]+head_draw.axis[1]*head_draw.axis[1]+head_draw.axis[2]*head_draw.axis[2]);
        cut_head=std::isfinite(length) && length>0.001f &&
            std::isfinite(head[12]) && std::isfinite(head[13]) && std::isfinite(head[14]);
        if(cut_head) {
            for(unsigned axis=0;axis<3u;++axis) {
                head_draw.axis[axis]/=length;
                head_draw.cut[axis]=head_draw.pivot[axis]-std::min(0.35f,length*0.65f)*head_draw.axis[axis];
            }
            head_draw.orient(head);
        }
    }
    unsigned texture_first=0,texture_count=0;
    if (npc) {
        if (!npc->bind(renderer, npc->head)) return false;
        texture_count = static_cast<unsigned>(npc->head.size());
    } else if (appearance) {
        texture_first = resource->texture_count;
        texture_count = body.texture_count;
    } else if(recvx_monitor_player_texture_view(model_index,
            &texture_first,&texture_count))return false;
    const auto *attachment = npc ? &npc->part :
        (model_index == 4u ? recvx_monitor_player_hair() : nullptr);
    const bool glasses = attachment && attachment->id == 1212u;
    if ((!body.skin && !egg && !glasses) || !body.work || !body.pose || !texture_count) return false;
    char error[192] = {};
    uint32_t shadow_status=recvx_monitor_player_draw_status();
    const float *entity_position = egg?egg_entity.position:runtime->player_state.position;
    const auto *shadow_work = appearance ? body.work : resource->models[0].work;
    const float *posed_shadow_anchor = shadow_work ? shadow_work[0].matrix + 12 : nullptr;
    RecvxRoomActorParentPresentation shadow_parent={};
    uint64_t shadow_owner=0x400000000ull;
    bool shadow_human=true;
    uint32_t source_model_flags=egg?egg_entity.model_flags:0;
    int source_draw_type=0;
    static std::vector<RecvxRoomSkinVertex> skin;
    skin.resize(body.skin?body.skin->vertex_count:0u);
    int skin_result;
    float head_scale = cinematic_head ? cinematic_head->scale : 1.0f;
    if (cinematic_head) {
        // Scripted player hair already has a controller. Only an NPC
        // ponytail needs independent motion. Glasses remain rigid.
        RecvxPlayerHairObject placement{};
        if (!attachment || resource->appearance_data ||
            recvx_player_hair_install(resource, glasses ? 3u : 0u, &placement) ||
            placement.id != attachment->id || placement.link_node != 5u ||
            body.model.object_count != (glasses ? 1u : 4u)) return false;
        RecvxRoomEntityState local{};
        local.flags = placement.flags;
        local.link_valid = 1;
        local.link_node = placement.link_node;
        std::copy_n(placement.link_offset, 3, local.link_offset);
        body.work = appearance_work;
        if (npc && !glasses) {
            if (!project_npc_ponytail(*cinematic_head, *runtime, local, body, appearance_pose, error, sizeof(error))) {
                const auto *phase = recvx_monitor_model_draw_view_context();
                fprintf(stderr, "Native boundary failure: boundary=npc.appearance.ponytail "
                    "generation=%llu frame=%u record=%u slot=%u id=%u look=%s reason=%s\n",
                    static_cast<unsigned long long>(recvx_monitor_room_generation()), phase ? phase->game_frame : 0u,
                    cinematic_head->record, cinematic_head->slot, cinematic_head->id,
                    recvx_player_appearance_name(npc->choice), *error ? error : "projected parent or hair chain");
                return false;
            }
        } else if (recvx_room_calc_model_ordered(&local, body.pose, body.model.object_count, body.work,
                cinematic_head->work, 6u, error, sizeof(error))) return false;
        source_draw_type = placement.draw_type;
        source_model_flags = placement.model_flags;
        shadow_status = cinematic_head->entity->status_flags;
        shadow_owner = recvx::QuadRenderer::actor_shadow_group(cinematic_head->slot, cinematic_head->id);
        shadow_human = recvx::QuadRenderer::human_shadow_actor(cinematic_head->id);
        entity_position = cinematic_head->entity->position;
        posed_shadow_anchor = cinematic_head->work[0].matrix + 12;
        skin_result = glasses ? RECVX_ROOM_OK :
            recvx_room_skin_evaluate(body.skin, body.bind_vertices, body.pose, body.work,
                body.model.object_count, 0, entity_position, skin.data(), skin.size(), error, sizeof(error));
    } else if(egg) {
        shadow_status=egg_entity.status_flags;shadow_human=false;
        shadow_owner=0x100000000ull+egg_slot;posed_shadow_anchor=body.work[0].matrix+12;
        skin_result=body.skin?recvx_room_skin_evaluate(body.skin,body.bind_vertices,body.pose,body.work,
            body.model.object_count,0,entity_position,skin.data(),skin.size(),error,sizeof(error)):0;
    } else if (model_index == 4) {
        const auto *hair = recvx_monitor_player_hair();
        RecvxRoomObjectDrawContext context = {};
        if (!recvx_monitor_object_draw_context(&context)) return false;
        if (!(context.part_flags & 4u) || !hair) return true;
        if (!stored && (!(context.part_flags & 1u) || !(hair->flags & 1u))) return true;
        if (!stored && (hair->flags & 0x80u) && !hair->enemy_room && !recvx_monitor_player_body_visible()) return true;
        uint32_t draw_status=hair->status_flags;
        if(hair->flags&0x80u) {
            uint32_t parent_status=recvx_monitor_player_draw_status();
            if(hair->enemy_room && (hair->enemy_room!=runtime || !hair->enemy_identity_valid ||
                hair->enemy_identity.slot!=hair->enemy_slot ||
                recvx_room_actor_graph_parent_scalar(runtime,hair->enemy_identity,1u,&parent_status))) return false;
            if(hair->enemy_room)parent_status=recvx_room_draw_parent_status(context.visibility,
                RECVX_ROOM_LINK_ENEMY,hair->enemy_slot,hair->enemy_identity.slot_generation,parent_status);
            draw_status=(draw_status&~0x1000000u)|(parent_status&0x1000000u);
        }
        if (stored && (hair->flags & 0x80u) && hair->id >= 1210u && !(context.part_flags & 1u)) return true;
        shadow_status=draw_status;
        if ((draw_status & 0x1000000u) && !context.sleep_count) return true;
        /* Object2's mdflg is source-owned independently of the hidden plp.
         * A cinematic parent does not inherit the gameplay body's gates. */
        const uint32_t model_flags = hair->model_flags;
        if ((!stored && (model_flags & 1u)) || ((context.game_flags & 0x4000u) && (model_flags & 0x40u))) return true;
        if (renderer.source_target_active()) context.shoulder_main_view=0;
        if (!recvx_room_object_cut_visible(&context,hair->flags,hair->hide)) return true;
        source_model_flags=model_flags;
        source_draw_type=hair->draw_type;
        posed_shadow_anchor=hair->matrix+12;
        if ((hair->flags & 0x80u) && hair->enemy_room) {
            if(recvx_room_actor_graph_parent_presentation(runtime,hair->enemy_identity,&shadow_parent))return false;
            if(!glasses && hair->link_node==5u &&
               darkside::actor_parts(renderer,*runtime,shadow_parent.slot))return true;
            if (hair->link_node == 5u) {
                // A detached NPC donor supplies its own head part in the actor pass.
                if (recvx::story_cast::Session::find(shadow_parent.id) &&
                    !recvx_room_actor_graph_morph_active(runtime, shadow_parent.slot)) return true;
                const int replaced = recvx_monitor_cinematic_player(shadow_parent.id, nullptr, nullptr);
                if (replaced < 0) return false;
                if (replaced && !recvx_room_actor_graph_morph_active(runtime, shadow_parent.slot)) {
                    if (resource->appearance_data) return true;
                    if (!recvx::cinematic_rig::place_head_part(*resource, *hair, body, appearance_work, head_scale))
                        return false;
                }
            }
            posed_shadow_anchor=shadow_parent.root_matrix+12;
            entity_position=shadow_parent.position;
            shadow_owner=recvx::QuadRenderer::actor_shadow_group(shadow_parent.slot,shadow_parent.id);
            shadow_human=recvx::QuadRenderer::human_shadow_actor(shadow_parent.id);
        } else if(hair->flags & 0x80u) {
            RecvxPlayerHairParent parent = {};
            if(recvx_player_hair_parent(resource,hair,&parent))return false;
            if(!glasses && hair->link_node==5u && darkside::player_parts(renderer))return true;
            posed_shadow_anchor=parent.work[0].matrix+12;
        }
        if (glasses) {
            if (!hair->model_ready || body.skin || body.model.object_count != 1u) return false;
            skin_result = RECVX_ROOM_OK; // The rigid geometry below uses the same prepared tree.
        } else if (body.work == appearance_work) {
            skin_result = recvx_room_skin_evaluate(body.skin, body.bind_vertices, body.pose, body.work,
                body.model.object_count, 0, entity_position, skin.data(), skin.size(), error, sizeof(error));
        } else {
            skin_result = recvx_player_hair_model_skin(resource, hair, entity_position,
                skin.data(), skin.size(), error, sizeof(error));
        }
    } else if (appearance || crawling) {
        skin_result = recvx_room_skin_evaluate(body.skin, body.bind_vertices, body.pose, body.work,
            body.model.object_count, 0, entity_position, skin.data(), skin.size(), error, sizeof(error));
    } else {
        skin_result = recvx_player_body_skin(resource, runtime->player_state.position,
            skin.data(), skin.size(), error, sizeof(error));
    }
    if (skin_result) {
        fprintf(stderr, "Native player skin rejected: %s\n", error);
        return false;
    }
    std::vector<RecvxRoomSkinVertex> lower_skin;
    RecvxRoomObjectPose lower_pose[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    RecvxRoomObjectWork lower_work[RECVX_PLAYER_APPEARANCE_JOINTS]{};
    if(steve_active && !steve.hair && steve.state.lower_count &&
       steve.state.lower_count==resource->models[0].model.object_count) {
        const auto &held=steve.state;
        if(body.model.object_count>RECVX_PLAYER_APPEARANCE_JOINTS)return false;
        if(appearance) {
            auto projected=std::make_unique<RecvxPlayerResource>(*resource);
            RecvxRoomObjectPose source_pose[RECVX_PLAYER_APPEARANCE_JOINTS]{};
            RecvxRoomObjectWork source_work[RECVX_PLAYER_APPEARANCE_JOINTS]{};
            std::copy_n(held.lower_pose,held.lower_count,source_pose);
            std::copy_n(held.lower_work,held.lower_count,source_work);
            projected->models[0].pose=source_pose;
            projected->models[0].work=source_work;
            if(recvx_player_appearance_pose(projected.get(),lower_pose,lower_work))return false;
        } else {
            std::copy_n(held.lower_pose,held.lower_count,lower_pose);
            std::copy_n(held.lower_work,held.lower_count,lower_work);
        }
        lower_skin.resize(skin.size());
        if(recvx_room_skin_evaluate(body.skin,body.bind_vertices,lower_pose,lower_work,
            body.model.object_count,0,held.origin,lower_skin.data(),lower_skin.size(),error,sizeof(error)))return false;
        legs.state=held;legs.fixed=true;
        legs.prepare(held.lower_work,runtime->player_state);
        if(appearance && !align_appearance(legs,*resource,lower_work))return false;
        steve.legs=&legs;
    }
    // Classify at bind time so arms behind the hip never become part of
    // the legs, even when the two poses no longer share a world transform.
    std::vector<SteveDraw::BindPoint> cuts;
    if(steve_active && !steve.hair && body.skin) {
        const int pelvis=appearance?resource->appearance_target_nodes[2]:2;
        if(pelvis<0 || static_cast<unsigned>(pelvis)>=body.model.object_count)return false;
        cuts.reserve(skin.size());
        float low=FLT_MAX;
        for(size_t v=0;v<skin.size();++v) {
            const auto &bind=body.bind_vertices[v];
            const unsigned bone=body.skin->bone_nodes[bind.packed_weight>>24];
            if(bone>=body.model.object_count)return false;
            const int role=appearance?resource->appearance_source_nodes[bone]:static_cast<int>(bone);
            if(role>=14)low=std::min(low,(steve.legs?lower_skin:skin)[v].position[1]);
            cuts.push_back(SteveDraw::bind_point(
                bind.position[0]+body.skin->origins[bone][0]-body.skin->origins[pelvis][0],
                bind.position[1]+body.skin->origins[bone][1]-body.skin->origins[pelvis][1],role));
        }
        if(steve.state.kind==2u && low!=FLT_MAX)(steve.legs?legs:steve).leg_lift=(0.035f-low)*
            steve_ease((static_cast<float>(steve.state.age)-12.0f)/7.0f);
    }
    recvx::QuadRenderer::ShadowCasterScope caster(renderer,shadow_human && (shadow_status&8u)==0u,shadow_owner,entity_position,posed_shadow_anchor);
    RecvxRoomResourceView view = {};
    view.data = appearance ? body.model.data : resource->data;
    view.size = appearance ? body.model.size : resource->size;
    view.model = body.model;
    if (model_index == 4u || (model_index == 0u && !appearance && !egg)) {
        if (!body.material_data || !body.node_flags.values ||
            body.node_flags.count != body.model.object_count ||
            recvx_effect_parse_mld(body.material_data, body.model.size, &view.model)) return false;
    }
    static RecvxNativeRoomGeometryCache player_geometry;
    static uint64_t appearance_revision = 0;
    const uint64_t current_appearance_revision = recvx_monitor_player_appearance_revision();
    if (appearance_revision != current_appearance_revision) {
        player_geometry = {};
        appearance_revision = current_appearance_revision;
    }
    unsigned draws = 0, batches = 0;
    unsigned lighting_batches = 0;
    static uint64_t head_trace_generation = 0;
    const uint64_t room_generation = recvx_monitor_room_generation();
    static uint64_t player_node_trace_generation = 0;
    const auto *view_context = recvx_monitor_model_draw_view_context();
    if (!view_context) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context caller=player-model-present reason=completed-game-view-unavailable\n");
        return false;
    }
    // Match embedded and separate heads. Only the body can carry skinned hands.
    recvx::RoomFog body_fog=fog;
    const bool head_part=model_index==4u && attachment && (attachment->flags&0x80u) && !attachment->enemy_room;
    if (!egg && !cinematic_head && !severed && !steve_active && (!model_index || head_part)) {
        recvx_native_player_fade(body_fog,*view_context,camera,renderer);
        if (!model_index && body_fog.shoulder_fade>0.0f) for (unsigned hand=0;hand<2u;++hand) {
            const unsigned source=9u+4u*hand;
            const int wrist=appearance?resource->appearance_target_nodes[source]:static_cast<int>(source);
            if (wrist<0 || static_cast<unsigned>(wrist)>=body.model.object_count) continue;
            std::copy_n(body.work[wrist].matrix+12,3,body_fog.wrists[hand]);
            body_fog.wrists[hand][3]=1.0f;
        }
    }
    RecvxNativeCnkModelScope model_snapshot(motion_id,
        (model_index==4u || egg)?source_model_flags:runtime->player_state.model_flags,(body.model.status&0x80u)!=0,
        shadow_human && (shadow_status&8u)==0u,shadow_owner,entity_position,posed_shadow_anchor);
    const auto *light_frame = view_context->light.valid ? &view_context->light : nullptr;
    const auto *room_runtime = recvx_monitor_room_runtime();
    RecvxNativeRoomGeometryCache::Model *checked_model=nullptr;
    SteveMesh finish_mesh(steve,lower_work);
    bool wii_body=false;
    unsigned coat_profile=wardrobe::none;
    for (unsigned node = 0; node < body.model.object_count; ++node) {
        RecvxMldObjectView object = {};
        if (recvx_effect_mld_object(&view.model, node, &object)) return false;
        if (model_index == 4u) object.eval_flags = body.node_flags.values[node];
        if (model_index == 0 && player_node_trace_generation != room_generation) {
            unsigned group_vertices = 0;
            bool group_bound = false;
            for (const auto &candidate : body.skin->groups) {
                if (candidate.vertex_count && candidate.owner_node == node) {
                    group_bound = true;
                    group_vertices = candidate.vertex_count;
                    break;
                }
            }
            fprintf(stderr, "Native player source node: node=%u model_offset=0x%08x "
                "eval_flags=0x%08x skin_group=%s skin_vertices=%u\n",
                node, object.model_offset, object.eval_flags,
                group_bound ? "bound" : "missing", group_vertices);
        }
        if (model_index == 0 && node == static_cast<unsigned>(head_node)) {
            const char *skin_binding = "missing";
            for (const auto &candidate : body.skin->groups)
                if (candidate.vertex_count && candidate.owner_node == node) {
                    skin_binding = "bound";
                    break;
                }
            recvx_system_frame_log("Native player head source node: node=%u model_offset=0x%08x "
                "eval_flags=0x%08x object_count=%u skin_group=%s "
                "visibility_gate=%s\n",
                node, object.model_offset, object.eval_flags, body.model.object_count,
                skin_binding, (object.model_offset == UINT32_MAX || (object.eval_flags & 8u)) ?
                    "filtered" : "draw-candidate");
        }
        if (object.model_offset == UINT32_MAX || (object.eval_flags & 8u)) continue;
        auto &cache = npc ? npc->geometry : player_geometry;
        const auto *geometry=cache.get(room_generation,view,node,error,sizeof(error),checked_model);
        if (!geometry) {
            fprintf(stderr, "Native player geometry rejected: node=%u reason=%s\n", node, error);
            return false;
        }
        if (!recvx::cnk::valid_counts(*geometry)) return false;
        if (model_index == 0 && node == 1 && player_node_trace_generation != room_generation) {
            for (unsigned batch_index = 0; batch_index < geometry->batch_count; ++batch_index) {
                if (!recvx::cnk::valid_batch(*geometry, batch_index)) return false;
                const auto &batch = geometry->batches[batch_index];
                float minimum_u = 1.0f, minimum_v = 1.0f;
                float maximum_u = 0.0f, maximum_v = 0.0f;
                for (unsigned corner = 0; corner < batch.index_count; ++corner) {
                    const auto uv = geometry->corner_uv[batch.first_index + corner];
                    minimum_u = (std::min)(minimum_u, uv[0]);
                    minimum_v = (std::min)(minimum_v, uv[1]);
                    maximum_u = (std::max)(maximum_u, uv[0]);
                    maximum_v = (std::max)(maximum_v, uv[1]);
                }
                fprintf(stderr, "Native player body material: node=1 batch=%u texture=%u "
                    "texture_word=0x%04x strip_flags=0x%02x blend=0x%02x indices=%u "
                    "uv=%.4f,%.4f..%.4f,%.4f\n",
                    batch_index, batch.texture_word & 0xfffu, batch.texture_word,
                    batch.strip_flags, batch.material_blend, batch.index_count,
                    minimum_u, minimum_v, maximum_u, maximum_v);
            }
        }
        if (model_index == 0 && node == static_cast<unsigned>(head_node) && head_trace_generation != room_generation) {
            unsigned texture_min = UINT_MAX, texture_max = 0, corners = 0;
            float minimum[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
            float maximum[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
            for (unsigned batch_index = 0; batch_index < geometry->batch_count; ++batch_index) {
                const auto &batch = geometry->batches[batch_index];
                if (!recvx::cnk::valid_batch(*geometry, batch_index)) return false;
                texture_min = (std::min)(texture_min, batch.texture_word & 0xfffu);
                texture_max = (std::max)(texture_max, batch.texture_word & 0xfffu);
                for (unsigned index = 0; index < batch.index_count; ++index) {
                    const unsigned offset = batch.first_index + index;
                    if (geometry->indices[offset] >= geometry->vertex_count) return false;
                    const auto &sample = geometry->vertices[geometry->indices[offset]];
                    const float *matrix = body.work[node].matrix;
                    const float point[3] = {
                        sample.x*matrix[0]+sample.y*matrix[4]+sample.z*matrix[8]+matrix[12],
                        sample.x*matrix[1]+sample.y*matrix[5]+sample.z*matrix[9]+matrix[13],
                        sample.x*matrix[2]+sample.y*matrix[6]+sample.z*matrix[10]+matrix[14]};
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        minimum[axis] = (std::min)(minimum[axis], point[axis]);
                        maximum[axis] = (std::max)(maximum[axis], point[axis]);
                    }
                    ++corners;
                }
            }
            fprintf(stderr, "Native player head diagnostic: node=%u textures=%u..%u corners=%u "
                "bounds=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f skin_group=%s "
                "scope=production-geometry-not-pixels\n",
                node, texture_min, texture_max, corners,
                minimum[0], minimum[1], minimum[2], maximum[0], maximum[1], maximum[2],
                [&]() { for (const auto &candidate : body.skin->groups)
                    if (candidate.vertex_count && candidate.owner_node == node) return "bound";
                    return "missing"; }());
            head_trace_generation = room_generation;
        }
        const RecvxRoomSkinGroup *group = nullptr;
        if(body.skin)for (const auto &candidate : body.skin->groups)
            if (candidate.vertex_count && candidate.owner_node == node) group = &candidate;
        if (group && (group->vertex_count != geometry->vertex_count ||
            group->first_vertex > skin.size() ||
            group->vertex_count > skin.size() - group->first_vertex)) return false;
        if (model_index == 4 && !glasses && !group) return false;
        if(!egg && !model_index && node==1u && group && !severed &&
           darkside::player_parts(renderer)) {
            darkside::Stats stats{};
            const auto *wearer=recvx_monitor_player_actor();
            if(!wearer || !darkside::draw_model(steve_active?&finish_mesh:nullptr,renderer,
                darkside::live(),*body.skin,body.work,body.model.object_count,UINT32_MAX,nullptr,false,
                wearer->draw_type,camera,body_fog,fog_state,*view_context,stats))return false;
            player_node_trace_generation=room_generation;
            recvx_system_frame_log("Native Wii player submitted: vertices=%u indices=%u batches=%u\n",
                stats.vertices,stats.indices,stats.batches);
            if(!steve_active)return model_snapshot.finish();
            wii_body=true;
            ++draws;
            batches+=stats.batches;
            if(light_frame || renderer.source_target_active() || view_context->full_heat_scope)
                lighting_batches+=stats.batches;
            break;
        }
        const auto *linked_hair=steve_active && steve.hair && steve.motion>0.0f?
            recvx_monitor_player_hair():nullptr;
        const bool follow_head=linked_hair && (linked_hair->flags&0x80u) && !linked_hair->enemy_room;
        static thread_local recvx::cnk::NodeScratch node_scratch;
        if (!node_scratch.begin(*geometry)) return false;
        auto *vertices = node_scratch.positions();
        for (unsigned index = 0; index < geometry->vertex_count; ++index) {
            auto &vertex = vertices[index];
            if (group) {
                const auto &sample = skin[group->first_vertex + index];
                vertex = {sample.position[0] + entity_position[0],
                          sample.position[1] + entity_position[1],
                          sample.position[2] + entity_position[2],
                          sample.normal[0], sample.normal[1], sample.normal[2]};
            } else {
                vertex = recvx::cnk::rigid(geometry->vertices[index], body.work[node].matrix);
            }
            if (head_scale != 1.0f) {
                vertex.nx /= head_scale;
                vertex.ny /= head_scale;
                vertex.nz /= head_scale;
            }
            if(follow_head)steve.raise_hair(vertex,resource->models[0].work);
            if(move_attachment)vertex=detached_head_vertex(vertex,head_draw);
        }
        wardrobe::Layer outerwear;
        if(!egg && !severed && !model_index && node==1u && group) {
            const unsigned wearer=wardrobe::live_profile();
            if(wardrobe::worn(wearer) && !outerwear.fit(wearer,body.work,body.model.object_count,
                *body.skin,body.bind_vertices,*group,node_scratch.fit_positions(geometry->vertex_count)))return false;
            coat_profile=outerwear.profile;
        }
        // 先完成头发跟随、头部位移和衣服拟合，再按角点首次引用的顺序采雾。
        const bool fog_disabled=model_index==4u && (source_model_flags&0x10u) &&
            (view_context->state_flags&2u);
        recvx::RoomFog node_fog=body_fog;
        if (fog_disabled) node_fog.enabled=false;
        const auto prepare_vertex = [&](unsigned, recvx::RoomVertex &v) {
            return recvx::cnk::sample_fog(v, camera, fog_state, fog.enabled && !fog_disabled, error, sizeof(error));
        };
        for (unsigned batch_index = 0; batch_index < geometry->batch_count; ++batch_index) {
            const auto &batch = geometry->batches[batch_index];
            const unsigned texture = batch.texture_word & 0xfffu;
            if ((recvx_room_primitive_textured(batch.primitive_opcode) && (texture >= texture_count || (batch.texture_word & 0x2000u) ||
                (batch.texture_word >> 14) > 1)) || (batch.material_blend != 0x25u && batch.material_blend != 0x21u)) return false;
            if (!node_scratch.expand(*geometry, batch_index, prepare_vertex)) return false;
            auto *corners = node_scratch.corners();
            const uint32_t diffuse = batch.diffuse_bgra;
            const float color[4] = {((diffuse >> 16)&255)/255.0f,
                ((diffuse >> 8)&255)/255.0f, (diffuse&255)/255.0f, (diffuse >> 24)/255.0f};
            recvx::RoomLighting character_lighting = {};
            const bool auxiliary=renderer.source_target_active() || view_context->full_heat_scope;
            const bool use_character_lighting = (auxiliary || light_frame) && recvx_native_material_uses_lighting(batch.primitive_opcode, batch.strip_flags);
            if(use_character_lighting && auxiliary && !recvx_native_auxiliary_lighting(view_context->stage,camera,character_lighting))return false;
            if (use_character_lighting && !auxiliary && (!room_runtime ||
                !recvx_native_material_lighting(*light_frame, room_runtime->state, batch.ambient_bgra,
                    room_runtime->state.ambient_character, 0.5f, character_lighting))) return false;
            RecvxNativeCnkMaterial material{};std::copy_n(color,4,material.color);
            material.texture_slot=recvx_room_primitive_textured(batch.primitive_opcode)?
                static_cast<int>((npc ? recvx::QuadRenderer::actor_texture_slot :
                    recvx::QuadRenderer::player_texture_slot)+texture_first+texture):-1;
            material.linear=(batch.texture_word>>14)!=0;
            material.fog=fog_disabled && node_fog.shoulder_fade==0.0f?nullptr:&node_fog;
            material.lighting=use_character_lighting?&character_lighting:nullptr;
            material.camera_light=use_character_lighting && auxiliary;material.lighting_stage=view_context->stage;
            material.additive=batch.material_blend==0x21u;material.alpha_depth_write=true;
            material.source_control_flags=model_index==4u?((source_model_flags&8u)?0x2500u:0x100u):0u;
            const auto *source_actor=recvx_monitor_player_actor();
            if(model_index!=4u && !source_actor)return false;
            // Hair consumes its installed lkmtab draw type, independently of RDT slot2.
            material.source_draw_type=egg?egg_actor.draw_type:model_index==4u?source_draw_type:source_actor->draw_type;
            RecvxNativeCnkTriangleFilter head_filter=nullptr;
            void *filter_context=&head_draw;
            if(steve_active) {
                // Hair is a separate linked model. Keep its strips intact
                // with one side of the head instead of stretching across it.
                const int role=appearance?resource->appearance_source_nodes[node]:static_cast<int>(node);
                const bool left=!steve.hair && ((role>=10 && role<=13) || role>=18);
                steve.levels.assign(batch.index_count,SteveDraw::BindPoint{left?-1.0f:1.0f,
                    !steve.hair && role>=14?-1.0f:1.0f});
                if(group && !steve.hair)for(unsigned i=0;i<batch.index_count;++i)
                    steve.levels[i]=cuts[group->first_vertex+geometry->indices[batch.first_index+i]];
            }
            if(steve_active && steve.legs) {
                if (batch.index_count) steve.lower.assign(corners, corners + batch.index_count);
                else steve.lower.clear();
                for(unsigned i=0;i<batch.index_count;++i) {
                    auto &v=steve.lower[i];
                    const unsigned index=geometry->indices[batch.first_index+i];
                    if(group) {
                        const auto &saved=lower_skin[group->first_vertex+index];
                        steve_set(v,steve_point(saved.position)+legs.ground);
                        v.nx=saved.normal[0];v.ny=saved.normal[1];v.nz=saved.normal[2];
                    } else {
                        const auto &sample=geometry->vertices[index];
                        const auto *m=lower_work[node].matrix;
                        v.x=sample.x*m[0]+sample.y*m[4]+sample.z*m[8]+m[12];
                        v.y=sample.x*m[1]+sample.y*m[5]+sample.z*m[9]+m[13];
                        v.z=sample.x*m[2]+sample.y*m[6]+sample.z*m[10]+m[14];
                        v.nx=sample.nx*m[0]+sample.ny*m[4]+sample.nz*m[8];
                        v.ny=sample.nx*m[1]+sample.ny*m[5]+sample.nz*m[9];
                        v.nz=sample.nx*m[2]+sample.ny*m[6]+sample.nz*m[10];
                    }
                }
            }
            if(steve_active) {
                steve.coat=outerwear.opaque(*geometry,batch_index,material)?&outerwear:nullptr;
                if(batch.strip_flags&8u) {
                    if(!player_cut_blend(*geometry,batch_index,corners,renderer,camera,fog_state,
                                         *view_context,material,nullptr,&steve))return false;
                    if(use_character_lighting)++lighting_batches;
                    ++batches;
                    continue;
                }
                material.filter_capture_opaque=true;
                filter_context=&steve;
                head_filter=steve_triangle;
            } else if(cut_head && (group || head_draw.is_head(node) || node==head_draw.neck_node)) {
                head_draw.rigid_node=node;
                head_draw.geometry=geometry;
                head_draw.skin=group?skin.data()+group->first_vertex:nullptr;
                head_draw.binding=body.skin;
                head_draw.first_index=batch.first_index;
                head_draw.index_count=batch.index_count;
                head_draw.seam=&head_seam;
                if(batch.strip_flags&8u) {
                    const auto before=head_seam.size();
                    if(!player_cut_blend(*geometry,batch_index,corners,renderer,camera,fog_state,
                                         *view_context,material,&head_draw,nullptr))return false;
                    head_draw.blended_edges+=static_cast<unsigned>(head_seam.size()-before);
                    if(use_character_lighting)++lighting_batches;
                    ++batches;
                    continue;
                }
                material.filter_capture_opaque=true;
                head_filter=player_head_triangle;
            }
            if(!head_filter && outerwear.opaque(*geometry,batch_index,material)) {
                head_filter=wardrobe::Layer::visible;filter_context=&outerwear;
            }
            if(!recvx_native_cnk_packet_present(renderer,*geometry,batch_index,corners,batch.index_count,
                camera,*view_context,material,head_filter,filter_context))return false;
            if (use_character_lighting) ++lighting_batches;
            ++batches;
        }
        steve.coat=nullptr;
        if(!wardrobe::draw_layer(outerwear,steve_active?&finish_mesh:nullptr,renderer,camera,
                                 body_fog,fog_state,*view_context))return false;
        ++draws;
    }
    if(steve_active) {
        if(!steve.hair) {
            recvx_system_frame_log("Native Steve cut: generation=%llu model=%u wii=%u coat=%u "
                "kind=%u age=%u split=%u held=%u blended_cuts=%u caps=%zu\n",
                static_cast<unsigned long long>(room_generation),
                static_cast<unsigned>(recvx_monitor_live_appearance()),wii_body?1u:0u,coat_profile,
                steve.state.kind,steve.state.age,steve.state.split_age,steve.state.lower_count,
                steve.blended_cuts,(steve.red.size()+legs.red.size())/6u);
            if(steve.state.kind==2u) {
                const unsigned duration=steve.state.grounded+RECVX_STEVE_CRAWL_TICKS;
                (steve.legs?legs:steve).spray(0,steve.state.age,duration);
                if(!steve.state.split_age)steve.spray(1,steve.state.age,duration);
                if(steve.legs)steve.red.insert(steve.red.end(),legs.red.begin(),legs.red.end());
            }
            if(steve.state.kind==1u || steve.state.split_age) {
                steve.spray(2,steve.state.age-steve.state.split_age,42u);
                steve.spray(-2,steve.state.age-steve.state.split_age,42u);
            }
        }
        const auto submit_finish=[&](std::vector<recvx::RoomVertex> &points,int slot) {
            return submit_remains(renderer,camera,fog,fog_state,points,slot);
        };
        if(!submit_finish(steve.red,-1))return false;
        if(!steve.hair) {
            std::vector<recvx::RoomVertex> details;
            if(!steve_detail_vertices(renderer,steve,details) ||
               !submit_finish(details,static_cast<int>(recvx::QuadRenderer::steve_remains_texture_slot)))return false;
        }
    }
    if(cut_head && head_draw.detached_surface) {
        if(!neck_present(renderer,camera,fog,fog_state,head_seam,steve_point(head_draw.axis),
                         head_draw.lateral,steve_point(head_draw.cut),&head_draw))return false;
        recvx_system_frame_log("Native hunter decapitation submitted: room_generation=%llu "
            "contour=%zu held=%u age=%u faces=2 blended_edges=%u scope=presentation\n",
            static_cast<unsigned long long>(room_generation), head_seam.size(),
            head_draw.flight.hold, head_draw.flight.age, head_draw.blended_edges);
    }
    if (model_index == 0 && player_node_trace_generation != room_generation)
        player_node_trace_generation = room_generation;
    recvx_system_frame_log("Native player %s submitted: draws=%u batches=%u lighting_batches=%u light_scale=0.5\n",
            glasses ? "glasses" : model_index == 4 ? "ponytail" : "body", draws, batches, lighting_batches);
    return model_snapshot.finish();
}

