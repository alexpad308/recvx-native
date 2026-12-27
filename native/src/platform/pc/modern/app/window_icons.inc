// The executable always starts with the first (VERONICA) resource. Window
// copies are owned here, independently of the class icon and Explorer cache.
struct NativeWindowIcons {
    int current=0;
    HICON large_icon=nullptr,small_icon=nullptr;
    UINT window_dpi=0;
    NativeWindowIcons()=default;
    NativeWindowIcons(const NativeWindowIcons &)=delete;
    NativeWindowIcons &operator=(const NativeWindowIcons &)=delete;
    ~NativeWindowIcons() {
        if(large_icon)DestroyIcon(large_icon);
        if(small_icon)DestroyIcon(small_icon);
    }
    void set(HWND hwnd,int resource,UINT dpi=0) {
        if(!hwnd || (!dpi && current==resource))return;
        if(dpi)window_dpi=dpi;
        if(!window_dpi) {
            using WindowDpi=UINT (WINAPI *)(HWND);
            const auto proc=GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
            WindowDpi query=nullptr;
            static_assert(sizeof(query)==sizeof(proc));
            std::memcpy(&query,&proc,sizeof(query));
            if(query)window_dpi=query(hwnd);
        }
        const auto metric=[this](int index) {
            return window_dpi ? MulDiv(index==SM_CXSMICON?16:32,static_cast<int>(window_dpi),96) :
                GetSystemMetrics(index);
        };
        const auto load=[&](int index) {
            const int size=metric(index);
            return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(resource),
                IMAGE_ICON,size,size,LR_DEFAULTCOLOR));
        };
        HICON next_large=load(SM_CXICON),next_small=load(SM_CXSMICON);
        if(!next_large || !next_small) {
            if(next_large)DestroyIcon(next_large);
            if(next_small)DestroyIcon(next_small);
            return;
        }
        SendMessageW(hwnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(next_large));
        SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(next_small));
        if(large_icon)DestroyIcon(large_icon);
        if(small_icon)DestroyIcon(small_icon);
        large_icon=next_large;small_icon=next_small;current=resource;
    }
#ifdef RECVX_TITLE_STATE
    static int portrait(RecvxPlayerAppearance appearance) {
        switch(appearance) {
        case RECVX_PLAYER_APPEARANCE_CLAIRE:return RECVX_ICON_CLAIRE;
        case RECVX_PLAYER_APPEARANCE_CLAIRE_RACING:return RECVX_ICON_CLAIRE_RACING;
        case RECVX_PLAYER_APPEARANCE_CHRIS:return RECVX_ICON_CHRIS;
        case RECVX_PLAYER_APPEARANCE_STEVE:return RECVX_ICON_STEVE;
        case RECVX_PLAYER_APPEARANCE_WESKER:return RECVX_ICON_WESKER;
        case RECVX_PLAYER_APPEARANCE_RODRIGO:return RECVX_ICON_RODRIGO;
        case RECVX_PLAYER_APPEARANCE_ALFRED:return RECVX_ICON_ALFRED;
        case RECVX_PLAYER_APPEARANCE_ALEXIA_DRESS:return RECVX_ICON_ALEXIA;
        case RECVX_PLAYER_APPEARANCE_ALEXIA_FIRST_FORM:return RECVX_ICON_ALEXIA_FORM;
        default:
            return appearance>=RECVX_PLAYER_APPEARANCE_ZOMBIE_PRISONER &&
                appearance<=RECVX_PLAYER_APPEARANCE_ZOMBIE_SCRIPTED_PRISONER ?
                RECVX_ICON_ZOMBIE : RECVX_ICON_VERONICA;
        }
    }
    void update(HWND hwnd) {
        if(recvx_monitor_battle_card()>=0 || recvx_monitor_ranking_frame(nullptr)) {
            set(hwnd,RECVX_ICON_VERONICA);
        } else if(recvx_monitor_room_ready()) {
            // Keep the last installed portrait across room loading and fades.
            const auto identity=recvx_monitor_live_appearance();
            if(identity!=RECVX_PLAYER_APPEARANCE_ORIGINAL)set(hwnd,portrait(identity));
        }
    }
#endif
};
