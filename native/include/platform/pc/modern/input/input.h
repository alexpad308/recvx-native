#pragma once
#include <windows.h>
#include <Xinput.h>
#include <stdint.h>
#include <string>
#include <vector>

/* Source PS2 packet encoding, physical button mapping. Pure conversion is
 * separately testable; polling uses XInput user 0 only. */
void recvx_xinput_packet(const XINPUT_GAMEPAD &pad, uint8_t (&packet)[32]);
bool recvx_xinput_tick(bool focused);
bool recvx_xinput_sample(bool focused, uint8_t (&packet)[32], int &connected);

// Host controller profile. Button numbers are DirectInput 1..128; logical
// actions retain PS2 names regardless of game-selected control scheme.
struct RecvxControllerConfig {
    bool enabled = true, switch_hint = true;
    unsigned backend = 0; // 0 auto, 1 xinput, 2 directinput
    unsigned device_index = 0, deadzone = 18, trigger_threshold = 30;
    std::string device="default"; // Follow backend/index unless pinned by local identity.
    std::string bindings[16];
    std::string axes[4] = {"x", "y", "z", "rz"}; // LX, LY, RX, RY
};
enum class RecvxInputDevice { Keyboard, XInput, DualSense, DirectInput, DualShock4 };
struct RecvxPadChoice {
    std::string key;
    std::wstring name;
};
// Request a background refresh and return the last complete device list.
std::vector<RecvxPadChoice> recvx_controller_devices();
RecvxControllerConfig recvx_controller_defaults();
bool recvx_controller_setting(RecvxControllerConfig &, const std::string &, const std::string &);
bool recvx_controller_sample(const RecvxControllerConfig &, bool focused, uint8_t (&packet)[32], int &connected, bool fixed_start=false, int *map_pressure=nullptr);
// Window input has additional release guards. Observe only its accepted packet.
// 1..128 buttons, 129..132 POV, 133..148 signed axes. Sample once per tick.
struct RecvxPhysicalPad {
    uint8_t pressure[149]={};
    // Half-axis travel after the stick dead zone, before the button threshold.
    uint8_t travel[16]={};
    bool handoff=false; // A different connection supplied this sample.
};
unsigned recvx_pad_code(const std::string &name);
std::string recvx_pad_name(unsigned code);
bool recvx_controller_read(const RecvxControllerConfig &, bool focused, uint8_t (&packet)[32], int &connected, bool fixed_start, int *map_pressure, RecvxPhysicalPad *physical=nullptr);
void recvx_controller_observe(const uint8_t (&packet)[32], int connected, int map_pressure);
void recvx_input_keyboard_activity(unsigned actions);
RecvxInputDevice recvx_input_device();
struct RecvxUiPrompt;
unsigned recvx_controller_position(const std::string &binding);
RecvxUiPrompt recvx_controller_prompt(RecvxInputDevice,const std::string &binding);
void recvx_input_menu_keyboard();
bool recvx_input_pad_connected();
RecvxInputDevice recvx_input_pad_family(const RecvxControllerConfig &);
unsigned recvx_input_revision();
// Main-thread actuator route; 0..3 is the selected live XInput pad, 4 is none.
// Worker motors use their own device handles. Focus loss retires both routes.
unsigned recvx_input_vibration_port();
unsigned recvx_input_actuator_revision();
bool recvx_input_worker_motor_ready();
void recvx_input_trigger_weapon(unsigned aim_triggers,unsigned fire_triggers,unsigned weapon,bool enhanced);
void recvx_input_release_triggers();
bool recvx_input_worker_motor_output(uint16_t level);
// Hardware metadata only; mapped action edges still own activity and PS2 input.
void recvx_input_keyboard_source(HANDLE device);
const std::wstring &recvx_input_device_name();
