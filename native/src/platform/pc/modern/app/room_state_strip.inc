// Main-thread view only. WindowState owns selection. The serial worker owns the files.
struct RoomStateStrip {
    using Renderer=recvx::QuadRenderer;
    using Pixels=std::vector<uint8_t>;
    using Photo=std::shared_ptr<const Pixels>;
    static constexpr unsigned width=Renderer::photo_width,height=Renderer::photo_height;
    static constexpr unsigned count=RECVX_ROOM_STATE_SLOTS;
    struct Card {
        RecvxRoomStateInfo info{};
        Photo image;
        bool loaded=false;
    };
    using Catalog=std::array<Card,count>;
    Catalog cards{};
    struct Caption {
        std::wstring title;
        RecvxUiLanguage language=RecvxUiLanguage::Automatic;
        uint64_t revision=0;
        unsigned span=0,density=0;
        bool available=false;
    } label;
    HudFade fade{3000,180,350};
    static_assert(count==Renderer::state_label_slot-Renderer::state_photo_slot);
    unsigned target=RECVX_ROOM_STATE_MANUAL_FIRST;
    float offset=0;
    uint64_t moved=0,flash=0;
    unsigned flashed=count;
    bool refresh=false,automatic=false;
    int menu_slot=-1;
    bool menu_save=false;
    struct Upload { Photo image;unsigned flags=~0u; };
    std::array<Upload,count> uploaded{};
    struct Entry {
        uint64_t serial=0,generation=0;
        std::shared_ptr<Pixels> staging;
        Photo ready;
        unsigned attempts=0,frames=0;
        bool pending=false;
        void capture(Renderer &renderer,const RecvxMonitorDrawViewContext &view) {
            if(!serial || generation!=view.generation || generation!=recvx_monitor_room_generation() ||
               ready || pending || attempts>=3 || frames>=90)return;
            ++frames;
            uint32_t color=0;
            if(view.event_camera_active || recvx_monitor_door_active() || recvx_monitor_door_blackout() ||
               recvx_monitor_inventory_ui_active() || recvx_monitor_cinematic_input() ||
               recvx_monitor_options_active() || recvx_monitor_map_frame() || recvx_monitor_typewriter_menu() ||
               recvx_monitor_terminal_open() ||
#ifdef RECVX_MOVIE_DECODER
               recvx_movie_runtime_active(nullptr) ||
#endif
               recvx_monitor_scope_active() || recvx_monitor_gameover_draw() ||
               !recvx_monitor_room_frame_ready() || recvx_screen_fade_color(&color)!=0)return;
            ++attempts;
            try {
                if(!staging)staging=std::make_shared<Pixels>(width*height*4u);
                pending=renderer.begin_state_photo();
            } catch(const std::bad_alloc &) {attempts=3;}
        }
        void poll(Renderer &renderer) {
            if(!pending)return;
            const int result=renderer.poll_state_photo(staging->data(),staging->size());
            if(!result)return;
            pending=false;
            if(result<0)return;
            unsigned lit=0;
            for(size_t j=0;j<staging->size();j+=4) {
                if((*staging)[j]>8 || (*staging)[j+1]>8 || (*staging)[j+2]>8)++lit;
                (*staging)[j+3]=255;
            }
            if(lit>width*height/100u)ready=std::move(staging);
        }
    } entry;
    float displacement(uint64_t now) const {return offset*(1-HudFade::ease(now-moved,160));}
    void show(unsigned slot,bool page=false,bool autosave=false) {
        const auto now=GetTickCount64();
        const bool visible=fade.opacity(now)>0;
        if(autosave && fade.fade_at && now<fade.fade_at+fade.fade_out_ms && !automatic)return;
        const int step=int((slot+count-target+count/2u)%count)-int(count/2u);
        offset=page && std::abs(step)==1 ? float(step)+(visible?displacement(now):0.0f) : 0.0f;
        offset=(std::clamp)(offset,-2.0f,2.0f);
        target=slot;moved=now;automatic=autosave;
        fade.hold_ms=autosave?1500u:3000u;
        fade.show(now);
        if(!visible)refresh=true;
    }
    void menu(int slot,bool saving) {
        if(slot>=0 && (menu_slot<0 || saving!=menu_save || unsigned(slot)!=target)) {
            show(unsigned(slot),menu_slot>=0 && unsigned(slot)!=target);
            if(menu_slot<0)refresh=true;
        }
        if(slot<0 && menu_slot>=0)fade.clear();
        menu_slot=slot;menu_save=saving;
    }
    bool gameplay(Renderer &renderer,unsigned client_w,unsigned client_h,bool reserve_left,bool protect) {
        if(!fade.fade_at)return true;
        float hud_left=0;
        const auto view=renderer.state_viewport(client_w,client_h,hud_left);
        const float w=float(client_w),h=float(client_h),cx=w*0.5f;
        const float unit=(std::min)((view.right-view.left)/640.0f,(view.bottom-view.top)/480.0f);
        const float gap=(std::max)(2.0f,12*unit);
        const float left=(std::max)(view.left,reserve_left?QuickWeapons::right_edge(w,h):0.0f);
        const float right=(std::min)(w,hud_left);
        const float half=(std::min)(cx-left,right-cx)-gap;
        return draw(renderer,cx,(std::min)(h,view.bottom)-12*unit,half,unit,protect,false);
    }
    void saved(unsigned slot,bool autosave) {
        if(autosave && (menu_slot>=0 || (!automatic && fade.fade_at)))return;
        if(autosave)show(slot,false,true);
        if(target!=slot)return;
        flash=GetTickCount64();flashed=slot;
        fade.show(flash);
    }

