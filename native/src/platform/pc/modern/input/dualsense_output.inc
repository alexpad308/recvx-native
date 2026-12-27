// Worker-owned output only. Report layout cross-checked against the USB
// and Bluetooth DualSense output definitions in Linux hid-playstation.c.
// Each digit is a tenth of trigger travel. 0 releases the zone. Keep
// sustained pressure light, with a short wall near the stock 30% threshold.
struct TriggerCurves {
    const char *aim;
    const char *fire;
};
// fv_WeaponSet: item 131 shares slot 3 with item 5, with gm_flg bit 28 set.
static constexpr TriggerCurves enhanced_glock={"0110000000","0021000000"};
static constexpr TriggerCurves weapon_curves[]={
    {nullptr,nullptr}, {nullptr,nullptr}, // Empty, lighter
    {"0011000000","0011100000"}, // 2 knife
    {"0011100000","0121000000"}, // 3 Glock 17
    {"0111000000","0012100000"}, // 4 handgun
    {"0011110000","0111000000"}, // 5 burst
    {"0121100000","0123100000"}, // 6 Magnum
    {"0111110000","0012200000"}, // 7 Gold Lugers
    {"0111100000","0112100000"}, // 8 submachine guns
    {"0012110000","0112000000"}, // 9 M-100P
    {"0011211000","0112210000"}, // 10 bowgun
    {"0122110000","0123210000"}, // 11 shotgun
    {"0112111000","0121100000"}, // 12 assault rifle
    {"0112211000","0012310000"}, // 13 sniper rifle
    {"0122111000","0122210000"}, // 14 launcher
    {"0112221000","0122110000"}, // 15
    {"0122210000","0112310000"}, // 16
    {"0012221000","0012321000"}, // 17
    {"0112222110","0112332100"}, // 18 linear launcher
    {"0111211000","0012211000"}, // 19 alternate bowgun
    {"0122221100","0123321000"}, // 20 rocket launcher
    {"0112110000","0111100000"}, // 21 automatic variant
    {"0011111000","0011210000"}, // 22 alternate slot
};
struct TriggerPair {
    const char *left=nullptr,*right=nullptr;
    bool active() const {return left || right;}
    bool same(TriggerPair other) const {return left==other.left && right==other.right;}
    static void encode(uint8_t *dst,const char *curve) {
        // DualSense Feedback (0x21): active mask, then ten 3-bit levels.
        // Explicit Off retires the last effect even when rumble is unchanged.
        dst[0]=curve?0x21:0x05;
        if(!curve)return;
        uint32_t levels=0;
        for(unsigned n=0;n<10;++n) {
            if(curve[n]=='0')continue;
            dst[1+n/8]|=static_cast<uint8_t>(1u<<(n%8));
            levels|=static_cast<uint32_t>(curve[n]-'1')<<(3*n);
        }
        for(unsigned n=0;n<4;++n)dst[3+n]=static_cast<uint8_t>(levels>>(8*n));
    }
};
struct DualSenseOutput {
    HANDLE file=INVALID_HANDLE_VALUE;
    DWORD length=0;
    unsigned sequence=0;
    uint8_t level=0;
    TriggerPair applied{};

    bool available() const {return file!=INVALID_HANDLE_VALUE;}
    void open(IDirectInputDevice8W *device) {
        DIPROPGUIDANDPATH path{};
        path.diph.dwSize=sizeof(path);
        path.diph.dwHeaderSize=sizeof(path.diph);
        path.diph.dwHow=DIPH_DEVICE;
        if(FAILED(device->GetProperty(DIPROP_GUIDANDPATH,&path.diph)))return;
        HANDLE candidate=CreateFileW(path.wszPath,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
            nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(candidate==INVALID_HANDLE_VALUE)return;
        PHIDP_PREPARSED_DATA data=nullptr;
        HIDP_CAPS caps{};
        if(HidD_GetPreparsedData(candidate,&data)) {
            if(HidP_GetCaps(data,&caps)!=HIDP_STATUS_SUCCESS)caps.OutputReportByteLength=0;
            HidD_FreePreparsedData(data);
        }
        length=caps.OutputReportByteLength;
        if(length!=48 && length!=63 && length!=78) {CloseHandle(candidate);return;}
        file=candidate;sequence=0;level=0;
    }
    bool send(uint8_t power,TriggerPair triggers) {
        uint8_t report[78]={};
        const bool wireless=length==78;
        report[0]=wireless?0x31:0x02;
        auto *payload=report+(wireless?3:1);
        payload[0]=0x03; // legacy rumble, select rumble instead of audio haptics
        payload[3]=power;
        if(triggers.active() || applied.active()) {
            payload[0]|=0x0c;
            TriggerPair::encode(payload+10,triggers.right);
            TriggerPair::encode(payload+21,triggers.left);
        }
        if(wireless) {
            report[1]=static_cast<uint8_t>((sequence++ & 15u)<<4);
            report[2]=0x10;
            uint32_t crc=0xffffffffu;
            const auto update=[&](uint8_t byte) {
                crc^=byte;
                for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
            };
            update(0xa2);
            for(unsigned n=0;n<74;++n)update(report[n]);
            crc=~crc;
            std::memcpy(report+74,&crc,sizeof(crc));
        }
        OVERLAPPED pending{};
        pending.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!pending.hEvent)return false;
        DWORD bytes=0;
        BOOL ok=WriteFile(file,report,length,&bytes,&pending);
        if(!ok && GetLastError()==ERROR_IO_PENDING) {
            if(WaitForSingleObject(pending.hEvent,40)!=WAIT_OBJECT_0)CancelIoEx(file,&pending);
            ok=GetOverlappedResult(file,&pending,&bytes,TRUE);
        }
        CloseHandle(pending.hEvent);
        return ok && bytes==length;
    }
    void close() {
        if(!available())return;
        if(level || applied.active())send(0,{});
        applied={};
        CloseHandle(file);file=INVALID_HANDLE_VALUE;level=0;
    }
    void apply(uint8_t power,TriggerPair triggers) {
        if(!available() || (power==level && applied.same(triggers)))return;
        if(send(power,triggers)) {level=power;applied=triggers;}
        else {
            fputs("DualSense output unavailable until reconnect\n",stderr);
            if(power)level=power;
            if(triggers.active())applied=triggers;
            close();
        }
    }
};
