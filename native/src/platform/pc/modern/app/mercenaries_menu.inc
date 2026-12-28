// Between the Title handoff and Opening, or after cold retirement. No
// source Pad, room scan, ranking write or scene borrow while browsing.
struct MercMenu {
    using Renderer=recvx::QuadRenderer;
    using T=RecvxUiText;
    enum class Page { Fighter, View, Map, Result };
    enum class After { Retry, Shuffle, Select, Title };
    struct Restart {
        After action=After::Title;
        unsigned fighter=0,view=0,map=0;
        uint64_t seed=0;
    };
    Restart restart;
    MercRecords records;
    unsigned choice=0;
    struct Fighter { RecvxMercFighter id; unsigned profile; bool racing; };
    inline static constexpr Fighter fighters[]={
        {RECVX_MERC_CLAIRE,0,false},{RECVX_MERC_CLAIRE_RACING,0,true},
        {RECVX_MERC_CHRIS,1,false},{RECVX_MERC_STEVE,2,false},
        {RECVX_MERC_WESKER,3,false}
    };
    inline static constexpr RecvxMercMap maps[]={
        RECVX_MERC_ISLAND,RECVX_MERC_ISLAND_LATE,RECVX_MERC_ANTARCTICA,RECVX_MERC_ANTARCTICA_LATE
    };
    static constexpr unsigned base=Renderer::arena_menu_slot;
    static constexpr uint32_t gold=0xffffda8cu,white=0xffe7eef1u;
    unsigned fighter=0,view=0,map=2;
    Page page=Page::Fighter;
    RecvxMercHud result{};
    RecvxUiTextTexture labels;
    unsigned portrait=UINT32_MAX;
    bool wallpaper=false,banners=false;

