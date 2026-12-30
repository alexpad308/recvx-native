#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Selected XInput, Windows Gamepad or HID actuator: 1 accepted, 0 ignored/absent, -1 device error.
 * Windows Gamepad and HID writes and final zero are performed by the device worker. */
void recvx_pc_vibration_sync(void);
int recvx_pc_vibration_ready(void);
int recvx_pc_vibration_output(uint16_t large_motor);
#ifdef __cplusplus
}
#endif
