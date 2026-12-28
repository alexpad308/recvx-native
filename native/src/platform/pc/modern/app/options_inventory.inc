    // The only mutable inventory here is an Options draft. A stable ItemSort
    // moves whole records, including their flags and both halves of a wide icon.
    enum class BagFocus { Category, Catalog, Grid, Amount, Actions };
    enum BagAction : unsigned { BagAdd, BagReplace, BagDelete, BagEquip, BagReset, BagApply, BagActions };
    static constexpr unsigned bag_rows=8;
    struct BagEditor {
        RecvxBagSnapshot live{};
        std::array<uint32_t,12> original{},words{};
        BagFocus focus=BagFocus::Category;
        unsigned category=0, index=0, selected=2, action=BagAdd;
        std::vector<unsigned> catalog;
        bool changed() const {
            return live.generation && words!=original;
        }
    } bag_;
    unsigned bag_wait_=0;
    bool bag_missing_[3]={};
    static constexpr Label bag_categories[]={
        {L"All items",L"全部道具",L"全部道具",L"すべて",SettingText::Count},
        {L"Weapons",L"武器",L"武器",L"武器",SettingText::Count},
        {L"Ammunition",L"弹药",L"彈藥",L"弾薬",SettingText::Count},
        {L"Herbs & healing",L"药草与治疗",L"藥草與治療",L"ハーブ・回復",SettingText::Count},
        {L"Key items",L"关键物品",L"關鍵物品",L"キーアイテム",SettingText::Count},
        {L"Special items",L"特殊道具",L"特殊道具",L"特殊アイテム",SettingText::Count}
    };
    static unsigned bag_id(unsigned word) {return (word>>16)&255u;}
    static unsigned bag_type(unsigned word) {
        size_t count=0;
        const auto *types=recvx_ps2_us_inventory_item_types(&count);
        return bag_id(word)<count?types[bag_id(word)]:0u;
    }
    static unsigned bag_span(unsigned word) {return (bag_type(word)&0x100u)?2u:1u;}
    static unsigned bag_category(unsigned word) {
        const unsigned id=bag_id(word),type=bag_type(word);
        if(id==55u || id==145u)return 5;
        if(type&1u)return 1;
        if((type&2u) || id==35u || id==130u)return 2;
        if(type&8u)return 3;
        if(!(type&64u) || id==50u || id==138u)return 5;
        return 4;
    }
    static std::wstring bag_name(unsigned word) {
        if(!word)return QuickWeapons::name(0);
        if(RECVX_AXE_WORD(word))return recvx_game_item_label(8u,true);
        const unsigned id=bag_id(word);
        unsigned name_id=id;
        if(id==72u && (word&0x80000000u))name_id=158;
        if(id==82u && !(word&255u))name_id=149;
        if(id==145u)name_id=159;
        auto name=recvx_game_item_label(name_id);
        if(id==5u || (name.empty() && QuickWeapons::known(id)))name=QuickWeapons::name(id);
        if(id==131u && name.find(L"EX")==std::wstring::npos)name+=L" EX";
        if(name.empty())name=L"#"+std::to_wstring(name_id);
        // The catalog uses a single name for all six herb recipes.
        if(id>=24u && id<=29u) {
            static constexpr const wchar_t *mix[]={L"GG",L"GR",L"GB",L"GGB",L"GGG",L"GRB"};
            name+=L" · ";
            name+=mix[id-24u];
        }
        unsigned ammo=0;
        if(id==6u) {
            switch((word>>16)&0x7000u) {
            case 0x1000:ammo=16;break;
            case 0x2000:ammo=17;break;
            case 0x4000:ammo=37;break;
            }
        } else if(id==7u && (word&0x20000000u))ammo=36;
        if(ammo) {
            auto suffix=recvx_game_item_label(ammo);
            if(suffix.empty())suffix=L"#"+std::to_wstring(ammo);
            name=suffix+L" · "+name;
        }
        if(word&0x08000000u)name=std::wstring(QuickWeapons::infinite_label())+L" "+name;
        return name;
    }
    void bag_catalog() {
        auto &b=bag_;
        b.catalog.clear();
        b.index=0;
        auto add=[&](unsigned key) {
            const unsigned word=recvx_bag_default(key,b.live.mode);
            if(word && (!b.category || b.category==bag_category(word)))b.catalog.push_back(word);
        };
        for(unsigned id=1;id<=145;++id) {
            add(id);
            if(id==6u) {add(0x1006);add(0x2006);add(0x4006);}
            if(id==7u) {add(0x2007);add(0x2807);}
            if(id==8u)add(RECVX_AXE_TYPE);
            add(id|0x800u); // Only source-authored infinite presets are listed.
            if(id==72u)add(0x8048);
            if(id==82u && (!b.category || b.category==bag_category(id<<16)))b.catalog.push_back(82u<<16);
        }
    }
    static unsigned bag_rank(const std::array<uint32_t,12> &next,unsigned n) {
        // Rank by width then original position, never by matching a duplicate ID.
        if(n<2u)return n;
        unsigned result=2;
        for(unsigned j=2;j<12;++j)if(next[j] &&
            (bag_span(next[j])>bag_span(next[n]) ||
             (bag_span(next[j])==bag_span(next[n]) && j<n)))++result;
        return result;
    }
    static bool bag_sort(std::array<uint32_t,12> &words) {
        words[0]=bag_rank(words,words[0]);
        unsigned boundary=0;
        return !recvx_ps2_us_inventory_sort(words.data(),words.size(),0,words.data(),&boundary);
    }
    void bag_sync() {
        RecvxBagSnapshot live{};
        if(!recvx_monitor_bag_snapshot(&live)) {
            bag_={};
            armed_=false;
            return;
        }
        if(!std::memcmp(&live,&bag_.live,sizeof(live)))return;
        const bool stale=bag_.changed();
        bag_={};
        bag_.live=live;
        std::copy_n(live.words,12,bag_.words.begin());
        // A fresh loadout can still be in source insertion order. Keep
        // the exact live bytes for the commit check, sort only the view.
        if(!bag_sort(bag_.words)) {bag_={};armed_=false;return;}
        bag_.original=bag_.words;
        bag_.selected=bag_.words[0]?bag_.words[0]:2u;
        bag_catalog();
        armed_=false;
        if(stale)message_=Label{L"Inventory changed. Draft reset.",L"道具栏已变化，草稿已重置",L"道具欄已變化，草稿已重設",L"所持品が変わったため再読み込みしました"}.get();
    }
    static unsigned bag_used(const std::array<uint32_t,12> &words) {
        unsigned used=0;
        for(unsigned i=2;i<12;++i)if(words[i])used+=bag_span(words[i]);
        return used;
    }
    // Display cell zero denotes the separate standard item. The ordinary
    // grid has two columns and skips the second half of each wide item.
    unsigned bag_record(unsigned cell) const {
        if(!cell)return 1;
        unsigned pos=1;
        for(unsigned i=2;i<12;++i) {
            pos+=bag_span(bag_.words[i]);
            if(cell<pos)return i;
        }
        return 1;
    }
    unsigned bag_cell() const {
        unsigned cell=bag_.selected>1?1u:0u;
        for(unsigned i=2;i<bag_.selected;++i)cell+=bag_span(bag_.words[i]);
        return cell;
    }
    static bool bag_fixed(unsigned id) {return id==50u || id==55u || id==138u;}
    bool bag_place(bool append,bool remove) {
        auto &b=bag_;
        auto next=b.words;
        const unsigned word=remove?0u:b.catalog[b.index];
        if(RECVX_AXE_WORD(word) && !recvx::art::axe_mesh()) {
            message_=Label{L"Great Axe model unavailable.",L"缺少巨斧模型，无法添加。",L"缺少巨斧模型，無法新增。",L"大斧のモデルがありません。"}.get();
            return false;
        }
        unsigned at=b.selected;
        if(append) {
            at=bag_fixed(bag_id(word)) && (!next[1] || bag_id(word)==55u)?1u:2u;
            if(at==2u)while(at<12 && next[at])++at;
        }
        if(at==1u && word && !bag_fixed(bag_id(word))) {
            message_=Label{L"Special slot only accepts the lighter, lockpick or photo.",
                L"专用格仅可放打火机、开锁器或全家福。",L"專用格僅可放打火機、開鎖器或全家福。",L"専用枠にはライター、キーピック、写真のみ入ります。"}.get();
            return false;
        }
        if(word && ((bag_id(word)==55u && at!=1u) || (append && at==1u && next[1]))) {
            message_=Label{L"Select the special slot and use Replace.",L"请选择专用格并使用替换。",L"請選擇專用格並使用替換。",L"専用枠を選んで入れ替えてください。"}.get();
            return false;
        }
        if(at<12)next[at]=word;
        if(at>=12 || bag_used(next)>b.live.capacity) {
            message_=Label{L"Not enough space. Wide items need two cells.",L"空间不足，双格道具需要两个空位。",L"空間不足，雙格道具需要兩個空位。",L"空きが足りません。大型武器には２枠必要です。"}.get();
            return false;
        }
        if(next[0]==at && !(bag_type(word)&1u))next[0]=0;
        const unsigned old_cell=bag_cell();
        const unsigned placed=remove?0u:bag_rank(next,at);
        if(!bag_sort(next))return false;
        b.words=next;
        b.selected=remove?bag_record(old_cell):placed;
        return true;
    }
    unsigned bag_max() const {
        const unsigned word=bag_.words[bag_.selected],id=bag_id(word);
        const unsigned limit=recvx_bag_limit(word>>16,bag_.live.mode);
        return limit>1u || id==1u || id==82u?limit:0u;
    }
    void bag_amount(int step) {
        const unsigned limit=bag_max();
        if(!limit)return;
        auto &word=bag_.words[bag_.selected];
        const int low=(bag_type(word)&1u) || bag_id(word)==82u?0:1;
        const int amount=std::clamp(int(word&65535u)+step,low,int(limit));
        word=(word&0xffff0000u)|unsigned(amount);
    }
    bool bag_enabled(unsigned action) const {
        const unsigned word=bag_.words[bag_.selected];
        if(action==BagDelete)return word!=0;
        if(action==BagEquip)return (bag_type(word)&1u)!=0;
        if(action==BagApply || action==BagReset)return bag_.changed();
        return true;
    }
    int bag_execute() {
        auto &b=bag_;
        if(!bag_enabled(b.action)) {armed_=false;return RECVX_OPTIONS_BACK;}
        switch(b.action) {
        case BagApply: {
            if(!armed_) {armed_=true;return RECVX_OPTIONS_ACCEPT;}
            armed_=false;
            requested_=Session::Inventory;
            const int reply=finish();
            return reply==RECVX_OPTIONS_LEAVE?RECVX_OPTIONS_SAVED:reply;
        }
        case BagReset:
            b.words=b.original;
            b.selected=b.words[0]?b.words[0]:2u;
            break;
        case BagEquip:b.words[0]=b.words[0]==b.selected?0u:b.selected;break;
        default:
            if(!bag_place(b.action==BagAdd,b.action==BagDelete))return RECVX_OPTIONS_BACK;
            break;
        }
        return RECVX_OPTIONS_ACCEPT;
    }

    void bag_turn(bool forward) {
        if(!bag_.catalog.empty())bag_.index=unsigned(cycle(bag_.index,bag_.catalog.size(),forward));
    }
    int bag_input(bool up,bool down,bool left,bool right,bool confirm) {
        auto &b=bag_;
        if(!b.live.generation || b.catalog.empty())return RECVX_OPTIONS_BACK;
        if(b.focus!=BagFocus::Actions || b.action!=BagApply || !confirm)armed_=false;
        switch(b.focus) {
        case BagFocus::Category:
            if(left || right) {
                b.category=unsigned(cycle(b.category,std::size(bag_categories),right));
                bag_catalog();
            } else b.focus=up?BagFocus::Actions:BagFocus::Catalog;
            break;
        case BagFocus::Catalog:
            if(left)b.focus=BagFocus::Category;
            else if(right)b.focus=BagFocus::Grid;
            else if(confirm) {b.focus=BagFocus::Actions;b.action=BagAdd;}
            else bag_turn(down);
            break;
        case BagFocus::Grid: {
            const unsigned cell=bag_cell();
            if(confirm) {
                b.focus=BagFocus::Actions;
                b.action=b.words[b.selected]?BagReplace:BagAdd;
            } else if(up) {
                if(!cell)b.focus=BagFocus::Category;
                else b.selected=bag_record(cell<=2?0:cell-2);
            } else if(down) {
                if(cell+2>b.live.capacity)b.focus=bag_max()?BagFocus::Amount:BagFocus::Actions;
                else b.selected=bag_record(cell?cell+2:1);
            } else if(left) {
                if(!cell || (cell&1u))b.focus=BagFocus::Catalog;
                else b.selected=bag_record(cell-1);
            } else if(cell && (cell&1u) && bag_span(b.words[b.selected])==1u)
                b.selected=bag_record(cell+1);
            else b.focus=bag_max()?BagFocus::Amount:BagFocus::Actions;
            break;
        }
        case BagFocus::Amount:
            if(confirm)bag_amount(999);
            else if(left || right)bag_amount(right?1:-1);
            else b.focus=up?BagFocus::Grid:BagFocus::Actions;
            break;
        case BagFocus::Actions:
            if(confirm)return bag_execute();
            if(left || right)b.action=unsigned(cycle(b.action,BagActions,right));
            else b.focus=up?(bag_max()?BagFocus::Amount:BagFocus::Grid):BagFocus::Catalog;
            break;
        }
        return RECVX_OPTIONS_MOVE;
    }
    static constexpr int bag_left=198,bag_right=412,bag_top=143,bag_height=32;
    static constexpr int bag_list_top=116,bag_line=25,bag_button_y=354;
    static constexpr int bag_edges[]={412,441,477,539,571,603};
    int bag_pointer() {
        auto &b=bag_;
        if(!b.live.generation || b.catalog.empty())return RECVX_OPTIONS_STAY;
        const int x=pointer_x_,y=pointer_y_;
        message_=nullptr;
        focus_=Focus::Rows;
        if(!wheel_ && y>=bag_button_y && y<bag_button_y+32 && x>=bag_left && x<bag_left+68*int(BagActions) &&
           (x-bag_left)%68<64) {
            const unsigned i=unsigned(x-bag_left)/68u;
            if(b.focus!=BagFocus::Actions || b.action!=i)armed_=false;
            b.focus=BagFocus::Actions;
            b.action=i;
            return bag_execute();
        }
        armed_=false;
        if(x>=bag_left && x<bag_left+201) {
            if(y>=88 && y<113) {
                b.focus=BagFocus::Category;
                const bool forward=wheel_?wheel_<0:x>=300;
                return bag_input(false,false,!forward,forward,false);
            }
            if(!wheel_ && !((y>=bag_list_top && y<316 && (y-bag_list_top)%bag_line<24) ||
                            (y>=320 && y<346)))return RECVX_OPTIONS_STAY;
            b.focus=BagFocus::Catalog;
            if(wheel_)bag_turn(wheel_<0);
            else if(y>=320 && y<346) {
                const unsigned pages_count=(unsigned(b.catalog.size())+bag_rows-1)/bag_rows;
                b.index=unsigned(cycle(b.index/bag_rows,pages_count,x>=300))*bag_rows;
            } else if(y<316) {
                const unsigned index=b.index/bag_rows*bag_rows+unsigned(y-bag_list_top)/bag_line;
                if(index<b.catalog.size())b.index=index;
            }
        } else if(x<bag_right || x>=601)return RECVX_OPTIONS_STAY;
        else if(y>=325 && y<346 && bag_max()) {
            b.focus=BagFocus::Amount;
            if(wheel_)bag_amount(wheel_>0?1:-1);
            else {
                constexpr int changes[]={-10,-1,999,1,10};
                for(unsigned i=0;i<std::size(changes);++i)
                    if(x>=bag_edges[i] && x<bag_edges[i+1]-2)bag_amount(changes[i]);
            }
        } else if(y>=111 && y<bag_top+int(b.live.capacity/2)*bag_height) {
            if((y-111)%bag_height>=30)return RECVX_OPTIONS_STAY;
            const unsigned cell=y<bag_top?0u:1u+2u*unsigned((y-bag_top)/bag_height)+unsigned(x>=508);
            const unsigned record=bag_record(cell);
            if(cell && bag_span(b.words[record])==1u && x>=505 && x<508)return RECVX_OPTIONS_STAY;
            b.focus=BagFocus::Grid;
            if(wheel_)return bag_input(wheel_>0,wheel_<0,false,false,false);
            b.selected=record;
        }
        return RECVX_OPTIONS_MOVE;
    }
    bool release_bag(recvx::QuadRenderer &renderer) {
        for(unsigned i=0;i<3;++i) {
            const unsigned texture=recvx::QuadRenderer::bag_sheet_slot+i;
            if(renderer.texture_available(texture) && !renderer.release_texture(texture))return false;
            bag_missing_[i]=false;
        }
        return true;
    }
    bool bag_picture(unsigned white,unsigned word,int x,int y,int w,int h,bool *missing=nullptr) {
        RecvxInventoryIcon icon{};
        if(recvx_ps2_us_inventory_icon(uint16_t(bag_id(word)),&icon))return false;
        const unsigned page=RECVX_AXE_WORD(word)?2u:icon.texture_slot==3u?1u:0u;
        const unsigned texture=recvx::QuadRenderer::bag_sheet_slot+page;
        // The axe uses a transparent foreground over the standard empty well.
        if(page==2u && !bag_picture(white,0,x,y,w,h))return false;
        if(!bag_missing_[page] && !renderer_.texture_available(texture)) {
            recvx::art::Image image;
            const bool loaded=page==2u?recvx::art::axe_icon(image):recvx::art::weapon_sheet(page==1u,image);
            if(!loaded)bag_missing_[page]=true;
            else if(!renderer_.texture_slot(texture,image.width,image.height,
                    image.bytes.data(),image.bytes.size()))return false;
        }
        if(missing)*missing=bag_missing_[page];
        if(bag_missing_[page])return true;
        const float u=page==2u?0.f:float(icon.atlas_u)/256.f;
        const float v=page==2u?0.f:float(icon.atlas_v)/256.f;
        const float du=page==2u?1.f:float(icon.width)/256.f;
        const float dv=page==2u?1.f:float(icon.height)/256.f;
        const recvx::Quad quad={float(x),float(y),float(x+w),float(y+h),u,v,u+du,v+dv,{1,1,1,1}};
        return renderer_.select_texture(texture) && renderer_.draw(quad,true,true) && renderer_.select_texture(white);
    }
    std::wstring bag_quantity(unsigned word) const {
        const unsigned id=bag_id(word);
        if(!id || id==8u || id==55u)return {};
        if(state_.keyboard.infinite_healing && recvx_inventory_recovery_item(id))return QuickWeapons::infinite_label();
        if((word&0x08000000u) || (state_.keyboard.infinite_ammo && (bag_type(word)&1u)))return QuickWeapons::infinite_label();
        if(!(bag_type(word)&0x1800u))return {};
        RecvxInventoryQuantity value{};
        if(recvx_ps2_us_inventory_quantity_for_item(word,&value))return L"?";
        std::wstring result;
        for(unsigned j=0;j<value.count;++j) {
            const unsigned digit=value.glyphs[j];
            if(digit==11u)result+=QuickWeapons::infinite_label();
            else result+=digit==10u?L'%':wchar_t(L'0'+digit);
        }
        return result;
    }
    template<class Box,class Text>
    bool bag_draw(unsigned white,Box &&box,Text &&label,const Label *&hint) {
        using recvx::menu::gold;
        using recvx::menu::ink;
        using recvx::menu::teal;
        using recvx::menu::muted;
        static const Label browse{L"Choose a category and item. OK opens actions. Right selects a slot.",
            L"左右切换分类，上下选道具。确认打开操作，向右选择背包格。",L"左右切換分類，上下選道具。確認開啟操作，向右選擇背包格。",L"左右で分類、上下で選択。決定で操作、右で所持品へ。"};
        static const Label edit{L"Adjust with left/right or the wheel. OK or click the number to fill.",
            L"左右或滚轮调整数量，确认或点击数字补满。",L"左右或滾輪調整數量，確認或點擊數字補滿。",L"左右またはホイールで調整。決定または数字をクリックで最大。"};
        static const Label draft{L"Draft only. Apply to keep changes. Leaving Options discards the draft.",
            L"当前为预览。选择「应用」写入，直接退出设置会放弃修改。",L"目前為預覽。選擇「套用」寫入，直接退出設定會放棄修改。",L"適用で反映。設定を閉じると未適用の変更は破棄されます。"};
        static const Label story{L"Items only. Events and bag capacity stay unchanged.",
            L"仅修改持有物品，不会触发剧情或解锁背包容量。",L"僅修改持有物品，不會觸發劇情或解鎖背包容量。",L"所持品のみ変更。イベントや所持枠は変わりません。"};
        static const Label practice{L"Confirm again. No records or rewards. Autosave settings stay unchanged.",
            L"再次确认后进入练习模式，不计成绩和奖励。自动存档设置不变，慎改剧情道具。",L"再次確認後進入練習模式，不計成績和獎勵。自動存檔設定不變，慎改劇情道具。",L"再度決定で練習扱い。記録・報酬は無効、自動保存は設定どおりです。"};
        const auto &b=bag_;
        if(!b.live.generation || b.catalog.empty()) {
            label(Label{L"Return to normal gameplay to edit inventory.",L"请在角色可以正常操控时编辑道具栏。",
                L"請在角色可以正常操控時編輯道具欄。",L"キャラクターを操作できる時に編集してください。"}.get(),200,210,400,36,16,muted,true);
            return true;
        }
        const bool editing=focus_==Focus::Rows;
        const bool grid=editing && b.focus==BagFocus::Grid;
        const bool amount=editing && b.focus==BagFocus::Amount;
        const bool actions=editing && b.focus==BagFocus::Actions;
        const bool applying=actions && b.action==BagApply && armed_ && b.changed();
        const unsigned category=bag_category(b.catalog[b.index]);
        const bool special=category==4u || category==5u;
        hint=applying?&practice:amount?&edit:editing && special &&
            (b.focus==BagFocus::Catalog || (actions && (b.action==BagAdd || b.action==BagReplace)))?
            &story:b.changed()?&draft:&browse;
        const unsigned selected=b.words[b.selected];
        const unsigned first=b.index/bag_rows*bag_rows;
        if(!box(405,90,1,254,0xff45575cu) ||
           !box(bag_left,88,201,25,editing && b.focus==BagFocus::Category?0xff345052u:0xff24343bu))return false;
        label(L"<",bag_left,88,25,25,16,gold,true);
        label(bag_categories[b.category].get(),223,88,151,25,16,gold,true,true);
        label(L">",374,88,25,25,16,gold,true);
        for(unsigned n=0;n<bag_rows && first+n<b.catalog.size();++n) {
            const unsigned word=b.catalog[first+n];
            const bool chosen=b.index==first+n;
            const int y=bag_list_top+int(n)*bag_line;
            if(chosen && (!box(bag_left,y,201,24,editing && b.focus==BagFocus::Catalog?0xff345052u:0xff26363eu) ||
               !box(bag_left,y,3,24,gold)))return false;
            const int width=bag_span(word)==2u?46:29;
            const int height=bag_span(word)==2u?16:20;
            if(!bag_picture(white,word,202+(46-width)/2,y+(24-height)/2,width,height))return false;
            label(bag_name(word),251,y,121,24,14,chosen?gold:ink);
            label(std::to_wstring(QuickWeapons::identity(word)),373,y,25,24,12,muted,true);
        }
        if(!box(bag_left,320,201,26,0xff213239u))return false;
        label(L"<",200,320,26,26,16,teal,true);
        label(std::to_wstring(b.index+1)+L" / "+std::to_wstring(b.catalog.size()),226,320,146,26,14,ink,true);
        label(L">",372,320,26,26,16,teal,true);
        const Label inventory=b.changed()?Label{L"Preview",L"修改预览",L"修改預覽",L"プレビュー"}:
            Label{L"Inventory",L"当前道具栏",L"目前道具欄",L"所持品"};
        label(inventory.get(),bag_right,87,128,23,15,b.changed()?gold:ink,false,true);
        label(std::to_wstring(bag_used(b.words))+L" / "+std::to_wstring(b.live.capacity),542,87,60,23,14,teal,true);
        for(unsigned cell=0;cell<=b.live.capacity;) {
            const unsigned i=bag_record(cell),word=b.words[i],span=bag_span(word);
            const bool chosen=i==b.selected,equipped=i==b.words[0];
            const int x=bag_right+(cell && !(cell&1u)?96:0);
            const int y=cell?bag_top+int((cell-1u)/2u)*bag_height:111;
            const int w=cell && span==1?93:189;
            if(!box(x,y,w,30,chosen?(grid?gold:0xffac936bu):equipped?teal:0xff374e58u) ||
               !box(x+2,y+2,w-4,26,chosen?0xff243d43u:0xff14232eu))return false;
            if(!cell)label(Label{L"Special slot",L"专用格",L"專用格",L"専用枠"}.get(),x+5,y,68,30,13,muted,true);
            if(word) {
                const int width=span==2u?74:37;
                bool missing=false;
                if(!bag_picture(white,word,x+(w-width)/2,y+2,width,26,&missing))return false;
                if(missing)label(std::to_wstring(QuickWeapons::identity(word)),x+(w-width)/2,y,width,30,13,ink,true);
                if(equipped)label(L"E",x+(cell?3:119),y,16,30,15,teal,true,true);
                const auto quantity=bag_quantity(word);
                if(!quantity.empty())label(quantity,x+w-30,y,28,30,12,ink,true);
            } else label(L"–",x+(w-20)/2,y,20,30,14,muted,true);
            cell+=span;
        }
        if(b.live.capacity==8 && !box(bag_right,bag_top+4*bag_height,189,30,0xff17232au))return false;
        if(b.live.capacity==8)label(Label{L"Sub pack required",L"腰包未解锁",L"腰包未解鎖",L"サイドパック未取得"}.get(),bag_right,271,189,30,13,muted,true);
        label(bag_name(selected),bag_right,302,189,22,14,b.words[0]==b.selected?teal:gold,true);
        if(bag_max()) {
            // The traditional Chinese and Korean body faces lack U+2212.
            const auto lang=recvx_ui_language();
            const bool hyphen=lang==RecvxUiLanguage::TraditionalChinese || lang==RecvxUiLanguage::Korean;
            const wchar_t *const steps[]={hyphen?L"-10":L"−10",hyphen?L"-":L"−",L"",L"+",L"+10"};
            const auto &edges=bag_edges;
            for(unsigned i=0;i<5;++i) {
                const int w=edges[i+1]-edges[i]-2;
                if(!box(edges[i],325,w,21,amount?0xff345052u:0xff25373fu))return false;
                label(i==2?std::to_wstring(selected&65535u):std::wstring(steps[i]),edges[i],325,w,21,13,i==2?gold:ink,true);
            }
        } else label(b.words[0]?L"E   "+bag_name(b.words[b.words[0]]):
            std::wstring(Label{L"Unarmed",L"未装备",L"未裝備",L"装備なし"}.get()),bag_right,325,189,22,13,teal,true);
        const Label buttons[]={
            {L"Add",L"添加",L"新增",L"追加"},{L"Replace",L"替换",L"替換",L"入替"},
            {L"Delete",L"删除",L"刪除",L"削除"},
            b.words[0]==b.selected?Label{L"Unequip",L"卸下",L"卸下",L"解除"}:Label{L"Equip",L"装备",L"裝備",L"装備"},
            {L"Reset",L"还原",L"還原",L"元に戻す"},
            applying?Label{L"Confirm",L"确认写入",L"確認寫入",L"決定"}:Label{L"Apply",L"应用",L"套用",L"適用"}
        };
        for(unsigned i=0;i<BagActions;++i) {
            const bool hot=actions && i==b.action,enabled=bag_enabled(i);
            const int x=bag_left+68*int(i);
            if(!box(x,bag_button_y,64,32,hot?0xff745731u:i==BagApply && enabled?0xff345052u:0xff26383eu))return false;
            label(buttons[i].get(),x+2,bag_button_y,60,32,14,!enabled?muted:hot?gold:ink,true);
        }
        return true;
    }