    std::wstring name(unsigned index) const {
        const auto &f=fighters[index];
        std::wstring text=f.id==RECVX_MERC_WESKER?recvx_ui_text(T::Wesker):recvx_ui_player(f.profile);
        if(f.racing)text+=std::wstring(L" · ")+recvx_ui_text(T::Racing);
        return text;
    }
    static const wchar_t *chapter(unsigned index) {
        switch(maps[index]) {
        case RECVX_MERC_ISLAND:return run_label(L"Rockfort I",L"孤岛前篇",L"孤島前篇",L"孤島前編");
        case RECVX_MERC_ISLAND_LATE:return run_label(L"Rockfort II",L"孤岛后篇",L"孤島後篇",L"孤島後編");
        case RECVX_MERC_ANTARCTICA:return run_label(L"Antarctica I",L"南极前篇",L"南極前篇",L"南極前編");
        default:return run_label(L"Antarctica II",L"南极后篇",L"南極後篇",L"南極後編");
        }
    }
    struct Rect {
        int x,y,w,h;
        bool hit(const MenuPointer &p) const {
            return p.x>=float(x) && p.x<float(x+w) && p.y>=float(y) && p.y<float(y+h);
        }
        recvx::Quad quad() const {return {float(x),float(y),float(x+w),float(y+h),0,0,1,1,{1,1,1,1}};}
    };
    Rect bounds(unsigned i) const {
        const int row=int(i);
        if(page==Page::View)return {RECVX_CARD_LEFT+row*RECVX_CARD_PITCH,RECVX_CARD_TOP,
                                   RECVX_CARD_WIDTH,RECVX_CARD_HEIGHT};
        if(page==Page::Map)return {98,72+row*86,444,80};
        if(page==Page::Result)return {25+row*149,415,143,42};
        return {68,142+row*51,226,43};
    }
    const wchar_t *result_action(After action) const {
        switch(action) {
        case After::Retry:return run_label(L"Retry seed",L"重试本局",L"重試本局",L"同じ配置で再挑戦");
        case After::Shuffle:return run_label(L"New seed",L"新开一局",L"新開一局",L"新しい配置");
        case After::Select:return run_label(L"Reselect",L"重新选择",L"重新選擇",L"選び直す");
        default:return run_label(L"Title screen",L"返回标题",L"返回標題",L"タイトルへ");
        }
    }
    const wchar_t *record_label() const {
        if(records.failed)return run_label(L"Record error",L"纪录读写失败",L"紀錄讀寫失敗",L"記録エラー");
        return records.assists ? run_label(L"Assisted",L"辅助局",L"輔助局",L"アシスト") :
            run_label(L"Unassisted",L"无辅助",L"無輔助",L"アシストなし");
    }
    void prepare_result() {
        records.finish(result,maps[map],fighters[fighter].id,view);
        records.open(maps[map],fighters[fighter].id,view);
        if(records.failed)std::fprintf(stderr,"boundary=merc.record.io run=%llu map=%u assists=%u\n",
            (unsigned long long)result.run_id,unsigned(maps[map]),records.assists);
    }
    static bool upload(Renderer &renderer,unsigned slot,const recvx::art::Image &image) {
        return renderer.texture_slot(slot,image.width,image.height,image.bytes.data(),image.bytes.size());
    }
    bool draw(Renderer &renderer,MessageTextureCache &fonts) {
        constexpr float black[]={0.012f,0.022f,0.036f,1};
        if(!renderer.clear(black) || !renderer.finish_scene())return false;
        if(page==Page::View)return fonts.draw_battle_cards(renderer,int(view),T::Mercenaries);
        const auto &f=fighters[fighter];
        const bool ending=page==Page::Result;
        if(!wallpaper) {
            recvx::art::Image image;
            if((ending?recvx::art::battle_result(f.profile,f.racing,image):recvx::art::battle_desk(image)) &&
               !upload(renderer,base,image))return false;
            wallpaper=true;
        }
        if(renderer.texture_available(base) &&
           (!renderer.select_texture(base) || !renderer.draw(renderer.artwork_rect(),false,true)))return false;
        std::vector<RecvxUiLine> lines;
        const auto label=[&](const std::wstring &text,Rect r,unsigned size,uint32_t ink,bool title=false) {
            lines.push_back({text,r.x,r.y,r.w,r.h,size,ink,true,true,600});
            recvx_ui_menu_style(lines.back(),title?RecvxMenuRole::Title:RecvxMenuRole::Label);
        };
        const auto panel=[&](Rect r,uint32_t color) {
            return renderer.draw_solid(r.quad(),color,65535u);
        };
        const auto frame=[&](Rect r,bool active) {
            return panel(r,active?gold:0xff53606cu) &&
                panel({r.x+2,r.y+2,r.w-4,r.h-4},active?0xff33291fu:0xff0f1923u);
        };
        if(page==Page::Fighter) {
            label(recvx_ui_text(T::Mercenaries),{40,32,560,44},25,gold,true);
            label(run_label(L"Character selection",L"选择角色",L"選擇角色",L"キャラクター選択"),
                  {48,88,266,36},17,white);
            for(unsigned i=0;i<std::size(fighters);++i) {
                if(!frame(bounds(i),fighter==i))return false;
                label(name(i),bounds(i),17,fighter==i?gold:white);
            }
            if(portrait!=fighter) {
                if(renderer.texture_available(base+1) && !renderer.release_texture(base+1))return false;
                recvx::art::Image image;
                if(recvx::art::battle_dossier(f.profile,f.racing,image) && !upload(renderer,base+1,image))return false;
                portrait=fighter;
            }
            if(renderer.texture_available(base+1)) {
                auto card=Rect{316,148,268,152}.quad();
                if(f.id==RECVX_MERC_WESKER) {
                    // His half-size card shares the right edge of the desk atlas.
                    card.u0=352.0f/512;card.u1=504.0f/512;card.v1=86.0f/256;
                } else {
                    card.u1=304.0f/512;card.v1=172.0f/512;
                }
                if(!renderer.select_texture(base+1) || !renderer.draw(card,false,true))return false;
            }
            label(name(fighter),{310,306,280,36},17,gold);
            // Preview the two opening slots from the same kit used by Monitor.
            const auto *kit=recvx_merc_kit(f.id);
            if(!kit || !kit->items[0] || !kit->items[1])return false;
            std::wstring secondary;
            if((kit->items[1]>>16)==29u) {
                unsigned herbs=0;
                for(const auto word:kit->items)if((word>>16)==29u)herbs+=word&0xffffu;
                secondary=merc_herb_name(true);
                secondary+=L" ×"+std::to_wstring(herbs);
            } else secondary=QuickWeapons::name(kit->items[1]>>16);
            // Keep each translated item on its own line above the action buttons.
            if(!panel({310,345,280,62},0xc409111bu))return false;
            label(QuickWeapons::name(kit->items[0]>>16),{315,347,270,29},14,white);
            label(secondary,{315,376,270,29},14,white);
        } else if(page==Page::Map) {
            label(run_label(L"Select map",L"选择地图",L"選擇地圖",L"マップ選択"),{40,14,560,45},23,gold,true);
            if(!banners) {
                recvx::art::Image image;
                if(recvx::art::travel_banners(image) && !upload(renderer,base+2,image))return false;
                banners=true;
            }
            for(unsigned i=0;i<std::size(maps);++i) {
                const auto &arena=*recvx_merc_arena(maps[i]);
                const auto r=bounds(i);
                const bool active=i==map;
                if(!frame(r,active))return false;
                if(renderer.texture_available(base+2)) {
                    auto strip=Rect{r.x+2,r.y+2,r.w-4,r.h-4}.quad();
                    strip.v0=(float(arena.chapter*148)+0.5f)/888;
                    strip.v1=(float(arena.chapter*148)+147.5f)/888;
                    if(!renderer.select_texture(base+2) ||
                       !renderer.draw_ui_text(strip,active?0xffffffffu:0xff98a4b0u,65535u))return false;
                }
                if(!panel({r.x+2,r.y+2,178,r.h-4},0xc409111bu))return false;
                label(chapter(i),{r.x+8,r.y+8,166,34},19,active?gold:white);
                label(recvx_host_room_label(arena.stage,arena.room,0,false),{r.x+8,r.y+40,166,28},13,white);
                if(active) {
                    records.open(maps[i],f.id,view);
                    std::wstring best=record_label();
                    if(!records.failed) {
                        best+=L"  ";
                        if(records.rows.empty())best+=L"--";
                        else best+=std::to_wstring(records.rows.front().points);
                    }
                    if(!panel({r.x+r.w-156,r.y+2,154,r.h-4},0xbd09111bu))return false;
                    label(best,{r.x+r.w-155,r.y+6,150,32},13,gold);
                    label(std::wstring(run_label(L"Targets",L"目标",L"目標",L"目標"))+L"  "+
                        std::to_wstring(recvx_merc_targets(maps[i])),{r.x+r.w-155,r.y+39,150,30},14,white);
                }
            }
        } else {
            if(!panel({292,22,322,378},0xdb09111bu) || !panel({22,215,252,185},0xd409111bu))return false;
            std::wstring heading=merc_hud_hint(result.hint);
            if(result.grade[0]) {
                heading+=L"   /   ";
                for(char c:result.grade)if(c)heading+=wchar_t(c);
            }
            label(heading,{300,29,306,38},23,gold,true);
            label(name(fighter)+L"  /  "+chapter(map),{300,69,306,26},15,white);
            const auto stat=[&](int y,const std::wstring &key,const std::wstring &value,bool total=false) {
                label(key,{301,y,154,30},total?19u:14u,total?gold:white);
                label(value,{455,y,148,30},total?21u:16u,total?gold:white);
            };
            stat(100,run_label(L"Time",L"用时",L"用時",L"タイム"),merc_clock_text(result.elapsed));
            stat(131,run_label(L"Kills",L"击杀",L"擊殺",L"撃破"),
                 std::to_wstring(result.kills)+L" / "+std::to_wstring(result.target));
            stat(162,run_label(L"Base score",L"基础分",L"基礎分",L"基本点"),std::to_wstring(result.base_points));
            stat(193,std::wstring(run_label(L"Best combo",L"最高连击",L"最高連擊",L"最大コンボ"))+L"  "+
                 std::to_wstring(result.best_chain),L"+"+std::to_wstring(result.combo_bonus));
            stat(224,run_label(L"Chest",L"宝箱",L"寶箱",L"宝箱"),L"+"+std::to_wstring(result.chest_bonus));
            stat(255,std::wstring(run_label(L"Rescues",L"救援",L"救援",L"救助"))+L"  "+
                 std::to_wstring(result.rescues)+L"/2",L"+"+std::to_wstring(result.rescue_bonus));
            stat(286,run_label(L"Extraction",L"撤离",L"撤離",L"脱出"),L"+"+std::to_wstring(result.extraction));
            stat(317,run_label(L"Time bonus",L"余时奖励",L"餘時獎勵",L"残り時間"),L"+"+std::to_wstring(result.time_bonus));
            if(!panel({311,350,284,1},gold))return false;
            stat(357,run_label(L"Score",L"得分",L"得分",L"スコア"),std::to_wstring(result.total),true);
            const auto title=records.new_best?run_label(L"New best",L"新纪录",L"新紀錄",L"新記録"):
                run_label(L"Local best",L"本机最高分",L"本機最高分",L"自己ベスト");
            std::wstring board=record_label();
            if(!records.failed)board.insert(0,std::wstring(title)+L"  ·  ");
            label(board,{26,219,244,30},14,gold);
            if(!panel({36,253,224,1},0x9e969c9fu))return false;
            for(unsigned i=0;i<MercRecords::limit;++i) {
                const int y=257+int(i)*27;
                const bool has=i<records.rows.size();
                label(std::to_wstring(i+1),{34,y,28,25},14,gold);
                label(has?std::to_wstring(records.rows[i].points):std::wstring(L"--"),{66,y,95,25},15,white);
                if(has)label(std::to_wstring(records.rows[i].kills)+L" / "+std::to_wstring(result.target),
                             {164,y,98,25},13,white);
            }
            for(unsigned i=0;i<4;++i) {
                if(!frame(bounds(i),choice==i))return false;
                label(result_action(static_cast<After>(i)),bounds(i),15,choice==i?gold:white);
            }
            return recvx_ui_text_draw(renderer,base+3,labels,lines);
        }
        const auto action=[&](bool cancel) {
            const auto r=button(cancel);
            if(!panel(r,0xb509111bu))return false;
            label(recvx_ui_text(cancel?T::MenuBack:T::MenuConfirm),r,15,white);
            recvx_ui_prefix(lines.back(),recvx_ui_prompt(recvx_game_pad_action_mask(cancel?12u:11u)));
            return true;
        };
        if(!action(false) || !action(true))return false;
        return recvx_ui_text_draw(renderer,base+3,labels,lines);
    }

