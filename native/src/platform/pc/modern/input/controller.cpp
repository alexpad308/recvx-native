#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include "platform/pc/modern/input/input.h"
#include "platform/pc/modern/input/vibration.h"
#include "host/disc/hash.h"
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.gaming.input.h>
#include <dinput.h>
extern "C" {
#include <hidsdi.h>
}
#pragma comment(lib,"hid.lib")
#include "platform/pc/modern/app/ui_text.h"
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>
#include <vector>
#pragma comment(lib, "cfgmgr32.lib")
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <utility>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

namespace {
const char *actions[]={"l2","r2","l1","r1","triangle","circle","cross","square",
    "select","l3","r3","start","up","right","down","left"};
const char *axis_names[]={"x","y","z","rx","ry","rz","slider0","slider1"};
RecvxInputDevice active=RecvxInputDevice::Keyboard;
unsigned revision=0, keyboard_previous=0;
unsigned vibration_port=4, actuator_revision=0;
uintptr_t worker_actuator=0;
bool adaptive_actuator=false;
struct PadDisplay {
    RecvxInputDevice family=RecvxInputDevice::XInput;
    unsigned backend=0,index=0;
    bool connected=false;
    std::string selection;
    ULONGLONG missing_since=0;
    void update(const RecvxControllerConfig &config,bool focused,bool present,RecvxInputDevice device) {
        if(!config.enabled || backend!=config.backend || index!=config.device_index || selection!=config.device)
            connected=false;
        selection=config.device;
        backend=config.backend;index=config.device_index;
        if(!focused || !config.enabled) {missing_since=0;return;}
        // Start the grace period at the first missing observation, not at
        // the last good tick (which may precede a long pause or load).
        const bool fallback=connected && device==RecvxInputDevice::XInput &&
            (family==RecvxInputDevice::DualSense || family==RecvxInputDevice::DualShock4);
        if(connected && (!present || fallback)) {
            const auto now=GetTickCount64();
            if(!missing_since)missing_since=now;
            if(now-missing_since<2100)return;
        }
        missing_since=0;
        connected=present;
        if(present)family=device;
    }
} pad_display;
std::wstring active_name, keyboard_name;
uintptr_t active_source=0;
HANDLE keyboard_source=nullptr;
bool keyboard_source_known=false;

std::wstring keyboard_display_name(HANDLE device) {
    UINT length=0;
    if(!device || GetRawInputDeviceInfoW(device,RIDI_DEVICENAME,nullptr,&length)!=0 || !length)return {};
    std::vector<wchar_t> path(size_t(length)+1,0);
    if(GetRawInputDeviceInfoW(device,RIDI_DEVICENAME,path.data(),&length)==UINT(-1))return {};
    wchar_t instance[512]={};
    ULONG bytes=sizeof(instance);DEVPROPTYPE type=0;
    if(CM_Get_Device_Interface_PropertyW(path.data(),&DEVPKEY_Device_InstanceId,&type,
        reinterpret_cast<PBYTE>(instance),&bytes,0)!=CR_SUCCESS || type!=DEVPROP_TYPE_STRING)return {};
    instance[511]=0;
    DEVINST node=0;
    if(CM_Locate_DevNodeW(&node,instance,CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS)return {};
    // Prefer a hardware bus name over generic HID keyboard class descriptions.
    const DEVPROPKEY *keys[]={&DEVPKEY_Device_FriendlyName,&DEVPKEY_Device_BusReportedDeviceDesc,
        &DEVPKEY_Device_DeviceDesc};
    std::wstring description;
    for(unsigned depth=0;depth<3;++depth) {
        for(unsigned key=0;key<3;++key) {
            wchar_t name[512]={};bytes=sizeof(name);
            if(CM_Get_DevNode_PropertyW(node,keys[key],&type,reinterpret_cast<PBYTE>(name),&bytes,0)==CR_SUCCESS &&
                type==DEVPROP_TYPE_STRING && name[0]) {
                name[511]=0;
                if(key<2)return name;
                if(description.empty())description=name;
            }
        }
        DEVINST parent=0;
        if(CM_Get_Parent(&parent,node,0)!=CR_SUCCESS)break;
        node=parent;
    }
    return description;
}
void activity(RecvxInputDevice device,const std::wstring &name,uintptr_t source) {
    if(!revision || active!=device || active_source!=source) {
        active=device;active_name=name;active_source=source;++revision;
        recvx_pc_vibration_sync();
        fprintf(stderr,"Native input device: device=%u revision=%u owner=host shared_ps2_pad=true\n",
            unsigned(device),revision);
    }
}
int axis_index(const std::string &value) {
    for(unsigned i=0;i<8;++i)if(value==axis_names[i])return int(i);
    return -1;
}
bool number(const std::string &value,unsigned maximum,unsigned &out) {
    if(value.empty() || value.find_first_not_of("0123456789")!=std::string::npos)return false;
    if(value.size()>3)return false;
    const unsigned n=unsigned(std::strtoul(value.c_str(),nullptr,10));
    if(n>maximum)return false;
    out=n;return true;
}
bool binding_valid(const std::string &value) {
    if(value=="none" || value=="pov_up" || value=="pov_right" ||
       value=="pov_down" || value=="pov_left")return true;
    unsigned n=0;
    if(value.compare(0,6,"button")==0)return number(value.substr(6),128,n) && n;
    return value.size()>1 && (value.back()=='+' || value.back()=='-') &&
        axis_index(value.substr(0,value.size()-1))>=0;
}
#include "dualsense_output.inc"
#include "controller_devices.inc"
bool automatic_slots(const RecvxControllerConfig &config) {
    return config.device=="default" && config.backend==0 && config.device_index==0;
}
struct Controller {
    DualSenseOutput rumble;
    IDirectInput8W *api=nullptr;
    IDirectInputDevice8W *device=nullptr;
    ULONGLONG next_scan=0;
    bool sony=false, axis_range_ok=true;
    unsigned axis_mask=0,trigger_buttons=0;
    bool has_pov=false;
    RecvxInputDevice family=RecvxInputDevice::DirectInput;
    unsigned wanted=0, ordinal=0;
    std::string selection;
    GUID instance_id{};
    bool sony_only=false;
    std::wstring display_name;
    uintptr_t generation=0;
    ~Controller(){close();if(api)api->Release();}
    void close(){rumble.close();if(device){device->Unacquire();device->Release();device=nullptr;}}
    static BOOL CALLBACK configure_axis(const DIDEVICEOBJECTINSTANCEW *object,void *context) {
        auto &self=*static_cast<Controller *>(context);
        DIPROPRANGE range{};
        range.diph.dwSize=sizeof(range);range.diph.dwHeaderSize=sizeof(range.diph);
        range.diph.dwHow=DIPH_BYID;range.diph.dwObj=object->dwType;
        range.lMin=0;range.lMax=65535;
        if(FAILED(self.device->SetProperty(DIPROP_RANGE,&range.diph)))self.axis_range_ok=false;
        return DIENUM_CONTINUE;
    }
    static BOOL CALLBACK enumerate(const DIDEVICEINSTANCEW *instance,void *context) {
        auto &self=*static_cast<Controller *>(context);
        const unsigned vendor=LOWORD(instance->guidProduct.Data1);
        const unsigned product=HIWORD(instance->guidProduct.Data1);
        if(self.sony_only && vendor!=0x054cu)return DIENUM_CONTINUE;
        if(!self.selection.empty()) {
            if(direct_key(instance->guidInstance)!=self.selection)return DIENUM_CONTINUE;
        } else if(self.ordinal++!=self.wanted)return DIENUM_CONTINUE;
        IDirectInputDevice8W *candidate=nullptr;
        if(FAILED(self.api->CreateDevice(instance->guidInstance,&candidate,nullptr)))return DIENUM_CONTINUE;
        if(FAILED(candidate->SetDataFormat(&c_dfDIJoystick2)) ||
           FAILED(candidate->SetCooperativeLevel(GetForegroundWindow(),DISCL_BACKGROUND|DISCL_NONEXCLUSIVE))) {
            candidate->Release();return DIENUM_CONTINUE;
        }
        self.device=candidate;self.sony=vendor==0x054cu;
        self.family=RecvxInputDevice::DirectInput;
        if(self.sony && (product==0x0ce6u || product==0x0df2u))self.family=RecvxInputDevice::DualSense;
        if(self.sony && (product==0x05c4u || product==0x09ccu || product==0x0ba0u))
            self.family=RecvxInputDevice::DualShock4;
        self.axis_range_ok=true;
        if(FAILED(candidate->EnumObjects(configure_axis,&self,DIDFT_AXIS)) || !self.axis_range_ok) {
            self.close();return DIENUM_CONTINUE;
        }
        // Missing axes read as zero, which would otherwise look like full deflection.
        const DWORD offsets[]={DWORD(DIJOFS_X),DWORD(DIJOFS_Y),DWORD(DIJOFS_Z),DWORD(DIJOFS_RX),
                               DWORD(DIJOFS_RY),DWORD(DIJOFS_RZ),DWORD(DIJOFS_SLIDER(0)),DWORD(DIJOFS_SLIDER(1))};
        DIDEVICEOBJECTINSTANCEW info{};
        info.dwSize=sizeof(info);
        self.axis_mask=0;
        for(unsigned i=0;i<8;++i)
            if(SUCCEEDED(candidate->GetObjectInfo(&info,offsets[i],DIPH_BYOFFSET)))self.axis_mask|=1u<<i;
        self.has_pov=SUCCEEDED(candidate->GetObjectInfo(&info,DWORD(DIJOFS_POV(0)),DIPH_BYOFFSET));
        // 按设备重新确认 L2/R2 的独立按键。缺少按键的驱动仍可只用模拟轴。
        self.trigger_buttons=0;
        if(self.family==RecvxInputDevice::DualSense || self.family==RecvxInputDevice::DualShock4) {
            for(unsigned i=6;i<=7;++i)
                if(SUCCEEDED(candidate->GetObjectInfo(&info,DWORD(DIJOFS_BUTTON(i)),DIPH_BYOFFSET)))
                    self.trigger_buttons|=1u<<i;
        }
        candidate->Acquire();
        if(self.family==RecvxInputDevice::DualSense)self.rumble.open(candidate);
        self.display_name=instance->tszProductName;
        self.instance_id=instance->guidInstance;
        ++self.generation;
#ifndef RECVX_DISTRIBUTION
        char name[1024]={};
        WideCharToMultiByte(CP_UTF8,0,instance->tszProductName,-1,name,int(sizeof(name)),nullptr,nullptr);
        fprintf(stderr,"Native DirectInput connected: name=%s vendor=0x%04x product=0x%04x index=%u profile=%s\n",
            name,vendor,product,self.wanted,self.sony?"PlayStation":"generic");
#endif
        return DIENUM_STOP;
    }
    bool read(const RecvxControllerConfig &config,bool xinput,DIJOYSTATE2 &state) {
        const auto now=GetTickCount64();
        // A generic fallback opened before hot-plug must yield to XInput.
        if(device && !sony && xinput && automatic_slots(config)) {
            close();next_scan=0;
        }
        if(!device && now>=next_scan) {
            const bool pinned=config.device!="default";
            next_scan=now+(pinned?750:2000);
            if(!api && FAILED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,
                IID_IDirectInput8W,reinterpret_cast<void **>(&api),nullptr)))return false;
            selection=pinned?config.device:std::string{};
            wanted=config.device_index;ordinal=0;sony_only=!pinned && config.backend==0;
            api->EnumDevices(DI8DEVCLASS_GAMECTRL,enumerate,this,DIEDFL_ATTACHEDONLY);
            if(!device && !pinned && config.backend==0 && !xinput) {
                ordinal=0;sony_only=false;
                api->EnumDevices(DI8DEVCLASS_GAMECTRL,enumerate,this,DIEDFL_ATTACHEDONLY);
            }
        }
        if(!device)return false;
        if(now>=next_scan) {
            next_scan=now+1000;
            if(api->GetDeviceStatus(instance_id)==DI_NOTATTACHED) {
                close();next_scan=0;return false;
            }
        }
        HRESULT result=device->Poll();
        if(FAILED(result)) {device->Acquire();result=device->Poll();}
        if(FAILED(result) || FAILED(device->GetDeviceState(sizeof(state),&state))) {
            close();next_scan=now+500;
            fputs("Native DirectInput disconnected or unavailable; input released\n",stderr);
            return false;
        }
        return true;
    }
};
// Main-thread activity history owns no driver handles or device calls.
struct ControllerActivity {
    std::wstring display_name;
    bool previous_valid=false,zoom_left=false,zoom_right=false;
    bool seen=false,online=false;
    bool held[128]{},held_pov=false;
    uintptr_t generation=0,previous_source=0;
    RecvxInputDevice device=RecvxInputDevice::XInput;
    uint8_t previous[32]={};
    RecvxInputDevice previous_device=RecvxInputDevice::Keyboard;
    ControllerActivity(){previous[2]=previous[3]=255;}
} controller;
// Device APIs can enumerate USB/HID drivers for hundreds of milliseconds.
// Keep every API/device handle on one worker; Game consumes only copied state.
struct ControllerPoller {
    struct Sample {
        DIJOYSTATE2 direct_state{};
        XINPUT_GAMEPAD gamepad{};
        unsigned axis_mask=0,trigger_buttons=0;
        bool direct=false, windows=false, sony=false, actuator=false;
        RecvxInputDevice family=RecvxInputDevice::DirectInput;
        uintptr_t source=0;
        std::wstring name;
        ULONGLONG time=0;
    };
    std::mutex mutex;
    std::condition_variable wake;
    std::thread worker;
    bool stop=false, enabled=false, xinput_available=false;
    unsigned backend=0,index=0;
    std::string selection;
    uint64_t epoch=0;
    Sample published;
    uintptr_t output_source=0,trigger_source=0;
    TriggerPair triggers{};
    ULONGLONG refreshed=0;
    void resistance(uintptr_t source,TriggerPair pair) {
        std::lock_guard<std::mutex> lock(mutex);
        if(!published.actuator || published.source!=source)pair={};
        trigger_source=source;
        triggers=pair;
        refreshed=GetTickCount64();
    }
    uint8_t power=0;
    bool output(uintptr_t source,uint8_t value) {
        std::lock_guard<std::mutex> lock(mutex);
        if(value && (!published.actuator || published.source!=source))return false;
        if(!source)triggers={};
        output_source=source;power=value;
        return true;
    }
    ~ControllerPoller() {
        {std::lock_guard<std::mutex> lock(mutex);stop=true;}
        wake.notify_one();if(worker.joinable())worker.join();
    }
    void run() {
        WindowsPad windows;
        Controller owned;
        uint64_t owner_epoch=UINT64_MAX;
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop) {
            wake.wait(lock,[&]{return stop || enabled || owner_epoch!=epoch;});
            if(stop)break;
            const uint64_t request_epoch=epoch;
            const bool poll=enabled;
            const auto motor_source=output_source;
            const auto motor=power;
            // Do not leave a static load if the game stops producing frames.
            const auto target=trigger_source;
            const auto effect=GetTickCount64()-refreshed<500 ? triggers : TriggerPair{};
            const bool xinput=xinput_available;
            RecvxControllerConfig config;
            config.backend=backend;config.device_index=index;config.device=selection;
            lock.unlock();
            if(owner_epoch!=request_epoch) {
                windows.close();owned.close();owned.next_scan=0;owner_epoch=request_epoch;
            }
            Sample next;
            if(poll) {
                const auto begin=std::chrono::steady_clock::now();
                if(config.device.front()=='w') {
                    next.windows=windows.read(config.device,next.gamepad,owned.generation);
                    windows.motor(next.windows && motor_source==owned.generation?motor:uint8_t(0));
                    next.actuator=next.windows && windows.motor_ok;
                    next.name=windows.name;
                } else {
                    next.direct=owned.read(config,xinput,next.direct_state);
                    owned.rumble.apply(next.direct && motor_source==owned.generation?motor:uint8_t(0),
                        next.direct && target==owned.generation?effect:TriggerPair{});
                    next.actuator=next.direct && owned.rumble.available();
                    next.axis_mask=owned.axis_mask;
                    next.sony=owned.sony;
                    next.trigger_buttons=owned.trigger_buttons;
                    if(!owned.has_pov)next.direct_state.rgdwPOV[0]=0xffffffffu;
                    next.family=owned.family;
                    next.name=owned.display_name;
                }
                const double elapsed=std::chrono::duration<double,std::milli>(
                    std::chrono::steady_clock::now()-begin).count();
                if(elapsed>=50)
                    fprintf(stderr,"Native controller slow poll: wall_ms=%.3f epoch=%llu tid=%lu "
                        "connected=%u owner=background Game-wait=false\n",elapsed,
                        static_cast<unsigned long long>(request_epoch),GetCurrentThreadId(),next.direct || next.windows?1u:0u);
                next.source=owned.generation;next.time=GetTickCount64();
            }
            lock.lock();
            // A scan finishing after focus/config/disable changes cannot
            // publish held buttons or a device from the previous request.
            if(epoch==request_epoch) {
                if(next.direct && !next.sony && automatic_slots(config) && xinput_available)
                    next=Sample{};
                published=std::move(next);
            }
            wake.wait_for(lock,std::chrono::milliseconds(4),
                [&]{return stop || epoch!=request_epoch;});
        }
        lock.unlock(); // owned device and API are destroyed on this thread.
    }
    bool read(const RecvxControllerConfig &config,bool focused,bool xinput,Sample &out) {
        std::lock_guard<std::mutex> lock(mutex);
        const bool wanted=focused && config.enabled && (config.device!="default" || config.backend!=1);
        if(xinput && automatic_slots(config) && published.direct && !published.sony)published=Sample{};
        xinput_available=xinput;
        if(enabled!=wanted || backend!=config.backend || index!=config.device_index || selection!=config.device) {
            selection=config.device;
            enabled=wanted;backend=config.backend;index=config.device_index;
            ++epoch;power=0;output_source=0;trigger_source=0;triggers={};published=Sample{};wake.notify_one();
        }
        if(wanted && !worker.joinable()) {
            try {worker=std::thread([this]{run();});}
            catch(const std::system_error &) {return false;}
        }
        out=published;
        // Never retain held input when a driver stops answering. Reconnect
        // continues on the worker; there is no Game-side wait or fallback scan.
        if(!wanted || !out.time || GetTickCount64()-out.time>100)out=Sample{};
        return true;
    }
};
ControllerPoller controller_poller;

