#pragma once
#include <array>
#include <string>

// In priority order in the bindings editor. Each row owns three stable slots.
// Profiles 0/1 use Windows VKs plus wheel pulses, 2/3 use physical pad codes.
enum class RecvxControl : unsigned {
    Aim, Fire, Reload, Interact, Run, Swap, FireMode, Scope, ZoomIn, ZoomOut, Target, Light,
    Inventory, Map, Options, Skip, Forward, Back, Left, Right, MoveUp, MoveDown, MoveLeft, MoveRight, AimUp, AimDown, QuickTurn,
    LookUp, LookDown, LookLeft, LookRight,
    Confirm, Cancel, MenuUp, MenuDown, MenuLeft, MenuRight, Prev, Next,
    InspectIn, InspectOut, BoxPrev, BoxNext, MapIn, MapOut, MapChange, DoorSkip, TitleStart, DemoExit, Count
};
constexpr unsigned recvx_control_count=unsigned(RecvxControl::Count);
constexpr unsigned recvx_wheel_up=256,recvx_wheel_down=257;
using RecvxSlots=std::array<unsigned,3>;
using RecvxLayout=std::array<RecvxSlots,recvx_control_count>;
struct RecvxControlInfo {
    const char *name;
    const wchar_t *en,*cn,*tw,*jp;
    const char *defaults[4];
};
extern const RecvxControlInfo recvx_controls[recvx_control_count];
extern const char *const recvx_profiles[4];
struct RecvxKeyboardConfig;
inline unsigned recvx_control_button(unsigned code) {
    return code==139u?7u:code==141u?8u:code;
}
bool recvx_japanese_buttons(const std::string &region);
bool recvx_pad_region(RecvxKeyboardConfig &,const std::string &region);
bool recvx_resolve_pad_menu(RecvxLayout &rows,const std::array<bool,recvx_control_count> &custom);
RecvxSlots recvx_default_slots(const RecvxKeyboardConfig &,unsigned profile,unsigned action,bool japanese);
std::string recvx_control_key(unsigned profile,unsigned action);
std::string recvx_control_name(bool pad,unsigned code);
std::string recvx_control_text(bool pad,const RecvxSlots &slots);
std::string recvx_control_value(const RecvxKeyboardConfig &,const std::string &key);
bool recvx_control_parse(const RecvxKeyboardConfig &,bool pad,const std::string &,RecvxSlots &);
bool recvx_control_parse_row(const RecvxKeyboardConfig &,unsigned profile,unsigned action,
    const std::string &,RecvxSlots &);
bool recvx_bind(RecvxKeyboardConfig &,const std::wstring &assignment);
