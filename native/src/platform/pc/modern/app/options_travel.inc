    // Selection is local to this ADV session. The index is the exact RDX in
    // the DVD directory, not SYS.rcase (scripts may have staged another case).
    enum TravelRow : size_t { travel_chapter, travel_area, travel_room, travel_case,
                              travel_entry, travel_link, travel_action };
    static constexpr int travel_left=292, travel_top=87, travel_step=23;
    static constexpr int travel_button_x=414,travel_button_y=350,travel_button_w=190,travel_button_h=38;
    static constexpr unsigned travel_slot=recvx::QuadRenderer::travel_texture_slot;
    static constexpr unsigned travel_view_slot=recvx::QuadRenderer::travel_view_slot;
    uint64_t travel_generation_=0;
    unsigned travel_index_=0,travel_pos_=0;
    size_t travel_neighbor_=0;
    unsigned travel_view_index_=~0u,travel_view_pos_=0;
    bool travel_view_missing_=false;
    std::vector<unsigned> travel_areas_,travel_rooms_,travel_cases_;
    std::vector<const RecvxRoomLink *> travel_links_;
    bool is_travel_page() const {return travel_page_available() && page_==travel_page();}
    static size_t travel_hit(int x,int y) {
        if(y>=travel_top && y<travel_top+6*travel_step)return size_t((y-travel_top)/travel_step);
        if(x>=travel_button_x && x<travel_button_x+travel_button_w &&
           y>=travel_button_y && y<travel_button_y+travel_button_h)return travel_action;
        return size_t(travel_action)+1;
    }
    static std::wstring travel_utf8(const char *value) {
        if(!value || !*value)return {};
        const int length=int(std::strlen(value));
        const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,length,nullptr,0);
        if(n<=0)return {};
        std::wstring result(size_t(n),L'\0');
        return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,length,result.data(),n)==n?
            result:std::wstring();
    }
    static std::wstring travel_rm(unsigned index) {
        const auto *e=recvx_room_directory_entry(index);
        if(!e)return L"RM----";
        return L"RM"+std::to_wstring(e->stage)+(e->room<10?L"0":L"")+
            std::to_wstring(e->room)+std::to_wstring(e->room_case);
    }
    static std::wstring travel_name(unsigned index) {
        const auto &e=*recvx_room_directory_entry(index);
        return recvx_host_room_label(e.stage,e.room,e.room_case,false);
    }
    static const wchar_t *travel_area_name(unsigned area) {
        // Area order matches ROUTES in make_room_directory.py.
        static const Label areas[]={
            {L"Prison",L"监狱",L"監獄",L"刑務所"},
            {L"Palace",L"公邸",L"公邸",L"公邸"},
            {L"Training facility",L"军事训练所",L"軍事訓練所",L"訓練所"},
            {L"Private residence",L"私邸",L"私邸",L"私邸"},
            {L"Airport",L"机场",L"機場",L"空港"},
            {L"Aircraft",L"机舱",L"機艙",L"機内"},
            {L"Antarctic base",L"南极基地",L"南極基地",L"南極基地"},
            {L"Ruins and caverns",L"训练所废墟与洞窟",L"訓練所廢墟與洞窟",L"訓練所跡と洞窟"},
            {L"Airport",L"机场",L"機場",L"空港"},
            {L"Hangar and base",L"机库与基地",L"機庫與基地",L"格納庫と基地"},
            {L"Mansion and laboratory",L"洋馆与研究所",L"洋館與研究所",L"洋館と研究所"},
            {L"Story scenes",L"剧情场景",L"劇情場景",L"イベント"},
            {L"Main course",L"主路线",L"主路線",L"メインルート"},
            {L"Final battle",L"角色决战",L"角色決戰",L"最終戦"},
            {L"Side and extra rooms",L"支路与附加房间",L"支路與附加房間",L"分岐とその他"}
        };
        return area<std::size(areas)?areas[area].get():L"";
    }
    static size_t travel_ordinal(const std::vector<unsigned> &list,unsigned index) {
        const auto *route=recvx_room_route(index);
        for(size_t n=0;n<list.size();++n) {
            const auto *other=recvx_room_route(list[n]);
            if(other->area==route->area && other->rank==route->rank)return n;
        }
        return 0;
    }
    void travel_select(unsigned index) {
        const auto &e=*recvx_room_directory_entry(index);
        const auto &route=*recvx_room_route(index);
        travel_index_=index;travel_pos_=route.preferred;travel_neighbor_=0;
        travel_areas_.clear();travel_rooms_.clear();travel_cases_.clear();travel_links_.clear();
        for(unsigned i=0;i<recvx_room_directory_count();++i) {
            const auto &candidate=*recvx_room_directory_entry(i);
            if(candidate.chapter!=e.chapter || !recvx_monitor_travel_destination(i))continue;
            const auto &other=*recvx_room_route(i);
            // Every stage/room has a case zero. Subsequent cases get their
            // own selector and never duplicate a room in the main list.
            if(!candidate.room_case) {
                const auto first=std::find_if(travel_areas_.begin(),travel_areas_.end(),[&](unsigned n){
                    return recvx_room_route(n)->area==other.area;
                });
                if(first==travel_areas_.end())travel_areas_.push_back(i);
                else if(other.rank<recvx_room_route(*first)->rank)*first=i;
            }
            if(other.area!=route.area)continue;
            if(!candidate.room_case)travel_rooms_.push_back(i);
            if(other.rank==route.rank)travel_cases_.push_back(i);
        }
        std::sort(travel_areas_.begin(),travel_areas_.end(),[](unsigned x,unsigned y){
            return recvx_room_route(x)->area<recvx_room_route(y)->area;
        });
        std::sort(travel_rooms_.begin(),travel_rooms_.end(),[](unsigned x,unsigned y){
            return recvx_room_route(x)->rank<recvx_room_route(y)->rank;
        });
        for(unsigned i=0;i<route.links;++i) {
            const auto *edge=recvx_room_link(route.first_link+i);
            if(edge && recvx_monitor_travel_destination(edge->target))travel_links_.push_back(edge);
        }
    }
    void travel_sync_current() {
        const auto *view=recvx_monitor_room_resource();
        if(!view || !view->text_archive_entry || view->text_archive_entry>recvx_room_directory_count())return;
        travel_generation_=recvx_monitor_room_generation();
        const unsigned index=view->text_archive_entry-1u;
        if(!recvx_monitor_travel_destination(index)) {
            // The Battle table starts with selection. Never seed the picker
            // with that backdrop, even while the session is handing over.
            const int first=recvx_room_directory_find(5u,52u,0u);
            if(first>=0 && recvx_monitor_travel_destination(unsigned(first)))travel_select(unsigned(first));
            else travel_generation_=0;
            return;
        }
        travel_select(index);
        const unsigned pos=uint8_t(sys->pos_no);
        if(pos<recvx_room_route(travel_index_)->positions)travel_pos_=pos;
    }
    bool travel_destination_available() const {
        return travel_page_available() && travel_generation_ && travel_generation_==recvx_monitor_room_generation() &&
            recvx_monitor_travel_destination(travel_index_) &&
            travel_pos_<recvx_room_route(travel_index_)->positions &&
            (sys->gm_mode!=3 || (sys->rom_no!=50 && recvx_monitor_battle_view()>=0));
    }
    int travel_input(bool up,bool down,bool left,bool right,bool confirm) {
        if(up || down) {
            row_=cycle(row_,travel_action+1,down);
            return RECVX_OPTIONS_MOVE;
        }
        if(confirm && row_==travel_action) {
            if(!travel_destination_available())return RECVX_OPTIONS_BACK;
            if(!armed_) {armed_=true;return RECVX_OPTIONS_ACCEPT;}
            armed_=false;requested_=Session::Travel;
            const int reply=finish();
            return reply==RECVX_OPTIONS_LEAVE?RECVX_OPTIONS_SAVED:reply;
        }
        if(confirm && row_==travel_link && !travel_links_.empty()) {
            const auto edge=*travel_links_[travel_neighbor_];
            travel_select(recvx_monitor_travel_suggest(edge.target,edge.position));
            if(edge.position<recvx_room_route(travel_index_)->positions)travel_pos_=edge.position;
            row_=travel_room;
            return RECVX_OPTIONS_ACCEPT;
        }
        if(confirm) {row_=cycle(row_,travel_action+1,true);return RECVX_OPTIONS_MOVE;}
        if(!left && !right)return RECVX_OPTIONS_STAY;
        const auto &e=*recvx_room_directory_entry(travel_index_);
        const auto &route=*recvx_room_route(travel_index_);
        if(row_==travel_chapter && e.chapter!=5u) {
            const unsigned next=unsigned(cycle(e.chapter,5,right));
            unsigned first=0,count=0;
            if(recvx_room_chapter_span(next,&first,&count)) {
                travel_select(first);
                if(!travel_areas_.empty())travel_select(travel_areas_.front());
            }
        } else if(row_==travel_area && travel_areas_.size()>1) {
            const auto it=std::find_if(travel_areas_.begin(),travel_areas_.end(),[&](unsigned i){
                return recvx_room_route(i)->area==route.area;
            });
            travel_select(travel_areas_[cycle(size_t(it-travel_areas_.begin()),travel_areas_.size(),right)]);
        } else if(row_==travel_room && travel_rooms_.size()>1) {
            const unsigned target=travel_rooms_[cycle(travel_ordinal(travel_rooms_,travel_index_),travel_rooms_.size(),right)];
            const unsigned suggested=recvx_monitor_travel_suggest(target,1u);
            travel_select(suggested);
            if(suggested!=target)travel_pos_=1u;
        } else if(row_==travel_case && travel_cases_.size()>1) {
            const auto it=std::find(travel_cases_.begin(),travel_cases_.end(),travel_index_);
            travel_select(travel_cases_[cycle(size_t(it-travel_cases_.begin()),travel_cases_.size(),right)]);
        } else if(row_==travel_entry && route.positions>1) {
            travel_pos_=unsigned(cycle(travel_pos_,route.positions,right));
        } else if(row_==travel_link && travel_links_.size()>1) {
            travel_neighbor_=cycle(travel_neighbor_,travel_links_.size(),right);
        } else return RECVX_OPTIONS_STAY;
        return RECVX_OPTIONS_MOVE;
    }

    bool release_travel(recvx::QuadRenderer &renderer) {
        if(renderer.texture_available(travel_view_slot) && !renderer.release_texture(travel_view_slot))
            return false;
        travel_view_index_=~0u;
        travel_caption_index_=~0u;
        travel_captions_.clear();
        return !renderer.texture_available(travel_slot) || renderer.release_texture(travel_slot);
    }
    bool travel_picture(unsigned white,const RecvxRoomDirectoryEntry &entry) {
        // Retain only the selected view. A missing image cannot borrow a
        // previous room's pixels or make a location eligible for travel.
        if(travel_view_index_!=travel_index_ || travel_view_pos_!=travel_pos_ ||
           (!travel_view_missing_ && !renderer_.texture_available(travel_view_slot))) {
            if(renderer_.texture_available(travel_view_slot) &&
               !renderer_.release_texture(travel_view_slot))return false;
            recvx::art::Image image;
            travel_view_missing_=!recvx::art::travel_view(entry.stage,entry.room,entry.room_case,
                                                         travel_pos_,image);
            if(!travel_view_missing_ && !renderer_.texture_slot(travel_view_slot,image.width,
                image.height,image.bytes.data(),image.bytes.size()))return false;
            travel_view_index_=travel_index_;
            travel_view_pos_=travel_pos_;
        }
        if(!travel_view_missing_) {
            const recvx::Quad scene={198,231,406,387,0,0,1,1,{1,1,1,1}};
            if(!renderer_.select_texture(travel_view_slot) || !renderer_.draw(scene,true,true) ||
               !renderer_.select_texture(white))return false;
        }
        if(!renderer_.texture_available(travel_slot)) {
            recvx::art::Image image;
            if(!recvx::art::travel_banners(image))return true;
            if(!renderer_.texture_slot(travel_slot,image.width,image.height,
                image.bytes.data(),image.bytes.size()))return false;
        }
        const float top=float(entry.chapter*148u);
        const recvx::Quad card={414,231,604,266,0,(top+0.5f)/888.f,1,(top+147.5f)/888.f,{1,1,1,1}};
        return renderer_.select_texture(travel_slot) && renderer_.draw(card,true,true) &&
               renderer_.select_texture(white);
    }
    // Only English room names can change size. Measure with the same
    // face and density as the panel, once per room or font change. Reserve two
    // lines for the caption, but keep the interactive selector on one row.
    std::vector<RecvxUiLine> travel_captions_;
    unsigned travel_caption_index_=~0u,travel_room_pixels_=14;
    float travel_caption_density_=0;
    uint64_t travel_caption_revision_=0;
    RecvxUiLanguage travel_caption_language_=RecvxUiLanguage::Automatic;
    bool travel_captions(const RecvxRoomDirectoryEntry &entry,const RecvxRoomRoute &route,
                         const RecvxUiLine &room) {
        const auto language=recvx_ui_language();
        const auto revision=recvx_ui_font_revision();
        const float density=(std::min)(renderer_.ui_pixel_density(),4096.f/640.f);
        if(travel_caption_index_==travel_index_ && travel_caption_density_==density &&
           travel_caption_revision_==revision && travel_caption_language_==language)return true;
        const bool named=*entry.name_ja!=0;
        const auto jp=named?travel_utf8(entry.name_ja):L"* "+travel_utf8(route.extra_ja);
        const auto en=named?travel_utf8(entry.name_en):L"* "+travel_utf8(route.extra_en);
        travel_caption_index_=~0u;
        travel_captions_.clear();
        recvx::menu::label(travel_captions_,jp,414,266,190,22,13,recvx::menu::teal,true,RecvxMenuRole::Body);
        travel_captions_.back().language=RecvxUiLanguage::Japanese;
        RecvxUiLine caption{en,414,288,190,36,13,recvx::menu::ink,true};
        recvx_ui_menu_style(caption,RecvxMenuRole::Body);
        caption.language=RecvxUiLanguage::English;
        caption.decorated=false;
        std::vector<RecvxUiLine> wrapped;
        const auto measure=[&](RecvxUiLine line) {
            // A wrap is a sizing decision, not an overflow of the final box.
            line.height=1024;
            wrapped.clear();
            return recvx_ui_paragraph(line,line.text.size(),density,wrapped,0,2,0,false,
                                      RecvxUiParagraphFlow::Caption) && !wrapped.empty();
        };
        travel_room_pixels_=room.pixels;
        if(language!=RecvxUiLanguage::Chinese && language!=RecvxUiLanguage::TraditionalChinese &&
           language!=RecvxUiLanguage::Japanese) {
            auto selector=room;
            while(selector.pixels>12u) {
                if(!measure(selector))return false;
                if(wrapped.size()==1u)break;
                --selector.pixels;
            }
            travel_room_pixels_=selector.pixels;
        }
        if(!measure(caption))return false;
        if(wrapped.size()>1u) {
            caption.pixels=12;
            if(!measure(caption))return false;
        }
        if(wrapped.size()==2u) {
            travel_captions_.insert(travel_captions_.end(),wrapped.begin(),wrapped.end());
        } else {
            // Preserve the original single run for short names or custom
            // fonts that need the panel's last-resort horizontal fitting.
            travel_captions_.push_back(std::move(caption));
        }
        travel_caption_index_=travel_index_;
        travel_caption_density_=density;
        travel_caption_revision_=revision;
        travel_caption_language_=language;
        return true;
    }
    template<class Box,class Text>
    bool travel_draw(unsigned white,Box &&box,Text &&label,std::vector<RecvxUiLine> &lines,const Label *&hint) {
        using recvx::menu::gold;
        using recvx::menu::ink;
        using recvx::menu::muted;
        static const Label fields[]={
            {L"Chapter",L"篇章",L"篇章",L"チャプター"},
            {L"Area",L"区域",L"區域",L"エリア"},
            {L"Room",L"房间",L"房間",L"部屋"},
            {L"Variant",L"变体",L"變體",L"差分"},
            {L"Entrance",L"入口",L"入口",L"入口"},
            {L"Links",L"候选连接",L"候選連接",L"接続候補"}
        };
        static const Label browse{L"Travel keeps your current character and story flags.",
            L"保留当前角色和剧情进度，跨篇章可能触发不同事件。",
            L"保留目前角色與劇情進度，跨篇章可能觸發不同事件。",
            L"現在のキャラクターと進行状況を引き継ぎます。"};
        static const Label follow{L"OK previews a link. Map axes show direction where known. Doors may be locked.",
            L"确认可预览相邻房间。X/Z 表示原图方位，实际通行取决于剧情。",
            L"確認可預覽相鄰房間。X/Z 表示原圖方位，實際通行取決於劇情。",
            L"決定で移動先を表示。X/Z は地図の向きです。通行には条件があります。"};
        static const Label practice{L"Travel keeps autosave settings. Rewards and scores are disabled.",
            L"穿越沿用自动存档设置。本局不计奖励和成绩，建议先手动存档。",
            L"穿越沿用自動存檔設定。本局不計獎勵和成績，建議先手動存檔。",
            L"自動保存は設定どおりです。報酬、記録は無効です。"};
        static const Label battle{L"Practice only. No records or unlocks until character selection.",
            L"穿越后本轮仅供练习，不计成绩和解锁。重新选角后恢复。",
            L"穿越後本輪僅供練習，不計成績和解鎖。重新選角後恢復。",
            L"移動後は練習扱いです。再選択まで記録、特典は無効です。"};
        const auto &e=*recvx_room_directory_entry(travel_index_);
        const auto &route=*recvx_room_route(travel_index_);
        const auto &ch=*recvx_room_chapter(e.chapter);
        const std::wstring chapter_name=recvx_host_localized(travel_utf8(ch.name_en).c_str(),
            travel_utf8(ch.name_zh).c_str(),travel_utf8(ch.name_ja).c_str());
        const auto number=[](size_t i,size_t count) {
            return std::to_wstring(i+1)+L"/"+std::to_wstring(count);
        };
        std::wstring connection=L"—";
        if(!travel_links_.empty()) {
            const auto &edge=*travel_links_[travel_neighbor_];
            connection=number(travel_neighbor_,travel_links_.size())+L"   "+travel_rm(edge.target);
            if(recvx_room_route(edge.target)->positions)connection+=L"   POS "+std::to_wstring(edge.position);
            if(edge.dx)connection+=edge.dx>0?L"  +X":L"  -X";
            if(edge.dz)connection+=edge.dz>0?L"  +Z":L"  -Z";
        }
        const std::wstring values[]={
            chapter_name,travel_area_name(route.area),
            travel_name(travel_index_),
            L"CASE "+std::to_wstring(e.room_case)+L"     "+number(
                size_t(std::find(travel_cases_.begin(),travel_cases_.end(),travel_index_)-travel_cases_.begin()),
                travel_cases_.size()),
            route.positions?L"POS "+std::to_wstring(travel_pos_)+L"     "+number(travel_pos_,route.positions):L"—",
            connection
        };
        const bool adjustable[]={e.chapter!=5u,travel_areas_.size()>1,travel_rooms_.size()>1,
            travel_cases_.size()>1,route.positions>1,travel_links_.size()>1};
        for(size_t i=0;i<travel_action;++i) {
            const int y=travel_top+int(i)*travel_step;
            const bool active=focus_==Focus::Rows && row_==i;
            if(active && !box(197,y,407,travel_step-1,0xff345052u))return false;
            option_field(lines,fields[i].get(),86,y,travel_step,active);
            option_text(lines,values[i],317,y,260,travel_step,14,active?gold:muted,true);
            if(i==travel_room) {
                if(!travel_captions(e,route,lines.back()))return false;
                lines.back().pixels=travel_room_pixels_;
            }
            if(adjustable[i] && !option_arrows(box,label,travel_left,y,travel_step,active))return false;
        }
        if(!box(197,230,210,158,0xff78694fu) || !box(198,231,208,156,0xff15232bu) ||
           !travel_picture(white,e))return false;
        if(travel_view_missing_) {
            const Label missing{L"Preview unavailable",L"暂无预览图",L"暫無預覽圖",L"プレビューなし"};
            recvx::menu::label(lines,missing.get(),202,294,200,30,13,muted,true,RecvxMenuRole::Body);
        }
        lines.insert(lines.end(),travel_captions_.begin(),travel_captions_.end());
        const auto *view=recvx_monitor_room_resource();
        if(view && view->text_archive_entry) {
            const auto here=Label{L"Here",L"当前位置",L"目前位置",L"現在地"}.get();
            recvx::menu::label(lines,std::wstring(here)+L"   "+travel_rm(view->text_archive_entry-1u),
                               414,326,190,22,13,muted,true,RecvxMenuRole::Body);
        }
        const bool active=focus_==Focus::Rows && row_==travel_action;
        const bool allowed=travel_destination_available();
        const Label go{L"Travel",L"穿越到此房间",L"穿越到此房間",L"この部屋に移動"};
        const Label again{L"Confirm again",L"再次确认穿越",L"再次確認穿越",L"もう一度決定"};
        const Label locked{L"Unavailable",L"当前不可穿越",L"目前不可穿越",L"現在移動できません"};
        const Label no_entry{L"No original entrance",L"无原始入口",L"無原始入口",L"入口データなし"};
        const auto &button=!route.positions?no_entry:!allowed?locked:armed_?again:go;
        if(!box(travel_button_x,travel_button_y,travel_button_w,travel_button_h,
                allowed && active?0xff745731u:0xff263a41u))return false;
        label(std::wstring(button.get())+L"  "+travel_rm(travel_index_),travel_button_x+3,
              travel_button_y,travel_button_w-6,travel_button_h,18,
              !allowed?muted:active?gold:ink,true);
        hint=active?(e.chapter==5u?&battle:&practice):focus_==Focus::Rows && row_==travel_link?
            &follow:e.chapter==5u?&battle:&browse;
        return true;
    }