// Remember only the selected port, never its buttons. Keep a working pad
// through hot-plug of another device. Only auto/0 may try a different slot.
struct XInputRoute {
    unsigned port=0,queried=0;
    ULONGLONG retry=0;
    DWORD read(const RecvxControllerConfig &config,bool focused,XINPUT_STATE &state) {
        if(!focused && config.enabled && automatic_slots(config)) {
            retry=0;return ERROR_DEVICE_NOT_CONNECTED;
        }
        if(!focused || !config.enabled || !automatic_slots(config)) {
            port=0;retry=0;
            if(!focused || !config.enabled || config.device!="default" || config.backend==2 || config.device_index>=4)
                return ERROR_DEVICE_NOT_CONNECTED;
            queried=config.device_index;
            return XInputGetState(queried,&state);
        }
        const unsigned first=port;
        queried=first;
        DWORD result=XInputGetState(first,&state);
        if(result!=ERROR_DEVICE_NOT_CONNECTED) {
            retry=0;
            return result;
        }
        const auto now=GetTickCount64();
        if(now<retry)return result;
        port=0;
        for(unsigned i=0;i<4;++i) {
            if(i==first)continue;
            queried=i;
            XINPUT_STATE candidate{};
            result=XInputGetState(i,&candidate);
            if(result==ERROR_SUCCESS) {
                port=i;state=candidate;retry=0;
                return result;
            }
            if(result!=ERROR_DEVICE_NOT_CONNECTED)return result;
        }
        retry=now+1000;
        return ERROR_DEVICE_NOT_CONNECTED;
    }
} xinput_route;