    Rect button(bool cancel) const {
        if(page==Page::View)return cancel?Rect{399,416,147,42}:Rect{252,416,147,42};
        return {cancel?324:180,419,136,36};
    }
    static unsigned action_mask(unsigned action,unsigned fallback) {
        const unsigned mask=recvx_game_pad_action_mask(action);
        return mask?mask&(~mask+1u):fallback;
    }
    static void button_sound(bool cancel) {
        if(recvx_system_sound_control_status() || recvx_system_sound_play_menu(cancel?0u:3u))
            recvx_title_required("merc.menu.button");
    }
    static bool sample(WindowState &state,unsigned &previous,unsigned &pressed) {
        state.controls.wheel=0;
        bool keys[256]{};
        for(unsigned k=0;k<256;++k)keys[k]=state.key_pressed[k] || state.key_down[k];
        keys[VK_LBUTTON]=keys[VK_RBUTTON]=false;
        uint8_t packet[32]{};
        int connected=0;
        if(!sample_window_input(state,true,keys,packet,connected)) return false;
        memset(state.key_pressed,0,sizeof(state.key_pressed));
        unsigned now=(unsigned(uint8_t(~packet[2]))<<8)|uint8_t(~packet[3]);
        if(packet[7]<64u)now|=0x1000u;
        if(packet[7]>192u)now|=0x4000u;
        if(packet[6]<64u)now|=0x8000u;
        if(packet[6]>192u)now|=0x2000u;
        pressed=now&~previous;
        previous=now;
        return true;
    }

