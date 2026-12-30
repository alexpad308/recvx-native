// Included by controller.cpp. Discovery never acquires pads, reads buttons
// or submits output. Device handles stay on the thread that created them.
namespace gaming=ABI::Windows::Gaming::Input;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;
using Gamepads=ABI::Windows::Foundation::Collections::IVectorView<gaming::Gamepad *>;
std::string pad_key(const char *prefix,const void *data,size_t bytes) {
    char digest[65]{};
    if(!bytes || !recvx_sha256_bytes(data,bytes,digest))return {};
    return prefix+std::string(digest,32);
}
std::string direct_key(const GUID &id) {
    return pad_key("d-",&id,sizeof(id));
}
struct WindowsDevices {
    Microsoft::WRL::Wrappers::RoInitializeWrapper apartment{RO_INIT_MULTITHREADED};
    ComPtr<gaming::IGamepadStatics> factory;
    ComPtr<gaming::IRawGameControllerStatics> raw_factory;
    HRESULT snapshot(ComPtr<Gamepads> &pads) {
        HRESULT result=apartment;
        if(FAILED(result))return result;
        if(!factory) {
            result=::Windows::Foundation::GetActivationFactory(
                HStringReference(RuntimeClass_Windows_Gaming_Input_Gamepad).Get(),factory.GetAddressOf());
            if(FAILED(result))return result;
        }
        if(!raw_factory) {
            result=::Windows::Foundation::GetActivationFactory(
                HStringReference(RuntimeClass_Windows_Gaming_Input_RawGameController).Get(),raw_factory.GetAddressOf());
            if(FAILED(result))return result;
        }
        return factory->get_Gamepads(pads.GetAddressOf());
    }
    bool describe(const ComPtr<gaming::IGamepad> &pad,RecvxPadChoice &choice) {
        ComPtr<gaming::IGameController> device;
        ComPtr<gaming::IRawGameController> raw;
        ComPtr<gaming::IRawGameController2> info;
        HString id,name;
        if(FAILED(pad.As(&device)) || FAILED(raw_factory->FromGameController(device.Get(),&raw)) ||
           !raw || FAILED(raw.As(&info)) || FAILED(info->get_NonRoamableId(id.GetAddressOf())))return false;
        unsigned length=0;
        const auto data=id.GetRawBuffer(&length);
        choice.key=pad_key("w-",data,length*sizeof(wchar_t));
        if(SUCCEEDED(info->get_DisplayName(name.GetAddressOf())) && name.Length())
            choice.name=name.GetRawBuffer(nullptr);
        return !choice.key.empty();
    }
};
using PadList=std::vector<RecvxPadChoice>;
BOOL CALLBACK list_direct(const DIDEVICEINSTANCEW *instance,void *context) {
    auto &list=*static_cast<PadList *>(context);
    const auto key=direct_key(instance->guidInstance);
    if(!key.empty())list.push_back({key,instance->tszProductName});
    return DIENUM_CONTINUE;
}

// A slow USB enumeration must not age out a live sample on the input worker.
// Refresh only while the settings page is requesting snapshots.
struct PadCatalog {
    std::mutex mutex;
    std::condition_variable wake;
    std::thread worker;
    bool stop=false,requested=false;
    ULONGLONG next=0;
    PadList published;
    ~PadCatalog() {
        {std::lock_guard<std::mutex> lock(mutex);stop=true;}
        wake.notify_one();
        if(worker.joinable())worker.join();
    }
    PadList snapshot() {
        std::lock_guard<std::mutex> lock(mutex);
        if(!worker.joinable()) {
            if(GetTickCount64()<next)return {};
            try {worker=std::thread([this]{run();});}
            catch(const std::system_error &) {
                next=GetTickCount64()+1000;
                fputs("Native controller list: worker unavailable\n",stderr);
                return {};
            }
        }
        if(!requested && GetTickCount64()>=next) {requested=true;wake.notify_one();}
        return published;
    }
    void run() {
        HRESULT last_windows=S_OK,last_direct=S_OK;
        size_t last_count=SIZE_MAX;
        WindowsDevices windows;
        std::unique_lock<std::mutex> lock(mutex);
        for(;;) {
            wake.wait(lock,[&]{return requested || stop;});
            if(stop)return;
            lock.unlock();
            PadList list;
            ComPtr<Gamepads> pads;
            unsigned size=0;
            HRESULT status=windows.snapshot(pads);
            if(SUCCEEDED(status))status=pads?pads->get_Size(&size):E_UNEXPECTED;
            if(SUCCEEDED(status)) {
                for(unsigned i=0;i<size;++i) {
                    ComPtr<gaming::IGamepad> pad;
                    RecvxPadChoice choice;
                    if(SUCCEEDED(pads->GetAt(i,&pad)) && pad && windows.describe(pad,choice))
                        list.push_back(std::move(choice));
                }
            }
            pads.Reset();
            IDirectInput8W *api=nullptr;
            const auto count=list.size();
            HRESULT direct=DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,
                IID_IDirectInput8W,reinterpret_cast<void **>(&api),nullptr);
            if(SUCCEEDED(direct)) {
                direct=api->EnumDevices(DI8DEVCLASS_GAMECTRL,list_direct,&list,DIEDFL_ATTACHEDONLY);
                if(FAILED(direct))list.resize(count);
                api->Release();
            }
            if(last_count!=list.size() || status!=last_windows || direct!=last_direct) {
                fprintf(stderr,"Native controller list: windows=%zu directinput=%zu status=0x%08lx/0x%08lx\n",
                    count,list.size()-count,static_cast<unsigned long>(status),static_cast<unsigned long>(direct));
                last_count=list.size();last_windows=status;last_direct=direct;
            }
            std::sort(list.begin(),list.end(),[](const auto &a,const auto &b) {
                return a.key.front()!=b.key.front()?a.key.front()=='w':a.key<b.key;
            });
            lock.lock();
            published=std::move(list);requested=false;next=GetTickCount64()+750;
        }
    }
} pad_catalog;