    // Two local illustrations share the same grain, dark desk and brass trim.
    // A loaded typewriter carries a sheet. The empty mount has only photo corners.
    static Pixels artwork(const Card &card,unsigned number,bool protect) {
        Pixels pixels(width*height*4u);
        auto pixel=[&](int x,int y,unsigned color) {
            auto *p=pixels.data()+(size_t(y)*width+size_t(x))*4u;
            p[0]=uint8_t(color>>16);p[1]=uint8_t(color>>8);p[2]=uint8_t(color);p[3]=255;
        };
        auto rect=[&](int x,int y,int w,int h,unsigned color) {
            for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)pixel(i,j,color);
        };
        auto disk=[&](int x,int y,int radius,unsigned color) {
            for(int j=-radius;j<=radius;++j)for(int i=-radius;i<=radius;++i)
                if(i*i+j*j<=radius*radius)pixel(x+i,y+j,color);
        };
        const bool valid=card.loaded && card.info.status==RECVX_ROOM_STATE_OK;
        if(valid && card.image)pixels=*card.image;
        else {
            unsigned seed=12345;
            for(int y=0;y<int(height);++y)for(int x=0;x<int(width);++x) {
                seed=seed*1664525u+1013904223u;
                const int d=(x-192)*(x-192)+(y-86)*(y-86);
                const unsigned light=unsigned((std::max)(0,48-d/740))+(seed>>29);
                pixel(x,y,0x091118u+light*0x010101u);
            }
            if(valid) {
                rect(128,21,128,74,0xb29c71);rect(131,24,122,66,0xe2d4af);
                for(int j=0;j<4;++j)rect(145,38+10*j,j==3?63:94,2,0x8d795e);
                rect(83,81,218,16,0x10191d);rect(91,85,202,3,0xc3ae83);
                rect(98,95,188,36,0x596164);rect(106,103,172,21,0x172329);
                for(int j=0;j<54;++j)rect(100-j/4,127+j,184+j/4*2,1,0x0e181e);
                for(int x:{128,256}) {disk(x,108,18,0x11191d);disk(x,108,12,0x726856);disk(x,108,6,0x182227);}
                for(int j=0;j<3;++j)for(int i=0;i<11;++i)
                    disk(109+i*16+(j%2)*6,133+j*13,5,0xcfc4a5);
                rect(140,167,104,6,0xd4c499);rect(89,181,206,4,0x9a8b68);
            } else {
                for(int i=0;i<4;++i) {
                    const bool right=(i&1)!=0,low=(i&2)!=0;
                    rect(right?262:83,low?164:48,39,4,0x758084);
                    rect(right?297:83,low?139:48,4,29,0x758084);
                }
                if(card.loaded)rect(172,106,40,4,0x727e82);
                else for(int x:{172,192,212})disk(x,108,5,0xabb6b8);
            }
        }
        // Centered ink plate and hand-drawn tabular digits stay legible even
        // on a very bright shot. No language-specific artwork or font fallback.
        rect(157,146,70,70,0x0c161b);rect(157,146,70,3,0xd4be8b);
        constexpr unsigned digits[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
        for(unsigned bit=0;bit<15;++bit)if(digits[number]&(1u<<(14-bit)))
            rect(176+int(bit%3)*11,155+int(bit/3)*11,11,11,0xffefd1);
        if(recvx_room_state_is_auto(number)) {
            rect(329,0,55,52,0x0c161b);
            if(protect) {
                disk(356,20,13,0xf0cf87);disk(356,20,7,0x0c161b);
                rect(340,21,33,21,0xf0cf87);disk(356,30,4,0x33291f);rect(354,30,5,8,0x33291f);
            } else {
                for(int j=0;j<34;++j) {
                    rect(353-j/3,9+j,7,1,0xf0cf87);rect(353+j/3,9+j,7,1,0xf0cf87);
                }
                rect(348,30,17,6,0xf0cf87);
            }
        }
        if(card.loaded && !valid && card.info.status!=RECVX_ROOM_STATE_ABSENT) {
            disk(192,108,39,0x9a3027);rect(187,80,10,33,0xfff3da);disk(192,126,6,0xfff3da);
        }
        return pixels;
    }