    // Borrow only the completed backbuffer. The host overlay draws this
    // texture in client pixels so mouse hit testing uses the same rectangle.
    static RecvxExitDecision extraction(HWND window,WindowState &state,Renderer &renderer,uint64_t total) {
        RecvxMercHud hud{};
        if(!recvx_monitor_merc_snapshot(&hud))recvx_title_required("merc.vote.snapshot");
        constexpr int width=400,height=210;
        constexpr Rect leave{16,106,width-32,42},resume{16,150,width-32,42};
        bool selected_exit=false;
        const unsigned confirm=action_mask(11,0x40u),back=action_mask(12,0x20u);
        unsigned previous=UINT32_MAX;
        bool visible=false,ok=true;
        auto decision=RecvxExitDecision::None;
        RecvxUiTextTexture text;
        recvx_input_release_triggers();
        recvx_title_vibration_stop();
        clear_console_input(state);
        state.exit_modal=true;
        for(;;) {
            if(!pump()) {decision=RecvxExitDecision::Quit;break;}
            if(state.suspended || GetForegroundWindow()!=window || !state.width || !state.height) {
                clear_console_input(state);
                previous=UINT32_MAX;
                visible=false;
                selected_exit=false;
                MsgWaitForMultipleObjectsEx(0,nullptr,50,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                continue;
            }
            RecvxExitPrompt reset;
            if(state.console.open() || reset.step(state.keyboard,state.key_pressed,true)==RecvxExitDecision::Open) {
                state.exit_modal=false;
                decision=host_exit_prompt(window,state,renderer,true);
                if(decision==RecvxExitDecision::Title || decision==RecvxExitDecision::Quit)break;
                clear_console_input(state);
                state.exit_modal=true;
                previous=UINT32_MAX;
                visible=false;
                selected_exit=false;
                continue;
            }
            const float w=float(state.width),h=float(state.height);
            const float scale=(std::min)(w/640.0f,h/480.0f);
            const float left=std::round((w-width*scale)*0.5f),top=std::round((h-height*scale)*0.5f);
            const auto mouse=state.menu_mouse.take(false);
            MenuPointer pointer;
            pointer.x=(float(mouse.x)+0.5f-left)/scale;
            pointer.y=(float(mouse.y)+0.5f-top)/scale;
            unsigned pressed=0;
            if(!sample(state,previous,pressed)) {ok=false;break;}
            if(visible && (pressed&0xf000u))selected_exit=!selected_exit;
            const bool cancel=(pressed&back) || mouse.click==2 || (mouse.click==1 && resume.hit(pointer)) ||
                ((pressed&confirm) && !selected_exit);
            const bool extract=((pressed&confirm) && selected_exit) || (mouse.click==1 && leave.hit(pointer));
            if(visible && (cancel || extract)) {
                button_sound(cancel);
                decision=cancel?RecvxExitDecision::Cancel:RecvxExitDecision::None;
                break;
            }

            std::vector<RecvxUiLine> lines;
            lines.push_back({run_label(L"Score",L"得分",L"得分",L"スコア"),0,0,width,32,18,white,true});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Label);
            lines.push_back({std::to_wstring(total),0,30,width,44,30,gold,true});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Title);
            std::wstring detail=std::to_wstring(hud.total)+L"  +  "+std::to_wstring(total-hud.total);
            if(hud.next_tier)detail+=L"     "+std::to_wstring(hud.kills)+L" / "+
                std::to_wstring(hud.next_tier)+L"  >  +"+std::to_wstring(recvx_merc_time_rate(hud.next_tier))+L"/"+merc_seconds_unit();
            lines.push_back({detail,0,71,width,29,15,white,true});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Label);
            const auto option=[&](Rect r,const wchar_t *label,unsigned action,uint32_t ink) {
                lines.push_back({label,r.x,r.y,r.w,r.h,20,ink,true});
                recvx_ui_menu_style(lines.back(),RecvxMenuRole::Button);
                if(action)recvx_ui_prefix(lines.back(),recvx_ui_prompt(action));
            };
            option(leave,merc_hud_hint(RECVX_MERC_HINT_EXIT),selected_exit?confirm:0u,selected_exit?gold:white);
            option(resume,run_label(L"Continue",L"继续游戏",L"繼續遊戲",L"ゲームを続ける"),
                   selected_exit?back:confirm,selected_exit?white:gold);
            if(!recvx_ui_text_prepare(renderer,base+3,text,lines,width,height)) {ok=false;break;}
            state.arena_vote={left,top,left+width*scale,top+height*scale,0,0,1,1,{1,1,1,1}};
            bool occluded=false;
            ok=renderer.present(occluded) && !renderer.debug_errors();
            state.arena_vote={};
            if(!ok)break;
            visible=!occluded;
            MsgWaitForMultipleObjectsEx(0,nullptr,16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        state.exit_modal=false;
        clear_console_input(state);
        if(renderer.texture_available(base+3) && !renderer.release_texture(base+3))ok=false;
        if(!ok)recvx_title_required("merc.vote.presentation");
        return decision;
    }

