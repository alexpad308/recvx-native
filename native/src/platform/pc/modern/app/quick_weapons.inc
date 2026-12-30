// 用单调时钟驱动透明度。淡出中再次操作时从当前亮度接续，不重启动画。
struct HudFade {
    unsigned hold_ms,fade_in_ms,fade_out_ms;
    uint64_t start=0,fade_at=0;
    float initial=0.0f;

    void clear() {fade_at=0;}
    static float ease(uint64_t elapsed,unsigned duration) {
        if(elapsed>=duration)return 1.0f;
        const float t=float(elapsed)/float(duration);
        return t*t*(3.0f-2.0f*t);
    }
    float opacity(uint64_t now) const {
        if(!fade_at)return 0.0f;
        if(now>=fade_at)return 1.0f-ease(now-fade_at,fade_out_ms);
        return initial+(1.0f-initial)*ease(now-start,fade_in_ms);
    }
    void show(uint64_t now,bool first_visible=false) {
        if(!fade_at || now>fade_at) {
            initial=(!fade_at && first_visible)?1.0f:opacity(now);
            start=now;
        }
        fade_at=now+hold_ms;
    }
    float status_opacity() {
        const uint64_t now=GetTickCount64();
        if(!fade_at)show(now,true);
        return opacity(now);
    }
};

