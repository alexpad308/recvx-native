// One off-screen DIB for the game and the optional capture window. The window
// thread receives immutable pixels only, never a renderer, timer or game object.
struct SpeedFrame {
    enum { Width=396, Short=158, Tall=574 };
    int height;
    std::vector<uint32_t> pixels;
    explicit SpeedFrame(bool compact):height(compact?Short:Tall),pixels(size_t(Width)*height) {}
};

struct SpeedWindow {
    using Frame=std::shared_ptr<const SpeedFrame>;
    std::mutex guard;
    Frame pending,current;
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    HWND handle=nullptr;
    bool stopping=false;
    std::atomic<bool> closed{false};
    std::thread worker;

    static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        if(msg==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
        auto *self=reinterpret_cast<SpeedWindow *>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(msg==WM_GETMINMAXINFO) {
            reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize={248,370};
            return 0;
        }
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_PAINT && self) {
            PAINTSTRUCT paint{};
            HDC dc=BeginPaint(hwnd,&paint);
            RECT rect{};GetClientRect(hwnd,&rect);
            if(self->current) {
                const auto &f=*self->current;
                BITMAPINFO info{};
                info.bmiHeader={sizeof(BITMAPINFOHEADER),SpeedFrame::Width,-f.height,1,32,BI_RGB,0,0,0,0,0};
                SetStretchBltMode(dc,HALFTONE);
                SetBrushOrgEx(dc,0,0,nullptr);
                StretchDIBits(dc,0,0,rect.right,rect.bottom,0,0,SpeedFrame::Width,f.height,
                    f.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
            }
            EndPaint(hwnd,&paint);
            return 0;
        }
        if(msg==WM_DESTROY) {PostQuitMessage(0);return 0;}
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    void loop() {
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=L"RecvxNativeSpeedrunPanel";
        wc.lpfnWndProc=proc;
        if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
        constexpr DWORD style=WS_OVERLAPPEDWINDOW;
        constexpr DWORD ex=WS_EX_TOPMOST|WS_EX_NOACTIVATE;
        RECT rect{0,0,SpeedFrame::Width,SpeedFrame::Tall};
        AdjustWindowRectEx(&rect,style,FALSE,ex);
        HWND hwnd=CreateWindowExW(ex,wc.lpszClassName,L"RECVX  /  LiveSplit",style,
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,
            nullptr,nullptr,wc.hInstance,this);
        if(!hwnd)return;
        {
            std::lock_guard<std::mutex> lock(guard);
            handle=hwnd;
        }
        bool visible=false;
        for(;;) {
            const DWORD result=MsgWaitForMultipleObjects(1,&wake,FALSE,INFINITE,QS_ALLINPUT);
            if(result==WAIT_FAILED)break;
            if(result==WAIT_OBJECT_0) {
                {
                    std::lock_guard<std::mutex> lock(guard);
                    if(stopping)break;
                    current=std::move(pending);
                }
                if(!visible) {ShowWindow(hwnd,SW_SHOWNOACTIVATE);visible=true;}
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if(msg.message==WM_QUIT) {
                    std::lock_guard<std::mutex> lock(guard);
                    handle=nullptr;
                    return;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        {
            std::lock_guard<std::mutex> lock(guard);
            handle=nullptr;
        }
        if(IsWindow(hwnd))DestroyWindow(hwnd);
    }
    void publish(Frame image) {
        if(!wake || closed)return;
        if(!worker.joinable()) {
            try {worker=std::thread([this]{loop();closed=true;});}
            catch(const std::system_error &) {CloseHandle(wake);wake=nullptr;return;}
        }
        std::lock_guard<std::mutex> lock(guard);
        pending=std::move(image);
        SetEvent(wake);
    }
    ~SpeedWindow() {
        if(worker.joinable()) {
            {
                std::lock_guard<std::mutex> lock(guard);
                stopping=true;
                if(handle)PostMessageW(handle,WM_CANCELMODE,0,0);
                SetEvent(wake);
            }
            worker.join();
        }
        if(wake)CloseHandle(wake);
    }
};

struct SpeedPanel {
    static constexpr unsigned ink=0xe8f2f5,muted=0x92aeba,green=0x56edba,red=0xff8075,gold=0xffce70,
        base=0x0b121b,band=0x121f2b,active=0x153b40,rule=0x29404e;
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP dib=nullptr;
    HGDIOBJ original=nullptr;
    uint32_t *pixels=nullptr;
    std::map<std::pair<int,RecvxUiLanguage>,HFONT> fonts;
    std::unique_ptr<SpeedWindow> window;
    std::vector<uint8_t> rgba;
    int height=0;
    bool dirty=false;

    SpeedPanel() {
        if(!dc)return;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),SpeedFrame::Width,-SpeedFrame::Tall,1,32,BI_RGB,0,0,0,0,0};
        void *memory=nullptr;
        dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&memory,nullptr,0);
        if(!dib)return;
        pixels=static_cast<uint32_t *>(memory);
        original=SelectObject(dc,dib);
        if(!original) {pixels=nullptr;return;}
        SetBkMode(dc,TRANSPARENT);
    }
    ~SpeedPanel() {
        if(original)SelectObject(dc,original);
        if(dc)DeleteDC(dc);
        if(dib)DeleteObject(dib);
        for(auto &font:fonts)if(font.second)DeleteObject(font.second);
    }
    static COLORREF rgb(unsigned color) {return RGB((color>>16)&255,(color>>8)&255,color&255);}
    void box(int x,int y,int w,int h,unsigned color) {
        RECT bounds{x,y,x+w,y+h};
        SetDCBrushColor(dc,rgb(color));
        FillRect(dc,&bounds,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void text(int x,int y,int w,int size,unsigned color,const std::wstring &content,bool right=false) {
        if(content.empty())return;
        // Keep timer digits in Segoe UI. Use the regional UI face for East
        // Asian labels instead of depending on the system font link order.
        const auto language=recvx_ui_language();
        const bool regional=language==RecvxUiLanguage::Chinese || language==RecvxUiLanguage::TraditionalChinese ||
            language==RecvxUiLanguage::Japanese || language==RecvxUiLanguage::Korean;
        const bool localized=regional && std::any_of(content.begin(),content.end(),
            [](wchar_t c){return c>=0x3000;});
        auto &font=fonts[{size,localized?language:RecvxUiLanguage::Automatic}];
        if(!font)font=CreateFontW(-size,0,0,0,size>=18?FW_SEMIBOLD:FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
            DEFAULT_PITCH|FF_DONTCARE,localized?recvx_ui_sans_face(language):L"Segoe UI");
        SelectObject(dc,font);
        SetTextColor(dc,rgb(color));
        RECT rect{x,y,x+w,y+size+6};
        const bool rtl=language==RecvxUiLanguage::Arabic &&
            std::any_of(content.begin(),content.end(),[](wchar_t c){return c>=0x0600 && c<=0x06ff;});
        DrawTextW(dc,content.c_str(),int(content.size()),&rect,(rtl?DT_RTLREADING:0)|
            DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|(right?DT_RIGHT:DT_LEFT));
    }
    void graph(const std::vector<int> &deltas) {
        box(16,389,364,1,rule);
        if(deltas.size()<2)return;
        int span=60;
        for(int delta:deltas)span=(std::max)(span,std::abs(delta));
        for(size_t i=1;i<deltas.size();++i) {
            const auto x=[&](size_t n) {return 16+int(n*363/(deltas.size()-1));};
            const auto y=[&](int delta) {return 389+int(int64_t(delta)*21/span);};
            const auto pen=CreatePen(PS_SOLID,2,rgb(deltas[i]>0?red:green));
            const auto old=SelectObject(dc,pen);
            MoveToEx(dc,x(i-1),y(deltas[i-1]),nullptr);
            LineTo(dc,x(i),y(deltas[i]));
            SelectObject(dc,old);DeleteObject(pen);
        }
    }
    void publish(const std::string &layout) {
        GdiFlush();
        height=layout=="compact"?SpeedFrame::Short:SpeedFrame::Tall;
        const auto size=size_t(SpeedFrame::Width)*height;
        if(layout=="window" || layout=="both") {
            if(!window)window=std::make_unique<SpeedWindow>();
        } else window.reset();
        if(window && window->wake && !window->closed) {
            auto copy=std::make_shared<SpeedFrame>(false);
            std::copy_n(pixels,size,copy->pixels.begin());
            window->publish(std::move(copy));
        }
        if(layout=="window" && window && window->wake && !window->closed) {
            rgba.clear();
            return;
        }
        rgba.resize(size*4);
        for(size_t i=0;i<size;++i) {
            const auto c=pixels[i];
            rgba[4*i]=uint8_t(c>>16);rgba[4*i+1]=uint8_t(c>>8);
            rgba[4*i+2]=uint8_t(c);rgba[4*i+3]=255;
        }
        dirty=true;
    }
    bool draw(recvx::QuadRenderer &renderer,const RecvxKeyboardConfig &config,unsigned w,unsigned h) {
        if(rgba.empty() || !w || !h ||
           (config.speedrun_layout=="window" && window && window->wake && !window->closed))return true;
        constexpr unsigned slot=recvx::QuadRenderer::speedrun_slot;
        if(dirty || !renderer.texture_available(slot)) {
            if(!renderer.texture_slot(slot,SpeedFrame::Width,unsigned(height),rgba.data(),rgba.size()))return false;
            dirty=false;
        }
        const float scale=(std::min)(float(h)/1080.0f,float(w)/1380.0f);
        const float width=std::round(float(SpeedFrame::Width)*scale);
        const float y=std::round(22*scale);
        const float x=config.speedrun_position=="left"?y:float(w)-width-y;
        const float alpha=float(std::atoi(config.speedrun_opacity.c_str()))/100.0f;
        return renderer.select_texture(slot) && renderer.draw({x,y,x+width,y+std::round(float(height)*scale),
            0,0,1,1,{1,1,1,alpha}},true,true);
    }
};