// Local transition diagnostics only. No hardware identifiers or button codes.
struct ControllerTrace {
    unsigned backend=0,index=0;
    int slot=-1;
    DWORD error=0;
    const char *route=nullptr;
    std::string selection;
    uintptr_t generation=0;
    bool button=false,accepted=false;
    void select(const RecvxControllerConfig &config,const char *name,int selected,DWORD result=0,uintptr_t source=0) {
        if(route && !std::strcmp(route,name) && slot==selected && backend==config.backend &&
           index==config.device_index && error==result && selection==config.device && generation==source)return;
        selection=config.device;generation=source;
        route=name;slot=selected;backend=config.backend;index=config.device_index;error=result;
        button=false;accepted=false;
        fprintf(stderr,"Native controller route: backend=%u index=%u pinned=%u selected=%s slot=%d generation=%llu error=%lu\n",
            backend,index,unsigned(selection!="default"),route,slot,static_cast<unsigned long long>(generation),error);
    }
} controller_trace;

LONG raw_axis(const DIJOYSTATE2 &state,unsigned i) {
    const LONG values[]={state.lX,state.lY,state.lZ,state.lRx,state.lRy,state.lRz,state.rglSlider[0],state.rglSlider[1]};
    return values[i];
}
uint8_t stick(const DIJOYSTATE2 &state,const std::string &binding,unsigned deadzone,unsigned axes) {
    if(binding.empty() || binding=="none")return 128;
    const bool invert=binding.front()=='-';
    const int index=axis_index(invert?binding.substr(1):binding);
    if(index<0 || !(axes & (1u<<index)))return 128;
    int delta=int((std::max)(0L,(std::min)(65535L,raw_axis(state,unsigned(index)))))-32768;
    if(invert)delta=-delta;
    if(std::abs(delta)<=int(deadzone*32768u/100u))return 128;
    return uint8_t((std::max)(0,(std::min)(255,(delta+32768)/256)));
}
int axis_pressure(LONG raw,unsigned threshold) {
    return raw>LONG(threshold*65535u/100u) ? int(raw/257) : 0;
}
int binding_pressure(const DIJOYSTATE2 &state,const std::string &binding,
                     const RecvxControllerConfig &config,unsigned axes) {
    if(binding.empty() || binding=="none")return 0;
    if(binding.compare(0,6,"button")==0)
        return (state.rgbButtons[unsigned(std::strtoul(binding.c_str()+6,nullptr,10))-1]&0x80u)?255:0;
    if(binding.compare(0,4,"pov_")==0) {
        const DWORD angle=state.rgdwPOV[0];
        if(angle>=36000u)return 0;
        if(binding=="pov_up")return (angle>=31500u || angle<=4500u)?255:0;
        if(binding=="pov_right")return (angle>=4500u && angle<=13500u)?255:0;
        if(binding=="pov_down")return (angle>=13500u && angle<=22500u)?255:0;
        return (angle>=22500u && angle<=31500u)?255:0;
    }
    const auto name=binding.substr(0,binding.size()-1);
    const int index=axis_index(name);
    if(index<0 || !(axes & (1u<<index)))return 0;
    const LONG value=(std::clamp)(raw_axis(state,unsigned(index)),0L,65535L);
    // An axis also assigned to a stick rests at the centre, not at an end.
    for(const auto &axis:config.axes) {
        if(axis!=name && !(axis.size()==name.size()+1 && axis[0]=='-' && axis.compare(1,name.size(),name)==0))continue;
        const LONG travel=binding.back()=='+'?value-32768:32768-value;
        if(travel<=LONG(config.deadzone*32768u/100u))return 0;
        return axis_pressure((std::min)(65535L,travel*2),config.trigger_threshold);
    }
    return axis_pressure(binding.back()=='+'?value:65535-value,config.trigger_threshold);
}
void observe(const uint8_t (&packet)[32],RecvxInputDevice device,bool connected,uintptr_t source=0) {
    const bool same=controller.previous_valid && device==controller.previous_device && source==controller.previous_source;
    const unsigned buttons=connected ? ((unsigned(uint8_t(~packet[2]))<<8)|uint8_t(~packet[3])):0u;
    const unsigned before=(unsigned(uint8_t(~controller.previous[2]))<<8)|uint8_t(~controller.previous[3]);
    bool moved=false;
    for(unsigned i=4;connected && same && i<8;++i)
        if(packet[i]!=128 && packet[i]!=127) {
            const int now=int(packet[i])-128,prior=int(controller.previous[i])-128;
            // Return travel and small fluctuations in a held stick are not new gestures.
            if(prior==0 || prior==-1 || now*prior<0 || std::abs(now)>std::abs(prior)+8)moved=true;
        }
    // Establish axis rest on connection/focus return instead of treating an
    // offset first sample as motion. Button edges still initialize immediately.
    // Only the filtered packet and accepted edges reach this point.
    if((buttons & ~(same?before:0u)) || moved) {
        if(!controller_trace.accepted) {
            controller_trace.accepted=true;
            fputs("Native controller input: first mapped action\n",stderr);
        }
        activity(device,controller.display_name,source);
    }
    if(connected)std::memcpy(controller.previous,packet,32);
    else {std::memset(controller.previous,0,32);controller.previous[2]=controller.previous[3]=255;}
    controller.previous_device=device;controller.previous_source=source;controller.previous_valid=connected;
}
} // namespace

