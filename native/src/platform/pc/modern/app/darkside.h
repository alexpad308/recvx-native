#pragma once
#include "platform/pc/modern/app/cnk_packet_present.h"

namespace darkside {
// Order is shared with tools/assets/darkside_cast.py and the launcher.
enum Role : unsigned { Claire, Chris, Steve, Alfred, Dress, FirstForm, None };
struct Selection {
    unsigned variant[None]{};
    bool parse(const wchar_t *key,const wchar_t *value);
};
// Check imported files without changing the selected cast or binding textures.
bool imported(Role role,unsigned variant);
void select(const Selection &choices);
Role live();
Role actor(unsigned id,bool cinematic);
bool player_parts(recvx::QuadRenderer &renderer);
float lamp_offset(recvx::QuadRenderer &renderer);
bool actor_parts(recvx::QuadRenderer &renderer,const RecvxRoomRuntimeView &room,unsigned slot);
struct Stats {unsigned vertices=0,indices=0,batches=0;};
bool draw(recvx::QuadRenderer &renderer,Role role,const RecvxRoomSkinView &skin,
    const RecvxRoomObjectWork *work,unsigned count,unsigned actor_slot,const RecvxRoomDisplayedFace *face,
    bool room_light,int32_t draw_type,const RecvxRoomCameraView &camera,const recvx::RoomFog &fog,
    const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view,Stats &stats);
}