    bool draw(Renderer &renderer,float cx,float bottom,float half,float unit,bool protect,bool menu_view) {
        const auto now=GetTickCount64();
        const float alpha=fade.opacity(now);
        if(alpha<=0 || unit<=0 || half<8)return true;
        const int sides=half>=157*unit?2:1;
        const float cell=(std::min)((menu_view?55.0f:104.0f)*unit,half/(float(sides)*1.14f+0.51f));
        half=(std::min)(half,cell*(float(sides)*1.14f+0.51f));
        const float cy=bottom-cell*0.35f-(menu_view?0.0f:19*unit)+(1-alpha)*4*unit;
        const float scroll=displacement(now);
        constexpr unsigned base=Renderer::state_photo_slot;
        constexpr unsigned white=Renderer::state_label_slot+1;
        static const uint8_t solid[]={255,255,255,255};
        if(!renderer.texture_available(white) && !renderer.texture_slot(white,1,1,solid,sizeof(solid)))return false;
        auto draw_card=[&](recvx::Quad q) {
            return renderer.draw_state_photo(q,cx,half,cell*0.70f);
        };
        for(int i=-4;i<=5;++i) {
            const float distance=std::remainder(float(i)+scroll,float(count));
            const float x=cx+distance*cell*1.14f;
            if(std::abs(x-cx)>=half+cell*0.65f)continue;
            const unsigned number=unsigned(int(target)+i+int(count))%count;
            const auto &card=cards[number];
            auto &cache=uploaded[number];
            const unsigned flags=(card.loaded?unsigned(card.info.status):16u)+(protect?32u:0u);
            if(cache.flags!=flags || cache.image!=card.image || !renderer.texture_available(base+number)) {
                const auto bytes=artwork(card,number,protect);
                if(!renderer.texture_slot(base+number,width,height,bytes.data(),bytes.size()))return false;
                cache={card.image,flags};
            }
            const float focus=(std::max)(0.0f,1.0f-std::abs(distance));
            const float w=cell*(1.0f+0.20f*focus),h=w*9/16;
            const float l=x-w/2,t=cy-h/2;
            const float ink=0.66f+0.34f*focus;
            const float blink=number==flashed?1-HudFade::ease(now-flash,250):0;
            auto box=[&](float expand,float red,float green,float blue,float opacity) {
                return draw_card({l-expand,t-expand,l+w+expand,t+h+expand,0,0,1,1,{red,green,blue,opacity*alpha}});
            };
            if(!renderer.select_texture(white) || !box(cell*0.019f,0.02f,0.04f,0.06f,0.9f) ||
               (focus>0 && (!box(cell*0.018f,1,0.84f,0.55f,focus) ||
                            !box(cell*0.035f,1,0.77f,0.42f,0.16f*focus))) ||
               !renderer.select_texture(base+number) ||
               !draw_card({l,t,l+w,t+h,0,0,1,1,{ink,ink,ink,alpha}}))return false;
            if(blink>0 && (!renderer.select_texture(white) || !box(0,1,0.97f,0.8f,blink*0.5f)))return false;
        }
        const auto &center=cards[target];
        if(menu_view || !center.loaded || center.info.status!=RECVX_ROOM_STATE_OK)return true;
        const auto &info=center.info;
        const auto &meta=info.metadata;
        auto caption=recvx_host_room_label(meta.stage,meta.room,meta.room_case,false);
        FILETIME file={DWORD(info.utc_filetime),DWORD(info.utc_filetime>>32)};
        SYSTEMTIME utc{},local{};
        if(FileTimeToSystemTime(&file,&utc) && SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local)) {
            wchar_t date[40]{};
            swprintf_s(date,L"  ·  %02u/%02u %02u:%02u",unsigned(local.wMonth),unsigned(local.wDay),
                unsigned(local.wHour),unsigned(local.wMinute));
            caption+=date;
        }
        const float span=(std::min)(half*2,244*unit);
        const unsigned logical=(std::max)(32u,unsigned(std::round(span/unit)));
        if(logical<100u || unit<0.5f)return true;
        if(caption.size()>size_t(logical/6u)) {
            wchar_t key[32]{};
            swprintf_s(key,L"RM_%04u",unsigned(meta.stage)*1000u+unsigned(meta.room)*10u+unsigned(meta.room_case));
            const auto split=caption.rfind(L"  ·  ");
            caption=std::wstring(key)+(split==std::wstring::npos?L"":caption.substr(split));
        }
        // Host overlays draw in physical pixels. Rasterize at the fitted HUD density
        // and leave room in the scratch bitmap for the unscaled glyph run.
        constexpr unsigned scratch=640,text=Renderer::state_label_slot;
        const unsigned density=unsigned(std::ceil((std::min)(unit,6.0f)));
        const auto language=recvx_ui_language();
        const auto revision=recvx_ui_font_revision();
        if(label.title!=caption || label.language!=language || label.revision!=revision ||
           label.span!=logical || label.density!=density || (label.available && !renderer.texture_available(text))) {
            RecvxUiLine line{caption,0,0,int(logical),24,11,0xffffebc7u,true};
            line.menu_fit=true;line.check_coverage=true;
            RecvxUiBitmap bitmap;
            label={caption,language,revision,logical,density,false};
            if(!recvx_ui_raster(scratch,24,{line},bitmap,float(density))) {
                fputs("Native state photo: optional caption unavailable\n",stderr);
                return true;
            }
            if(!renderer.texture_slot(text,bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size()))return false;
            label.available=true;
        }
        if(!label.available)return true;
        const float y=cy+cell*0.36f;
        return renderer.select_texture(text) &&
            renderer.draw({cx-span/2,y,cx+span/2,y+24*unit,0,0,float(logical)/float(scratch),1,
                           {1,1,1,alpha}},true,true);
    }
};
