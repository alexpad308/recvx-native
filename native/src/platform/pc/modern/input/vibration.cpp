#include "platform/pc/modern/input/vibration.h"
#include "platform/pc/modern/input/input.h"

namespace {
unsigned owned_port=4;
// 只保留待停转的端口。该端口下一次成功输出或断开后，旧停转请求即失效。
unsigned pending_stops=0;
ULONGLONG retry_after[4]{};

int device_result(DWORD result)
{
    if (result == ERROR_SUCCESS) return 1;
    return result == ERROR_DEVICE_NOT_CONNECTED ? 0 : -1;
}

int stop_port(unsigned port)
{
    XINPUT_VIBRATION value{};
    const int result=device_result(XInputSetState(port,&value));
    if(result<0) {
        pending_stops|=1u<<port;
        retry_after[port]=GetTickCount64()+100u;
    }
    else pending_stops&=~(1u<<port);
    return result;
}

int stop_motor()
{
    if (owned_port >= 4) return 0;
    const unsigned previous=owned_port;
    owned_port=4;
    return stop_port(previous);
}
} // namespace

void recvx_pc_vibration_sync(void)
{
    if(pending_stops) {
        const auto now=GetTickCount64();
        for(unsigned port=0;port<4;++port)
            if((pending_stops&(1u<<port)) && now>=retry_after[port])stop_port(port);
    }
    if (owned_port != recvx_input_vibration_port()) stop_motor();
}

int recvx_pc_vibration_ready(void)
{
    recvx_pc_vibration_sync();
    const unsigned port=recvx_input_vibration_port();
    if (recvx_input_worker_motor_ready()) return 1;
    if (port >= 4) return 0;
    XINPUT_CAPABILITIES capabilities{};
    return device_result(XInputGetCapabilities(port, 0, &capabilities));
}

int recvx_pc_vibration_output(uint16_t large_motor)
{
    if (recvx_input_worker_motor_ready())return recvx_input_worker_motor_output(large_motor)?1:0;
    if (!large_motor) return stop_motor();
    recvx_pc_vibration_sync();
    const unsigned port=recvx_input_vibration_port();
    if (port >= 4) return 0;
    XINPUT_VIBRATION value{large_motor, 0};
    const int result=device_result(XInputSetState(port, &value));
    // Retain a previous successful owner on unexpected driver errors so exit
    // cleanup can still stop it. A disconnected pad owns no live motor.
    if (result >= 0) {
        owned_port=result ? port:4u;
        pending_stops&=~(1u<<port);
    }
    return result;
}