// 快捷武器栏只接收宿主输入，不占用物品菜单的命令和光标。
struct QuickWeapons : WeaponSheet {
    struct Binding {
        unsigned id=0,variant=0,copy=0;
        explicit operator bool() const {return id!=0u;}
        bool operator==(const Binding &other) const {
            return id==other.id && variant==other.variant && copy==other.copy;
        }
    };
    using Slots=std::array<Binding,4>;
    using Values=std::array<unsigned,4>;
    enum class Panel { Closed, Actions, Move, Register };
    Panel panel=Panel::Closed;
    Slots slots{};
    unsigned profile=~0u,source=0,choice=0,held=0,request=0;
    // 空手时背包只记录 0，界面另记玩家选择的空槽编号（1～4）。
    unsigned selected_empty=0;
    uint64_t pressed=0;
    bool initialized=false,manual=false,locked=true,pad_hold=false;
    RecvxQuickBag bag{};
    RecvxUiTextTexture text;
    std::wstring notice;
    HudFade fade{3000,130,450};
    bool editing() const {return panel!=Panel::Closed;}
    void cancel() {held=request=0;locked=true;panel=Panel::Closed;}
    void hide() {cancel();fade.clear();notice.clear();}
    void clear() {hide();bag={};profile=~0u;selected_empty=0;}
    static bool known(unsigned id) {
        if(!id || id==RECVX_AXE_TYPE)return true;
        for(const auto &cell:cells)if(cell.item==id)return true;
        return false;
    }
    static unsigned identity(unsigned word) {
        return RECVX_AXE_WORD(word)?RECVX_AXE_TYPE:(word>>16)&255u;
    }
    // The bundled Arabic faces have no U+221E. Keep the whole label in
    // one shaping run, including the prefix in the inventory editor.
    static const wchar_t *infinite_label() {
        return recvx_ui_language()==RecvxUiLanguage::Arabic?recvx_ui_extended_label(L"Unlimited"):L"∞";
    }
    static std::wstring name(unsigned id) {
        switch(id) {
        case 1:return run_label(L"Rocket launcher",L"火箭筒",L"火箭筒",L"ロケットランチャー");
        case 2:return run_label(L"Assault rifle",L"突击步枪",L"突擊步槍",L"アサルトライフル");
        case 3:return run_label(L"Sniper rifle",L"狙击步枪",L"狙擊步槍",L"スナイパーライフル");
        case 4:return run_label(L"Shotgun",L"霰弹枪",L"霰彈槍",L"ショットガン");
        case 5:return L"Glock 17";
        case 6:return run_label(L"Grenade launcher",L"榴弹枪",L"榴彈槍",L"グレネードランチャー");
        case 7:return run_label(L"Bowgun",L"弩枪",L"弩槍",L"ボウガン");
        case 8:return run_label(L"Knife",L"匕首",L"匕首",L"ナイフ");
        case 9:return run_label(L"Handgun",L"手枪",L"手槍",L"ハンドガン");
        case 10:return run_label(L"Burst handgun",L"改装手枪",L"改裝手槍",L"カスタムハンドガン");
        case 11:return run_label(L"Linear launcher",L"线性发射器",L"線性發射器",L"リニアランチャー");
        case 32:return run_label(L"Magnum",L"马格南",L"麥格農",L"マグナム");
        case 33:return run_label(L"Gold Lugers",L"黄金双枪",L"黃金雙槍",L"ゴールドルガー");
        case 34:return run_label(L"Submachine guns",L"双持冲锋枪",L"雙持衝鋒槍",L"サブマシンガン");
        case 55: {
            auto item=recvx_game_item_label(id);
            if(!item.empty())return item;
            return run_label(L"Lighter",L"打火机",L"打火機",L"ライター");
        }
        case 131:return L"Glock 17 EX";
        case 142:return L"M-100P";
        case RECVX_AXE_TYPE:return run_label(L"Great Axe",L"巨斧",L"巨斧",L"大斧");
        default:return run_label(L"Empty",L"空槽",L"空欄",L"空き");
        }
    }
    // Only stable equipment attributes participate. Firing must never change a binding.
    static unsigned variant_mask(unsigned id) {
        return 0x800u|(id==6u?0x7000u:id==7u?0x2000u:0u);
    }
    static unsigned variant(unsigned word) {
        return (word>>16)&variant_mask(identity(word));
    }
    static unsigned special_ammo(unsigned word) {
        const unsigned id=identity(word);
        if(id==6u) {
            switch(variant(word)&0x7000u) {
            case 0x1000u:return 16u;
            case 0x2000u:return 17u;
            case 0x4000u:return 37u;
            }
        }
        return id==7u && (word&0x20000000u)?36u:0u;
    }
    // A lone weapon retains the legacy binding across ammo changes. Copies
    // use their order within the same variant, independent of other items.
    Binding binding(unsigned pos,bool specific=false) const {
        const unsigned word=bag.words[pos],id=identity(word);
        if(!id)return {};
        const unsigned kind=variant(word);
        unsigned count=0,copy=0;
        for(unsigned i=1;i<12;++i)if(identity(bag.words[i])==id) {
            ++count;
            if(i<=pos && variant(bag.words[i])==kind)++copy;
        }
        return specific || count>1u?Binding{id,kind,copy}:Binding{id};
    }
    unsigned find(const Binding &target) const {
        if(!target)return 0;
        unsigned copy=0;
        for(unsigned i=1;i<12;++i)if(identity(bag.words[i])==target.id) {
            if(!target.copy || (variant(bag.words[i])==target.variant && ++copy==target.copy))return i;
        }
        return 0;
    }
    std::wstring display(unsigned pos) const {
        const unsigned word=bag.words[pos],id=identity(word);
        auto result=name(id);
        if(!binding(pos).copy)return result;
        unsigned order=1;
        for(unsigned i=1;i<pos;++i)if(identity(bag.words[i])==id)++order;
        if(const unsigned ammo=special_ammo(word)) {
            auto label=recvx_game_item_label(ammo);
            if(!label.empty())result=std::move(label);
        }
        result+=L" "+std::to_wstring(order);
        if(word&0x08000000u)result+=std::wstring(L" ")+infinite_label();
        else if(id!=8u && id!=RECVX_AXE_TYPE && id!=55u)result+=L" · "+std::to_wstring(word&65535u);
        return result;
    }
    std::vector<unsigned> choices() const {
        std::vector<unsigned> list;
        for(unsigned i=1;i<12;++i)if(bag.words[i])list.push_back(i);
        return list;
    }
    Slots automatic() const {
        Slots out{};
        unsigned count=0;
        if(bag.words[bag.equipped])out[count++]=binding(bag.equipped);
        // Preserve weapon priority, including saves with a lighter outside slot 1.
        for(bool lighter:{false,true})for(unsigned i=1;i<12 && count<out.size();++i)
            if(i!=bag.equipped && bag.words[i] && (identity(bag.words[i])==55u)==lighter)
                out[count++]=binding(i);
        return out;
    }
    static bool read_slots(std::istream &file,Slots &saved) {
        unsigned version=0;
        if(!(file>>version) || (version!=1u && version!=2u))return false;
        for(auto &entry:saved) {
            if(!(file>>entry.id) || !known(entry.id))return false;
            if(version==2u && !(file>>entry.variant>>entry.copy))return false;
            const unsigned ammo=entry.variant&0x7000u;
            if(entry.copy>11u || (!entry && entry.copy) || (!entry.copy && entry.variant) ||
               (entry.variant&~variant_mask(entry.id)) || (ammo && (ammo&(ammo-1u))))return false;
        }
        for(unsigned i=0;i<saved.size();++i)for(unsigned j=0;j<i;++j)
            if(saved[i] && saved[i].id==saved[j].id &&
               (!saved[i].copy || !saved[j].copy || saved[i]==saved[j]))return false;
        return true;
    }
    std::filesystem::path path() const {
        return run_file(L"weapons-"+std::to_wstring(profile)+L".txt");
    }
    void refresh(const RecvxQuickBag &live) {
        const unsigned next=live.mode*5+live.actor;
        const bool profile_changed=profile!=next;
        const bool changed=profile_changed || bag.generation!=live.generation;
        bool items=false;
        for(unsigned j=1;j<12;++j)
            items|=identity(bag.words[j])!=identity(live.words[j]) || variant(bag.words[j])!=variant(live.words[j]);
        bag=live;
        if(changed || items)hide();
        if(profile_changed) {
            profile=next;initialized=false;
            manual=false;
            std::ifstream file(path());
            Slots saved{};
            manual=read_slots(file,saved);
            if(manual)slots=saved;
        }
        // 普通过门保留槽位，只有物品变化或切换角色配置时才重新自动分配。
        if(!manual && (items || !initialized))slots=automatic();
        if(profile_changed || bag.equipped || (selected_empty && slots[selected_empty-1]))selected_empty=0;
        initialized=true;
    }
    void tell(std::wstring message) {notice=std::move(message);fade.show(GetTickCount64());}
    // 选定操作后只提交一次。先写入配置，成功后再更新本次游戏的槽位。
    void save_slots(const Slots &draft,bool reset=false) {
        std::ostringstream stream;
        const bool copies=std::any_of(draft.begin(),draft.end(),[](const Binding &entry){return entry.copy!=0u;});
        stream<<(reset?0:copies?2:1);
        for(const auto &entry:draft) {
            stream<<" "<<entry.id;
            if(copies && !reset)stream<<" "<<entry.variant<<" "<<entry.copy;
        }
        if(!run_write(path(),stream.str()+"\n")) {
            tell(run_label(L"Could not save slots",L"快捷栏保存失败",L"快捷欄儲存失敗",L"保存できません"));
        } else {
            manual=!reset;slots=draft;
            if(selected_empty && slots[selected_empty-1])selected_empty=0;
            tell(run_label(L"Slots saved",L"快捷栏已保存",L"快捷欄已儲存",L"保存しました"));
        }
        cancel();
    }
    void edit(unsigned direction,bool ok,bool back,int step) {
        // 编辑期间保持显示，确认、取消后从最后一次编辑采样重新计时。
        fade.show(GetTickCount64());
        if(back) {cancel();return;}
        Slots draft=slots;
        if(panel==Panel::Actions && !direction) {
            choice=unsigned((int(choice)+step+4)%4);
            if(!ok)return;
            switch(choice) {
            case 0: panel=Panel::Move;break;
            case 1: choice=0;panel=Panel::Register;break;
            case 2: draft[source]={};save_slots(draft);break;
            case 3: save_slots(automatic(),true);break;
            }
            return;
        }
        if(panel==Panel::Register) {
            const auto list=choices();
            if(list.empty())return;
            const int count=int(list.size());
            choice=unsigned((int(choice)+step+count)%count);
            if(!ok)return;
            const unsigned pos=list[choice];
            auto target=binding(pos);
            // Split legacy type-only shortcuts before registering another
            // copy. Two shortcuts must never resolve to the same live item.
            for(auto &entry:draft)if(entry.id==target.id) {
                if(entry.copy)target=binding(pos,true);
                else if(target.copy)entry=binding(find(entry),true);
            }
            const auto previous=std::find(draft.begin(),draft.end(),target);
            if(previous==draft.end())draft[source]=target;
            else std::swap(*previous,draft[source]);
        } else {
            // 操作页与移动页都可直接按目标槽，松开按键不会再次触发装备。
            if(!direction || direction>slots.size())return;
            const unsigned target=direction-1;
            if(target==source || (!slots[source] && !slots[target]))return;
            std::swap(draft[source],draft[target]);
        }
        save_slots(draft);
    }
    void sample(unsigned down,unsigned edge,bool pad,bool blocked) {
        const uint64_t now=GetTickCount64();
        if(blocked || (down && (down&(down-1)))) {cancel();return;}
        if(locked) {
            if(down && !edge)return;
            locked=false;
        }
        if(!held && edge) {
            for(unsigned i=0;i<4;++i)if(edge==(1u<<i))held=i+1;
            if(!held)return;
            pressed=now;pad_hold=pad;
            notice.clear();
            fade.show(now);
        }
        if(!held)return;
        if(down && (down!=(1u<<(held-1)) || pad!=pad_hold)) {cancel();return;}
        if(down && now-pressed>=400) {
            source=held-1;choice=0;held=0;
            panel=Panel::Actions;locked=true;
        } else if(!down) {request=held;held=0;}
    }
    bool apply() {
        if(!request)return false;
        const unsigned key=request-1,id=slots[key].id,pos=find(slots[key]);
        request=0;
        // Only a genuinely empty shortcut can unequip the current item.
        if(id && !pos) {
            if(id==55u)tell(name(id)+L"  "+run_label(L"Unavailable",L"不可用",L"不可用",L"使用できません"));
            else tell(run_label(L"Weapon unavailable",L"武器不可用",L"武器不可用",L"使用できません"));
            return false;
        }
        const int result=pos==bag.equipped?0:recvx_monitor_quick_equip(&bag,pos);
        if(result<0)recvx_title_required("quick.weapon.original-equip");
        if(!result && pos!=bag.equipped) {
            tell(run_label(L"Cannot switch now",L"当前无法切换装备",L"目前無法切換裝備",L"今は切替できません"));
            return false;
        }
        // 原装备索引在请求被接受时立即更新，模型和动作仍由 Monitor 异步安装。
        if(result>0 && (!recvx_monitor_quick_bag(&bag) || bag.equipped!=pos)) {
            selected_empty=0;
            tell(run_label(L"Equipment changed",L"装备状态已变化",L"裝備狀態已變更",L"装備が変わりました"));
            return true;
        }
        selected_empty=id?0u:key+1u;
        tell(slot_label(key)+L"  "+(id?display(pos):run_label(L"Unarmed",L"空手",L"空手",L"素手")));
        return result>0;
    }