// XInput user numbers are not device identities. Only the selected Windows
// Gamepad is read, then converted to the existing XInput binding vocabulary.
struct WindowsPad {
    WindowsDevices devices;
    ComPtr<gaming::IGamepad> pad;
    HRESULT prior_error=S_OK;
    std::wstring name;
    ULONGLONG retry=0,stop_retry=0;
    uint8_t applied=0;
    bool motor_ok=false;
    ~WindowsPad() {close();}
    void close() {
        if(pad && applied && FAILED(pad->put_Vibration({})))
            fputs("Native controller: motor stop unavailable\n",stderr);
        applied=0;motor_ok=false;pad.Reset();retry=stop_retry=0;name.clear();
    }
    void motor(uint8_t power) {
        if(!motor_ok) {
            // Retry only a pending stop on the same live device.
            if(applied && GetTickCount64()>=stop_retry) {
                if(SUCCEEDED(pad->put_Vibration({})))applied=0;
                else stop_retry=GetTickCount64()+250;
            }
            return;
        }
        if(applied==power)return;
        if(SUCCEEDED(pad->put_Vibration({double(power)/255.0,0,0,0})))applied=power;
        else {
            motor_ok=false;
            if(applied && SUCCEEDED(pad->put_Vibration({})))applied=0;
            stop_retry=GetTickCount64()+250;
            fputs("Native controller: Windows motor unavailable until reconnect\n",stderr);
        }
    }
    bool missing(HRESULT error) {
        close();retry=GetTickCount64()+250;
        if(FAILED(error) && error!=prior_error)
            fprintf(stderr,"Native controller: Windows read error=0x%08lx\n",static_cast<unsigned long>(error));
        prior_error=error;
        return false;
    }
    bool read(const std::string &key,XINPUT_GAMEPAD &out,uintptr_t &generation) {
        if(GetTickCount64()<retry)return false;
        ComPtr<Gamepads> pads;
        HRESULT result=devices.snapshot(pads);
        if(FAILED(result) || !pads)return missing(result);
        if(pad) {
            unsigned index=0;boolean found=0;
            result=pads->IndexOf(pad.Get(),&index,&found);
            if(FAILED(result))return missing(result);
            if(!found)close();
        }
        if(!pad) {
            unsigned size=0;
            result=pads->get_Size(&size);
            if(FAILED(result))return missing(result);
            for(unsigned i=0;i<size;++i) {
                ComPtr<gaming::IGamepad> candidate;
                RecvxPadChoice choice;
                if(FAILED(pads->GetAt(i,&candidate)) || !candidate ||
                   !devices.describe(candidate,choice) || choice.key!=key)continue;
                name=std::move(choice.name);
                pad=std::move(candidate);motor_ok=true;++generation;
                break;
            }
            if(!pad)return missing(S_FALSE);
        }
        gaming::GamepadReading state{};
        result=pad->GetCurrentReading(&state);
        if(FAILED(result))return missing(result);
        prior_error=S_OK;
        using namespace ABI::Windows::Gaming::Input;
        struct GamepadMapping {GamepadButtons button;WORD mask;};
        static constexpr GamepadMapping buttons[]={
            {GamepadButtons_A,XINPUT_GAMEPAD_A},{GamepadButtons_B,XINPUT_GAMEPAD_B},
            {GamepadButtons_X,XINPUT_GAMEPAD_X},{GamepadButtons_Y,XINPUT_GAMEPAD_Y},
            {GamepadButtons_Menu,XINPUT_GAMEPAD_START},{GamepadButtons_View,XINPUT_GAMEPAD_BACK},
            {GamepadButtons_LeftShoulder,XINPUT_GAMEPAD_LEFT_SHOULDER},
            {GamepadButtons_RightShoulder,XINPUT_GAMEPAD_RIGHT_SHOULDER},
            {GamepadButtons_LeftThumbstick,XINPUT_GAMEPAD_LEFT_THUMB},
            {GamepadButtons_RightThumbstick,XINPUT_GAMEPAD_RIGHT_THUMB},
            {GamepadButtons_DPadUp,XINPUT_GAMEPAD_DPAD_UP},{GamepadButtons_DPadDown,XINPUT_GAMEPAD_DPAD_DOWN},
            {GamepadButtons_DPadLeft,XINPUT_GAMEPAD_DPAD_LEFT},{GamepadButtons_DPadRight,XINPUT_GAMEPAD_DPAD_RIGHT}
        };
        for(const auto &b:buttons)if(unsigned(state.Buttons)&unsigned(b.button))out.wButtons|=b.mask;
        const auto axis=[](double v) {return SHORT(std::lround(std::clamp(v,-1.0,1.0)*(v<0?32768:32767)));};
        const auto trigger=[](double v) {return BYTE(std::lround(std::clamp(v,0.0,1.0)*255));};
        out.sThumbLX=axis(state.LeftThumbstickX);out.sThumbLY=axis(state.LeftThumbstickY);
        out.sThumbRX=axis(state.RightThumbstickX);out.sThumbRY=axis(state.RightThumbstickY);
        out.bLeftTrigger=trigger(state.LeftTrigger);out.bRightTrigger=trigger(state.RightTrigger);
        return true;
    }
};