    // Re-present the last completed frame before cold retirement. No new
    // room draw, task scan, effect submission or gameplay input here.
    static bool fade_game(HWND window,WindowState &state,Renderer &renderer,MercMusic &music) {
        auto &fade=state.arena_fade;
        fade.revealing=false;
        const float from=fade.alpha;
        const auto start=MercFade::Clock::now();
        for(;;) {
            if(!pump())return false;
            if(state.suspended || GetForegroundWindow()!=window)break;
            const float t=MercFade::progress(MercFade::Clock::now()-start);
            fade.alpha=(std::min)(1.0f,from+(1.0f-from)*t);
            music.fade_out(t);
            bool occluded=false;
            if(!renderer.present(occluded) || renderer.debug_errors())recvx_title_required("merc.result.fade");
            if(t>=1.0f)break;
            MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        clear_console_input(state);
        return true;
    }
    // Battle RM5500 script +4b36 and ranking_RankingBgmSet. The two
    // ranking branches use extraction outcome here, without writing SYS.
    struct MenuAudio {
        recvx::PcmVoice voice;
        std::string error;
        const float gain=recvx::volume_gain(-25); // PlayBgmEx(-45) + 20
        bool paused=false;
        void start(RecvxDisc &disc,unsigned track) {
            if(!recvx::play_disc_bgm_loop(disc,"BGM1.AFS",track,voice,0.0f,error))fail();
            std::fprintf(stderr,"merc.menu.music BGM1.AFS entry=%u loop=authored\n",track);
        }
        void pause(bool value) {
            if(paused==value)return;
            if(!(value?voice.pause(error):voice.resume(error)))fail();
            paused=value;
        }
        void volume(float level) {
            if(!voice.set_volume(gain*level,error))fail();
        }
        void fail() const {
            std::fprintf(stderr,"merc.menu.music failed: %s\n",error.c_str());
            recvx_title_required("merc.menu.music");
        }
    };
    RecvxExitDecision show(HWND window,WindowState &state,Renderer &renderer,MessageTextureCache &fonts,
                           RecvxDisc &disc,MusicGallery &gallery,bool ending) {
        page=ending?Page::Result:Page::Fighter;
        if(ending) {
            choice=result.hint==RECVX_MERC_HINT_STOPPED?unsigned(After::Title):unsigned(After::Retry);
            prepare_result();
        } else records.observe(state.keyboard);
        wallpaper=banners=false;
        portrait=UINT32_MAX;
        unsigned previous=UINT32_MAX;
        auto decision=RecvxExitDecision::Cancel;
        bool ok=true;
        const float blackout=state.state_blackout;
        state.state_blackout=0;
        auto &fade=state.arena_fade;
        fade={};
        fade.alpha=1;
        enum class Phase { In, Ready, Out };
        auto phase=Phase::In;
        Page next=page;
        bool leaving=false,first=true,opening=true;
        MenuAudio audio;
        float music_level=0.0f,applied=0.0f;
        audio.start(disc,ending?(result.hint==RECVX_MERC_HINT_EXTRACTED?0x16u:0x20u):0x26u);
        using Clock=MercFade::Clock;
        Clock::duration elapsed{};
        auto last=Clock::now();
        const auto transition=[&](bool cancel,Page target,bool exit_page) {
            button_sound(cancel);
            next=target;
            leaving=exit_page;
            phase=Phase::Out;
            elapsed={};
            last=Clock::now();
        };
        recvx_input_release_triggers();
        recvx_title_vibration_stop();
        clear_console_input(state);
        const unsigned confirm=action_mask(11,0x40u),back=action_mask(12,0x20u);
        for(;;) {
            if(!pump()) {decision=RecvxExitDecision::Quit;break;}
            gallery.service(window,state,true);
            if(state.suspended || GetForegroundWindow()!=window || !state.width || !state.height) {
                audio.pause(true);
                clear_console_input(state);
                previous=UINT32_MAX;
                MsgWaitForMultipleObjectsEx(0,nullptr,50,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                continue;
            }
            RecvxExitPrompt reset;
            if(state.console.open() || reset.step(state.keyboard,state.key_pressed,true)==RecvxExitDecision::Open) {
                audio.pause(true);
                const auto action=host_exit_prompt(window,state,renderer,true);
                if(action==RecvxExitDecision::Title || action==RecvxExitDecision::Quit) {
                    restart={};
                    decision=action;
                    break;
                }
                previous=UINT32_MAX;
                continue;
            }
            if(audio.paused) {
                audio.pause(false);
                last=Clock::now();
            }
            const auto pointer=take_menu_pointer(window,state,renderer,state.menu_mouse.take(true),0,true);
            unsigned pressed=0;
            if(!sample(state,previous,pressed)) {ok=false;break;}
            if(phase==Phase::Ready) {
                const bool click=pointer.click==1;
                const bool cancel=(pressed&back) || pointer.click==2 || (!ending && click && button(true).hit(pointer));
                bool confirmed=(pressed&confirm) || (!ending && click && button(false).hit(pointer));
                const bool cards=page==Page::View;
                if(!cancel) {
                    unsigned &row=ending?choice:cards?view:page==Page::Map?map:fighter;
                    const unsigned count=ending?4u:cards?3u:unsigned(page==Page::Map?std::size(maps):std::size(fighters));
                    if(pointer.moved || click)for(unsigned i=0;i<count;++i) {
                        if(bounds(i).hit(pointer)) {row=i;confirmed=confirmed || click;break;}
                    }
                    if(!click && ((pressed&0xf000u) || pointer.wheel)) {
                        const bool up=(pressed&0x9000u) || pointer.wheel>0;
                        row=(row+(up?count-1:1))%count;
                    }
                }
                if(ending) {
                    if(cancel || confirmed) {
                        restart={cancel?After::Title:static_cast<After>(choice),fighter,view,map,result.seed};
                        transition(cancel,page,true);
                    }
                } else if(cancel) {
                    transition(true,cards?Page::Fighter:Page::View,page==Page::Fighter);
                } else if(confirmed) {
                    if(page==Page::Map)decision=RecvxExitDecision::None;
                    transition(false,cards?Page::Map:Page::View,page==Page::Map);
                }
            }
            // Decode/upload the incoming page under black before its clock starts.
            if(!draw(renderer,fonts)) {ok=false;break;}
            const auto tick=Clock::now();
            if(!first && phase!=Phase::Ready)elapsed+=tick-last;
            last=tick;
            const float t=MercFade::progress(elapsed);
            if(phase!=Phase::Ready) {
                fade.alpha=phase==Phase::Out?t:1.0f-t;
                if(leaving || opening)music_level=1.0f-fade.alpha;
            }
            const float level=gallery.audible()?0.0f:music_level;
            if(level!=applied) {audio.volume(level);applied=level;}
            bool occluded=false;
            if(!renderer.present(occluded) || renderer.debug_errors()) {ok=false;break;}
            if(!audio.voice.healthy() || !recvx_system_sound_healthy())recvx_title_required("merc.menu.output");
            if(t>=1.0f && phase==Phase::Out) {
                if(leaving) {
                    if(decision==RecvxExitDecision::None) {
                        const RecvxMercSeat seat{fighters[fighter].id,static_cast<RecvxMercView>(view)};
                        if(!recvx_monitor_merc_select(maps[map],seat))recvx_title_required("merc.entry.selection");
                    }
                    break;
                }
                page=next;
                phase=Phase::In;
                elapsed={};
                first=true;
                continue;
            }
            if(t>=1.0f && phase==Phase::In && !occluded) {
                phase=Phase::Ready;
                opening=false;
                state.wheel_remainder=0;
            }
            first=false;
            MsgWaitForMultipleObjectsEx(0,nullptr,phase==Phase::Ready?16u:5u,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        for(unsigned slot=base;slot<base+Renderer::arena_menu_capacity;++slot)
            if(renderer.texture_available(slot) && !renderer.release_texture(slot))ok=false;
        fade={};
        state.state_blackout=blackout;
        clear_console_input(state);
        if(!ok)recvx_title_required("merc.menu.presentation");
        return decision;
    }
};