std::vector<RecvxPadChoice> recvx_controller_devices() {return pad_catalog.snapshot();}

RecvxControllerConfig recvx_controller_defaults() {
    RecvxControllerConfig config;
    const char *bindings[]={"rx+","ry+","button5","button6","button4","button3","button2","button1",
        "button9","button11","button12","button10","pov_up","pov_right","pov_down","pov_left"};
    for(unsigned i=0;i<16;++i)config.bindings[i]=bindings[i];
    return config;
}
bool recvx_controller_setting(RecvxControllerConfig &config,const std::string &name,const std::string &value) {
    if(value.empty())return false;
    if(name=="enabled" || name=="switch_hint") {
        if(value!="true" && value!="false")return false;
        (name=="enabled"?config.enabled:config.switch_hint)=value=="true";return true;
    }
    if(name=="backend") {
        if(value!="auto" && value!="xinput" && value!="directinput")return false;
        config.backend=value=="auto"?0u:value=="xinput"?1u:2u;return true;
    }
    if(name=="device_index")return number(value,15,config.device_index);
    if(name=="device") {
        if(value!="default" && (value.size()!=34 || (value[0]!='w' && value[0]!='d') || value[1]!='-' ||
           value.find_first_not_of("0123456789abcdef",2)!=std::string::npos))return false;
        config.device=value;return true;
    }
    if(name=="deadzone")return number(value,50,config.deadzone);
    if(name=="trigger_threshold")return number(value,99,config.trigger_threshold) && config.trigger_threshold>0;
    const char *axes[]={"left_x","left_y","right_x","right_y"};
    for(unsigned i=0;i<4;++i)if(name==axes[i]) {
        if(value!="none" && axis_index(value.front()=='-'?value.substr(1):value)<0)return false;
        config.axes[i]=value;return true;
    }
    for(unsigned i=0;i<16;++i)if(name==actions[i]) {
        if(!binding_valid(value))return false;
        config.bindings[i]=value;return true;
    }
    return false;
}
unsigned recvx_pad_code(const std::string &name) {
    if(!binding_valid(name) || name=="none")return 0;
    if(name.compare(0,6,"button")==0)return unsigned(std::strtoul(name.c_str()+6,nullptr,10));
    if(name.compare(0,4,"pov_")==0)return recvx_controller_position(name)+115u;
    return 133u+2u*unsigned(axis_index(name.substr(0,name.size()-1)))+unsigned(name.back()=='-');
}
std::string recvx_pad_name(unsigned code) {
    if(!code || code>148)return "none";
    if(code<=128)return "button"+std::to_string(code);
    static const char *const pov[]={"pov_up","pov_right","pov_down","pov_left"};
    if(code<=132)return pov[code-129];
    return std::string(axis_names[(code-133)/2])+(code%2?"+":"-");
}
// One-based diagram/atlas positions. Nonstandard bindings stay named.
unsigned recvx_controller_position(const std::string &name) {
    unsigned n=0;
    if(name.compare(0,6,"button")==0 && number(name.substr(6),128,n))
        return n<=12?n:n==14?13u:0u;
    if(name=="rx+")return 7;
    if(name=="ry+")return 8;
    static const char *const pov[]={"pov_up","pov_right","pov_down","pov_left"};
    for(unsigned i=0;i<4;++i)if(name==pov[i])return i+14;
    return 0;
}
// Same physical numbering as recvx_controller_sample. A DirectInput index
// alone says nothing about the brand or the face legends.
RecvxUiPrompt recvx_controller_prompt(RecvxInputDevice kind,const std::string &name) {
    const bool ds4=kind==RecvxInputDevice::DualShock4;
    const bool sony=kind==RecvxInputDevice::DualSense || ds4,xbox=kind==RecvxInputDevice::XInput;
    const wchar_t *const ps[]={L"□",L"×",L"○",L"△",L"L1",L"R1",L"L2",L"R2",ds4?L"Share":L"Create",L"Options",L"L3",L"R3"};
    const wchar_t *const xb[]={L"X",L"A",L"B",L"Y",L"LB",L"RB",L"LT",L"RT",L"View",L"Menu",L"LS",L"RS"};
    unsigned n=recvx_controller_position(name);
    if(n>=14 && n<=17) {
        static const wchar_t *const arrows[]={L"↑",L"→",L"↓",L"←"};
        return {sony || xbox ? (sony?"P5.":"X.")+std::to_string(n) : std::string(),arrows[n-14]};
    }
    if(n==13 && sony)return {"P5.13",L"Pad"};
    if((sony || xbox) && n && n<=12)
        return {(sony?"P5.":"X.")+std::to_string(n),(sony?ps:xb)[n-1]};
    if(name.compare(0,6,"button")==0 && number(name.substr(6),128,n) && n)
        return {{},L"B"+std::to_wstring(n)};
    if(name=="none" || name.empty())return {};
    const unsigned code=recvx_pad_code(name);
    if((sony || xbox) && ((code>=133 && code<=138) || code==143 || code==144)) {
        const bool horizontal=code<=134 || code==137 || code==138;
        const auto arrow=horizontal?(code%2?L"→":L"←"):(code%2?L"↓":L"↑");
        return {{},std::wstring(code<=136?L"LS":L"RS")+arrow};
    }
    if(name.compare(0,6,"slider")==0)return {{},L"S"+std::wstring(name.begin()+6,name.end())};
    return {{},std::wstring(name.begin(),name.end())};
}