    // 同一次操作的图标和提示跟随触发槽位的设备，避免晃动鼠标时整个十字栏跳成横排。
    std::wstring slot_label(unsigned index) const {
        if(!pad_hold)return std::to_wstring(index+1);
        constexpr const wchar_t *arrows[]={L"↑",L"→",L"↓",L"←"};
        return arrows[index];
    }
    std::wstring caption() const {
        if(!editing())return notice;
        const auto prefix=slot_label(source)+L"   ";
        if(panel==Panel::Actions) {
            const wchar_t *actions[]={
                run_label(L"Move / swap",L"移动或交换",L"移動或交換",L"移動・交換"),
                run_label(L"Register",L"登记装备",L"登記裝備",L"装備登録"),
                run_label(L"Clear slot",L"清空此槽",L"清除此欄",L"登録解除"),
                run_label(L"Auto assign",L"恢复自动分配",L"恢復自動分配",L"自動設定")};
            return prefix+L"<   "+actions[choice]+L"   >";
        }
        if(panel==Panel::Move)return prefix+run_label(L"Select slot",L"请选择目标槽",L"請選擇目標欄",L"移動先を選択");
        const auto list=choices();
        return list.empty()?run_label(L"No available weapons",L"没有可登记的装备",L"沒有可登記的裝備",L"登録できません"):
            prefix+L"<   "+display(list[choice%list.size()])+L"   >";
    }
    recvx::art::Image axe;
    Values cached{},tints{};
    unsigned cached_pictures=0;
    static constexpr float inset=14.0f,layer_width=224.0f;
    static float hud_scale(float w,float h) {return (std::min)(w/640.0f,h/480.0f);}
    static float right_edge(float w,float h) {
        const float scale=hud_scale(w,h);
        return std::round(inset*scale)+layer_width*scale;
    }
    bool draw(recvx::QuadRenderer &renderer,const RecvxKeyboardConfig &config,
              unsigned width,unsigned height,Cache &icons) {
        using Renderer=recvx::QuadRenderer;
        const float opacity=fade.opacity(GetTickCount64());
        if(opacity<=0.0f)return true;
        const auto *view=recvx_monitor_draw_view_context();
        if(!view || view->event_camera_active || !view->shoulder_hud ||
           !view->shoulder_view || !bag.generation || recvx_monitor_terminal_open() ||
           recvx_monitor_gameover_draw() || recvx_monitor_ranking_frame(nullptr) ||
           recvx_monitor_typewriter_menu() || recvx_monitor_scope_active() ||
#ifdef RECVX_MOVIE_DECODER
           recvx_movie_runtime_active(nullptr) ||
#endif
           view->generation!=bag.generation || view->shoulder_hp<=0 || recvx_monitor_inventory_room_hidden() ||
           recvx_monitor_options_active() || recvx_monitor_door_active() || recvx_monitor_message_input() ||
           recvx_monitor_map_frame() || recvx_monitor_pointer_modal() || recvx_monitor_cinematic_input())return true;
        const bool pad=pad_hold;
        Values colors{},ids{},positions{};
        for(unsigned j=0;j<4;++j) {
            ids[j]=slots[j].id;
            const unsigned pos=positions[j]=find(slots[j]);
            const bool selected=bag.equipped ? pos==bag.equipped : !slots[j] && selected_empty==j+1;
            colors[j]=((editing() && j==source) || held==j+1)?3u:selected?2u:pos?1u:0u;
        }
        constexpr unsigned atlas=Renderer::quick_icons_slot,labels=Renderer::quick_text_slot;
        const Cache::Icon *pictures[4]={};
        unsigned mask=0;
        for(unsigned j=0;j<4;++j) {
            if(!ids[j] || ids[j]==RECVX_AXE_TYPE)continue;
            pictures[j]=icons.get(ids[j],*view);
            if(pictures[j] && !pictures[j]->empty())mask|=1u<<j;
        }
        if(!renderer.texture_available(atlas) || ids!=cached || colors!=tints || mask!=cached_pictures) {
            std::vector<uint8_t> pixels(768u*144u*4u,0);
            for(unsigned j=0;j<4;++j) {
                const Color border=colors[j]==3?Color{253,200,113,255}:colors[j]==2?
                    Color{116,235,206,248}:Color{159,182,185,155};
                const auto pixel=[&](unsigned x,unsigned y,Color ink) {
                    auto *p=pixels.data()+((y*768+j*192+x)*4);
                    p[0]=ink.r;p[1]=ink.g;p[2]=ink.b;p[3]=ink.a;
                };
                for(unsigned y=2;y<142;++y)for(unsigned x=2;x<190;++x) {
                    const unsigned d=(std::min)((std::min)(x,191-x),(std::min)(y,143-y));
                    if((std::min)(x,191-x)+(std::min)(y,143-y)<14)continue;
                    pixel(x,y,d<5 || (colors[j]>1 && y>=134)?border:Color{7,18,23,187});
                }
                const unsigned id=ids[j];
                if(!id)continue;
                if(id==RECVX_AXE_TYPE) {
                    if(axe.bytes.empty() && recvx::art::axe_mesh())recvx::art::axe_icon(axe);
                    if(!axe.bytes.empty())for(unsigned y=0;y<96;++y)for(unsigned x=0;x<136;++x) {
                        const auto *src=axe.bytes.data()+4u*(2u*y*axe.width+2u*x);
                        if(src[3])pixel(x+28,y+16,{src[0],src[1],src[2],uint8_t(colors[j]?src[3]:src[3]/3)});
                    }
                    continue;
                }
                if(pictures[j])for(const auto &s:*pictures[j]) {
                    Color ink=s.ink;
                    if(!colors[j])ink.a=uint8_t(ink.a/3u);
                    pixel(s.x,s.y-18,ink);
                }
            }
            if(!renderer.texture_slot(atlas,768,144,pixels.data(),pixels.size()))return false;
            cached=ids;tints=colors;cached_pictures=mask;
        }
        if(!renderer.select_texture(atlas))return false;
        // 场景缩放后按窗口像素绘制，淡入淡出只改变顶点透明度。
        const float scale=hud_scale(float(width),float(height));
        if(scale<=0)return true;
        const float left=std::round(inset*scale),top=std::round(float(height)-176.0f*scale);
        const auto region=[&](float x,float y,float w,float h,float u,float span) {
            return recvx::Quad{left+x*scale,top+y*scale,left+(x+w)*scale,top+(y+h)*scale,
                u,0,u+span,1,{1,1,1,opacity}};
        };
        std::vector<RecvxUiLine> lines;
        const auto label=[&](std::wstring value,int x,int y,int w,unsigned size,uint32_t color) {
            // 上下内边距共 6 像素，另留 4 像素给字形外缘和非整数缩放取整。
            RecvxUiLine line{value,x,y,w,int(size)+10,size,color,true};
            line.check_coverage=true;line.menu_fit=true;
            lines.push_back(line);
        };
        // 槽位 1～4 与手柄上、右、下、左一一对应，两种布局都以提示行中心对齐。
        constexpr int dx[]={86,136,86,36},dy[]={46,86,126,86};
        for(unsigned j=0;j<4;++j) {
            const int x=pad?dx[j]:10+int(j)*51,y=pad?dy[j]:126;
            const float u=float(j)*0.25f;
            const auto cell=region(float(x),float(y),48,36,u,0.25f);
            if(!renderer.draw(cell,true,true))return false;
            const unsigned pos=positions[j],word=bag.words[pos];
            const auto color=colors[j]==3?0xffffcf80u:colors[j]==2?0xff85efdbu:0xffedf2efu;
            if(!pad)label(std::to_wstring(j+1),x,y-1,15,10,color);
            if(ids[j] && (ids[j]==RECVX_AXE_TYPE?axe.bytes.empty():!(mask&(1u<<j))))
                label(name(ids[j]),x+1,y+8,46,9,pos?color:0xff999999u);
            if(!pos || (ids[j]!=8u && ids[j]!=RECVX_AXE_TYPE && ids[j]!=55u)) {
                const bool unlimited=config.infinite_ammo || (word&0x08000000u) ||
                    (pos==bag.equipped && view->shoulder_unlimited);
                label(!pos?(slots[j]?L"×":L"–"):unlimited?infinite_label():std::to_wstring(word&65535u),
                      x+10,y+19,37,10,color);
            }
        }
        const auto message=caption();
        if(!message.empty()) {
            const int y=pad?0:80;
            label(message,0,y,220,14,0xffffd493u);
            if(editing()) {
                const auto *help=panel==Panel::Actions?
                    run_label(L"Target slot  ·  Left / right  ·  OK",L"按槽移动 · 左右或肩键选择 · 确认",L"按欄移動 · 左右或肩鍵選擇 · 確認",L"移動先・左右か肩ボタンで選択・決定"):
                    panel==Panel::Move?
                    run_label(L"Press destination slot  ·  Back",L"按目标槽直接移动或交换  ·  取消返回",L"按目標欄直接移動或交換  ·  取消返回",L"移動先を押して移動・交換／戻る"):
                    run_label(L"Left / right  ·  OK to register  ·  Back",L"左右选择  ·  确认登记  ·  取消返回",L"左右選擇  ·  確認登記  ·  取消返回",L"左右で選択・決定で登録・戻る");
                label(help,0,y+24,220,11,0xffe0eeeau);
            }
        }
        const auto layer=region(0,0,layer_width,168,0,1);
        return !lines.empty()?recvx_ui_text_prepare(renderer,labels,text,lines,224,168) &&
            renderer.select_texture(labels) && renderer.draw(layer,true,true):true;
    }
};
