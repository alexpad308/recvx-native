#pragma once
#include "platform/pc/modern/input/keyboard.h"
#include "platform/pc/modern/app/cnk_packet_present.h"

// Cosmetic state belongs to the current story session, not the PS2 actor pool.
// Profile order matches SYSTEM.AFS entries 10..12.
namespace wardrobe {
constexpr unsigned none=3;
unsigned live_profile();
unsigned actor_profile(unsigned id);
// Borrow live preferences only for the story session. Saves and snapshots
// always keep the original three bits, even during a manual override.
class StoryJackets {
    inline static const RecvxJackets *active=nullptr;
public:
    explicit StoryJackets(const RecvxJackets *settings) { active=settings; }
    StoryJackets(const StoryJackets &)=delete;
    StoryJackets &operator=(const StoryJackets &)=delete;
    ~StoryJackets() { active=nullptr; }
    static int choice(unsigned profile) { return active?(*active)[profile]:-1; }
};
static_assert(recvx_story_jackets.size()==none);
inline bool worn(unsigned profile) {
    if(profile>=none)return false;
    const int value=StoryJackets::choice(profile);
    return value<0?(recvx_monitor_outfits()&(1u<<profile))!=0:value!=0;
}
enum Point : unsigned { Island=1, Locker, Antarctic, Midpoint };
inline unsigned available(unsigned point) {
    unsigned mask=0;
    switch(point) {
    case Locker: mask=2u; break;
    case Antarctic: mask=3u; break;
    case Island: case Midpoint: mask=5u; break;
    default: return 0;
    }
    for(unsigned i=0;i<none;++i)if(StoryJackets::choice(i)>=0)mask&=~(1u<<i);
    return mask;
}
inline unsigned room_point(const RecvxMonitorDrawViewContext &view)
{
    if(view.room_case)return 0;
    if(view.stage==2u && view.room==4u)return Island;
    if(view.stage==7u && view.room==9u)return Locker;
    if(view.stage==9u && view.room==23u)return Antarctic;
    return 0;
}
inline bool hide_suit(const RecvxMonitorDrawViewContext &view,unsigned object,unsigned texture)
{
    // RM7090 map node 3. Leave the hanger (7), hook (16) and door (node 2).
    return object==3u && texture==21u && room_point(view)==Locker && worn(1u);
}

// Original SKIN/CNK remain immutable. Only opaque triangles underneath a
// fitted shell are filtered, synchronously, before main or mirror capture.
struct Layer {
    unsigned profile=none;
    const RecvxRoomObjectWork *work=nullptr;
    unsigned count=0;
    const RecvxRoomSkinView *skin=nullptr;
    const RecvxRoomSkinVertex *bind=nullptr;
    const uint16_t *indices=nullptr;

    bool fit(unsigned role,const RecvxRoomObjectWork *pose,unsigned nodes,
        const RecvxRoomSkinView &source,const RecvxRoomSkinVertex *rest,
        const RecvxRoomSkinGroup &group,std::vector<recvx::RoomVertex> &vertices);
    bool opaque(const RecvxRoomGeometry &mesh,unsigned batch,RecvxNativeCnkMaterial &material);
    bool covers(uint32_t offset) const;
    static bool visible(void *context,uint32_t offset,const recvx::RoomVertex triangle[3],
        std::vector<recvx::RoomVertex> &output);
    bool draw(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
        const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
        const RecvxMonitorDrawViewContext &view) const;
};
bool display(unsigned object,recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxMonitorDrawViewContext &view);
}