bool recvx_controller_read(const RecvxControllerConfig &config,bool focused,uint8_t (&packet)[32],int &connected,bool fixed_start,int *map_pressure,RecvxPhysicalPad *physical) {
    if(physical)*physical={};
    if(map_pressure)*map_pressure=0;
    connected=0;std::memset(packet,0,32);
    const auto select_actuator=[](unsigned port,uintptr_t worker,bool adaptive=false) {
        if(vibration_port!=port || worker_actuator!=worker) {
            if(worker_actuator)controller_poller.output(0,0);
            ++actuator_revision;
            vibration_port=port;worker_actuator=worker;adaptive_actuator=adaptive;
            recvx_pc_vibration_sync();
        }
    };
    XINPUT_STATE xi{};
    const DWORD result=xinput_route.read(config,focused,xi);
    const bool xc=result==ERROR_SUCCESS;
    const unsigned xinput_port=xinput_route.queried;
    if(!xc && result!=ERROR_DEVICE_NOT_CONNECTED) {
        controller.online=false;
        controller_trace.select(config,"xinput-error",int(xinput_port),result);
        select_actuator(4,0);recvx_pc_vibration_sync();return false;
    }
    ControllerPoller::Sample sample;
    if(!controller_poller.read(config,focused,xc,sample)) {
        controller.online=false;
        controller_trace.select(config,"worker-error",-1);
        select_actuator(4,0);recvx_pc_vibration_sync();return false;
    }
    const bool direct=sample.direct;
    const bool present=direct || sample.windows || xc;
    const auto device=direct?sample.family:RecvxInputDevice::XInput;
    // Keep worker generations distinct from the four XInput slots.
    const uintptr_t source=direct || sample.windows?sample.source+4u:uintptr_t(xinput_port);
    const bool changed=!controller.online || device!=controller.device || source!=controller.generation;
    const bool handoff=present && changed && controller.seen;
    controller.online=present;
    if(present)controller.seen=true;
    if(!present || changed)controller.zoom_left=controller.zoom_right=false;
    if(handoff)controller.previous_valid=false;
    select_actuator(!direct && xc?xinput_port:4u,sample.actuator?sample.source:0,sample.actuator && direct);
    pad_display.update(config,focused,present,device);
    if(!focused || !config.enabled) {
        controller_trace.select(config,config.enabled?"unfocused":"disabled",-1);
        return true;
    }
    controller_trace.select(config,direct?(sample.sony?"sony":"directinput"):sample.windows?"windows":
                            xc?"xinput":config.device!="default"?"waiting":"none",
                            direct?(config.device=="default"?int(config.device_index):-1):xc?int(xinput_port):-1,
                            0,direct || sample.windows?sample.source:0);
    DIJOYSTATE2 state=direct?sample.direct_state:DIJOYSTATE2{};
    controller.display_name=direct || sample.windows?sample.name:std::wstring{};
    controller.generation=source;
    if(present) {
        if(!direct) {
            if(sample.windows)xi.Gamepad=sample.gamepad;
            uint8_t xp[32]={};
            recvx_xinput_packet(xi.Gamepad,xp);
            // Normalize XInput into the same documented binding vocabulary.
            // Virtual buttons use PlayStation physical positions, not a driver index.
            const unsigned buttons=(unsigned(uint8_t(~xp[2]))<<8)|uint8_t(~xp[3]);
            const unsigned masks[]={0x80,0x40,0x20,0x10,4,8,1,2,0x100,0x800,0x200,0x400};
            for(unsigned i=0;i<12;++i)state.rgbButtons[i]=(buttons&masks[i])?0x80:0;
            // Filter the actual 16-bit coordinates before PS2 quantization.
            state.lX=32768L+xi.Gamepad.sThumbLX;state.lY=(std::min)(65535L,32768L-xi.Gamepad.sThumbLY);
            state.lZ=32768L+xi.Gamepad.sThumbRX;state.lRz=(std::min)(65535L,32768L-xi.Gamepad.sThumbRY);
            state.lRx=LONG(xp[17])*257;state.lRy=LONG(xp[19])*257;
            const bool up=(buttons&0x1000)!=0,down=(buttons&0x4000)!=0;
            const bool left=(buttons&0x8000)!=0,right=(buttons&0x2000)!=0;
            state.rgdwPOV[0]=up?(right?4500u:left?31500u:0u):
                down?(right?13500u:left?22500u:18000u):right?9000u:left?27000u:0xffffffffu;
        }
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);connected=1;
        unsigned buttons=0;
        const bool sony=direct && (sample.family==RecvxInputDevice::DualSense ||
            sample.family==RecvxInputDevice::DualShock4);
        unsigned axes=direct?sample.axis_mask:0x3fu;
        const auto physical_pressure=[&](LONG axis,unsigned axis_index_in_state,unsigned index) {
            const bool down=(state.rgbButtons[index]&0x80u)!=0;
            // 通用手柄的 Rx/Ry 可能是摇杆。只有缺轴时才把 Sony 数字键当作全压。
            if((direct && !sony) || !(axes & (1u<<axis_index_in_state)))return down?255:0;
            const int pressure=axis_pressure((std::clamp)(axis,0L,65535L),config.trigger_threshold);
            // 同一份采样中，已松开的扳机不能因轴值残留而持续瞄准或开火。
            if(!sony || !(sample.trigger_buttons&(1u<<index)))return pressure;
#ifndef RECVX_DISTRIBUTION
            // 每次连接每侧只记一次冲突，正常轻压未过阈值不记。
            static uintptr_t reported[2]={};
            auto &last=reported[index-6u];
            if(last!=sample.source && ((!down && pressure) || (down && !axis))) {
                last=sample.source;
                fprintf(stderr,"Native Sony trigger mismatch: source=%llu button=%u down=%u "
                    "axis=%ld threshold=%u filtered=0\n",static_cast<unsigned long long>(sample.source),
                    index+1u,unsigned(down),axis,config.trigger_threshold);
            }
#endif
            return down?pressure:0;
        };
        int lt=physical_pressure(state.lRx,3,6),rt=physical_pressure(state.lRy,4,7);
        if(!direct || sony) {
            // Digital trigger aliases must use the same threshold as analog bindings.
            state.rgbButtons[6]=lt?0x80:0;
            state.rgbButtons[7]=rt?0x80:0;
        }
        const bool pov=state.rgdwPOV[0]<36000u;
        if(!controller_trace.button && (pov || std::any_of(std::begin(state.rgbButtons),
                std::end(state.rgbButtons),[](BYTE v){return (v&0x80u)!=0;}))) {
            controller_trace.button=true;
            fputs("Native controller input: first physical button\n",stderr);
        }
        // A reconnect or immediate handoff must not turn held buttons into
        // fresh menu, fire or skip edges. Release each button independently.
        for(unsigned j=0;j<128;++j) {
            controller.held[j]=(handoff || controller.held[j]) && (state.rgbButtons[j]&0x80u);
            if(controller.held[j])state.rgbButtons[j]=0;
        }
        controller.held_pov=(handoff || controller.held_pov) && pov;
        if(controller.held_pov)state.rgdwPOV[0]=0xffffffffu;
        if(controller.held[6])lt=0;
        if(controller.held[7])rt=0;
        // Also suppress inverse bindings and stick travel on a held trigger.
        // Generic DirectInput devices may use Rx/Ry for a separate stick.
        if(!direct || sony) {
            if(controller.held[6])axes&=~(1u<<3);
            if(controller.held[7])axes&=~(1u<<4);
        }
        if(physical) {
            physical->handoff=handoff;
            for(unsigned j=1;j<=128;++j)
                physical->pressure[j]=(state.rgbButtons[j-1]&0x80u)?255:0;
            physical->pressure[7]=uint8_t(lt);
            physical->pressure[8]=uint8_t(rt);
            for(unsigned j=129;j<=148;++j)
                physical->pressure[j]=uint8_t(binding_pressure(state,recvx_pad_name(j),config,axes));
            for(unsigned j=0;j<8;++j)if(axes&(1u<<j)) {
                const int delta=int(stick(state,axis_names[j],config.deadzone,axes))-128;
                if(delta)physical->travel[2*j+unsigned(delta<0)]=uint8_t(std::abs(delta));
            }
            if(!direct || sony) {
                physical->pressure[140]=physical->pressure[142]=0;
                physical->pressure[139]=uint8_t(lt);
                physical->pressure[141]=uint8_t(rt);
            }
        }
        controller.zoom_left=lt && (map_pressure || controller.zoom_left);
        controller.zoom_right=rt && (map_pressure || controller.zoom_right);
        const auto reserved=[&](const std::string &key) {
            if(key=="button7" || ((!direct || sony) && (key=="rx+" || key=="rx-")))return map_pressure || controller.zoom_left;
            if(key=="button8" || ((!direct || sony) && (key=="ry+" || key=="ry-")))return map_pressure || controller.zoom_right;
            return false;
        };
        if(fixed_start) {
            buttons=(state.rgbButtons[9]&0x80u)?0x800u:0u;
            packet[4]=packet[5]=packet[6]=packet[7]=128;
        } else {
            for(unsigned i=0;i<16;++i) {
                const auto &binding=config.bindings[i];
                if(reserved(binding))continue;
                const int amount=(!direct || sony) && binding=="rx+" ? lt :
                    (!direct || sony) && binding=="ry+" ? rt :
                    binding_pressure(state,binding,config,axes);
                if(amount)buttons|=1u<<i;
                if(i==0 || i==1)packet[17+2*i]=uint8_t(amount);
            }
            packet[6]=stick(state,config.axes[0],config.deadzone,axes);
            packet[7]=stick(state,config.axes[1],config.deadzone,axes);
            packet[4]=stick(state,config.axes[2],config.deadzone,axes);
            packet[5]=stick(state,config.axes[3],config.deadzone,axes);
            const unsigned pressure[]={0x2000,0x8000,0x1000,0x4000,0x10,0x20,0x40,0x80,4,1,8,2};
            for(unsigned i=0;i<12;++i)
                if(i!=9 && i!=11)packet[8+i]=(buttons&pressure[i])?255:0;
            if(map_pressure)*map_pressure=rt-lt;
        }
        packet[2]=uint8_t(~(buttons>>8));packet[3]=uint8_t(~buttons);
    }

    controller.device=device;
    return true;
}
void recvx_controller_observe(const uint8_t (&packet)[32],int connected,int map_pressure) {
    if(map_pressure) {
        uint8_t activity_packet[32];
        std::memcpy(activity_packet,packet,sizeof(packet));
        activity_packet[3]&=uint8_t(map_pressure>0 ? 0xfd : 0xfe);
        observe(activity_packet,controller.device,connected!=0,controller.generation);
    } else observe(packet,controller.device,connected!=0,controller.generation);
    recvx_pc_vibration_sync();
}
bool recvx_controller_sample(const RecvxControllerConfig &config,bool focused,uint8_t (&packet)[32],int &connected,bool fixed_start,int *map_pressure) {
    if(!recvx_controller_read(config,focused,packet,connected,fixed_start,map_pressure))return false;
    recvx_controller_observe(packet,connected,map_pressure?*map_pressure:0);
    return true;
}
bool recvx_input_pad_connected() {return pad_display.connected;}
RecvxInputDevice recvx_input_pad_family(const RecvxControllerConfig &config) {
    // The last active device can outlive an unplug or a keyboard click.
    if(pad_display.connected)return pad_display.family;
    if(config.device!="default")
        return config.device.front()=='d'?RecvxInputDevice::DirectInput:RecvxInputDevice::XInput;
    return config.backend==2 ? RecvxInputDevice::DirectInput : RecvxInputDevice::XInput;
}
void recvx_input_menu_keyboard() {
    activity(RecvxInputDevice::Keyboard,keyboard_name,reinterpret_cast<uintptr_t>(keyboard_source));
}
void recvx_input_keyboard_activity(unsigned actions_now) {
    if(actions_now & ~keyboard_previous)recvx_input_menu_keyboard();
    keyboard_previous=actions_now;
}
RecvxInputDevice recvx_input_device(){return active;}
unsigned recvx_input_revision(){return revision;}
unsigned recvx_input_vibration_port() {
    return vibration_port;
}
unsigned recvx_input_actuator_revision() {return actuator_revision;}
bool recvx_input_worker_motor_ready() {return worker_actuator!=0;}
void recvx_input_release_triggers() {
    if(adaptive_actuator)controller_poller.resistance(0,{});
}
void recvx_input_trigger_weapon(unsigned aim_triggers,unsigned fire_triggers,unsigned weapon,bool enhanced) {
    if(!adaptive_actuator)return;
    TriggerPair pair{};
    if(weapon<sizeof(weapon_curves)/sizeof(weapon_curves[0])) {
        const auto &curve=weapon==3u && enhanced ? enhanced_glock : weapon_curves[weapon];
        if(aim_triggers&1u)pair.left=curve.aim;
        if(aim_triggers&2u)pair.right=curve.aim;
        if(fire_triggers&1u)pair.left=curve.fire;
        if(fire_triggers&2u)pair.right=curve.fire;
    }
    controller_poller.resistance(worker_actuator,pair);
}
bool recvx_input_worker_motor_output(uint16_t level) {
    return worker_actuator && controller_poller.output(worker_actuator,static_cast<uint8_t>(level>>8));
}

void recvx_input_keyboard_source(HANDLE device) {
    if(keyboard_source_known && keyboard_source==device)return;
    keyboard_source=device;keyboard_source_known=true;
    keyboard_name=keyboard_display_name(device);
}
const std::wstring &recvx_input_device_name(){return active_name;}
