#include "platform/pc/modern/input/input.h"
#include "versions/ps2/input/pad.h"
#include <cstring>

namespace
{
uint8_t axis(SHORT value)
{
    // [-32768,32767] -> [0,255], no dead zone before original thresholds.
    return static_cast<uint8_t>((static_cast<int>(value) + 32768) / 256);
}
} // namespace

void recvx_xinput_packet(const XINPUT_GAMEPAD &pad, uint8_t (&packet)[32])
{
    struct Mapping
    {
        WORD xinput, ps2;
    };
    // Pad_set reads bytes 2/3 as big endian, unlike the SDK wire bit notation.
    static const Mapping map[] = {{XINPUT_GAMEPAD_BACK, 0x0100},
                                  {XINPUT_GAMEPAD_LEFT_THUMB, 0x0200},
                                  {XINPUT_GAMEPAD_RIGHT_THUMB, 0x0400},
                                  {XINPUT_GAMEPAD_START, 0x0800},
                                  {XINPUT_GAMEPAD_DPAD_UP, 0x1000},
                                  {XINPUT_GAMEPAD_DPAD_RIGHT, 0x2000},
                                  {XINPUT_GAMEPAD_DPAD_DOWN, 0x4000},
                                  {XINPUT_GAMEPAD_DPAD_LEFT, 0x8000},
                                  {XINPUT_GAMEPAD_LEFT_SHOULDER, 0x0004},
                                  {XINPUT_GAMEPAD_RIGHT_SHOULDER, 0x0008},
                                  {XINPUT_GAMEPAD_Y, 0x0010},
                                  {XINPUT_GAMEPAD_B, 0x0020},
                                  {XINPUT_GAMEPAD_A, 0x0040},
                                  {XINPUT_GAMEPAD_X, 0x0080}};
    unsigned int buttons = 0;
    for (const auto &item : map)
        if (pad.wButtons & item.xinput)
            buttons |= item.ps2;
    // Native policy: the standard XInput digital trigger threshold. Pressure
    // values remain full range and are independent of this digital decision.
    if (pad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD)
        buttons |= 1;
    if (pad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD)
        buttons |= 2;
    memset(packet, 0, sizeof(packet));
    packet[1] = 0x79;
    packet[2] = static_cast<uint8_t>(~(buttons >> 8));
    packet[3] = static_cast<uint8_t>(~buttons);
    packet[4] = axis(pad.sThumbRX);
    packet[5] = static_cast<uint8_t>(255 - axis(pad.sThumbRY));
    packet[6] = axis(pad.sThumbLX);
    packet[7] = static_cast<uint8_t>(255 - axis(pad.sThumbLY));
    const unsigned int pressure[] = {0x2000, 0x8000, 0x1000, 0x4000, 0x10, 0x20,
                                     0x40,   0x80,   4,      1,      8,    2};
    for (unsigned int i = 0; i < 12; ++i)
        packet[8 + i] = buttons & pressure[i] ? 255 : 0;
    packet[17] = pad.bLeftTrigger;
    packet[19] = pad.bRightTrigger;
}

bool recvx_xinput_sample(bool focused, uint8_t (&packet)[32], int &connected)
{
    XINPUT_STATE state = {};
    connected = 0;
    memset(packet, 0, sizeof(packet));
    if (!focused)
        return true;
    const DWORD result = XInputGetState(0, &state);
    if (result == ERROR_DEVICE_NOT_CONNECTED)
        return true;
    if (result != ERROR_SUCCESS)
        return false;
    recvx_xinput_packet(state.Gamepad, packet);
    connected = 1;
    return true;
}

bool recvx_xinput_tick(bool focused)
{
    uint8_t packet[32];
    int connected;
    return recvx_xinput_sample(focused, packet, connected) &&
           recvx_pad_tick(packet, connected) != 0;
}
