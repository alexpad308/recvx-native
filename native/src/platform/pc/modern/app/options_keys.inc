// Subpage of the common Options draft. Keys are serialized by the same
// parser as the console. No profile changes before Save and continue.
    bool keys_open_=false,shoulder_keys_=false;
    bool pad_keys_=false;
    size_t binding_=0,binding_slot_=0,scroll_=0;
    int pointer_x_=-1,pointer_y_=-1,click_=0,wheel_=0;
    bool moved_=false;
    using Control=RecvxControl;
    struct KeyRow {Control action;};
    bool resetting_=false;
    static constexpr int slot_left=350,slot_width=84;
    std::vector<KeyRow> rows_;
    static constexpr size_t visible_keys=10;
    unsigned profile() const {return (pad_keys_?2u:0u)+(shoulder_keys_?1u:0u);}
    static bool control_visible(Control action,bool modern) {
        if(!modern)return action!=Control::Light && action!=Control::Swap && action!=Control::Scope &&
            (action<Control::LookUp || action>Control::LookRight);
        return (action<Control::MoveUp || action>Control::MoveRight) &&
            action!=Control::AimUp && action!=Control::AimDown && action!=Control::QuickTurn;
    }
    void prepare_keys() {
        rows_.clear();
        for(unsigned n=0;n<recvx_control_count;++n) {
            const auto action=Control(n);
            if(!control_visible(action,shoulder_keys_))continue;
            rows_.push_back({action});
        }
    }
    std::string row_key(Control action) const {return recvx_control_key(profile(),unsigned(action));}
    RecvxSlots draft_slots(unsigned p,Control action) const {
        const unsigned n=unsigned(action);
        const auto &config=state_.keyboard;
        const auto it=edits_.find(recvx_control_key(p,n));
        if(it!=edits_.end() && it->second!="default") {
            RecvxSlots row{};
            recvx_control_parse_row(config,p,n,it->second,row);
            return row;
        }
        if(it==edits_.end() && (p<2 || config.custom_controls[p][n] || !edits_.count("controller.region")))
            return config.controls[p][n];
        return recvx_default_slots(config,p,n,p>=2 && recvx_japanese_buttons(get("controller.region")));
    }
    bool pad_menu_rows(unsigned p,RecvxLayout &rows) const {
        auto custom=state_.keyboard.custom_controls[p];
        const bool japanese=recvx_japanese_buttons(get("controller.region"));
        for(auto action:{Control::Confirm,Control::Cancel,Control::MapChange}) {
            const unsigned n=unsigned(action);
            const auto edit=edits_.find(recvx_control_key(p,n));
            if(edit!=edits_.end())custom[n]=edit->second!="default";
            rows[n]=custom[n]?draft_slots(p,action):recvx_default_slots(state_.keyboard,p,n,japanese);
        }
        return recvx_resolve_pad_menu(rows,custom);
    }
    RecvxSlots row_slots(Control action) const {
        if(pad_keys_ && (action==Control::Confirm || action==Control::Cancel || action==Control::MapChange)) {
            RecvxLayout rows{};
            pad_menu_rows(profile(),rows);
            return rows[unsigned(action)];
        }
        return draft_slots(profile(),action);
    }
    static bool zoom_action(Control action) {
        return action==Control::ZoomIn || action==Control::ZoomOut;
    }
    // The scope switch is an edge. Only Aim stays held while zooming.
    static Control prerequisite(Control action) {
        switch(action) {
        case Control::Fire: case Control::Swap: case Control::FireMode:
        case Control::Scope: case Control::Target: case Control::AimUp:
        case Control::AimDown: case Control::ZoomIn: case Control::ZoomOut:return Control::Aim;
        case Control::QuickTurn:return Control::Back;
        default:return Control::Count;
        }
    }
    void reset_profile_defaults() {
        for(const auto &row:rows_) {
            const auto key=row_key(row.action);
            if(state_.keyboard.custom_controls[profile()][unsigned(row.action)])draft(key,"default");
            else {edits_.erase(key);expected_.erase(key);}
        }
        resetting_=false;
        message_=Label{L"Defaults restored in this draft",L"已在草稿中恢复本页默认键位",L"已在草稿中恢復本頁預設按鍵",L"このページの初期設定を反映しました"}.get();
    }
    void capture(bool enabled) {
        state_.binding_capture=enabled;
        state_.capture_pad=enabled && pad_keys_;
        state_.capture_ready=state_.capture_literal=false;
        state_.captured_key=state_.captured_pad=0;
    }
    void draft(const std::string &key,const std::string &v) {
        const auto base=current(key).value;
        if(v==base) {edits_.erase(key);expected_.erase(key);}
        else {expected_.emplace(key,base);edits_[key]=v;}
    }
    std::wstring binding_warning_;
    static unsigned contexts(Control action) {
        // Match the mutually exclusive branches in control_sample.inc.
        constexpr unsigned walk=1,aim=2,scope=4,menu=8,inspect=16,box=32,map=64;
        switch(action) {
        case Control::MoveUp: case Control::MoveDown: case Control::MoveLeft: case Control::MoveRight:
        case Control::Run: case Control::Interact: case Control::QuickTurn:return walk;
        case Control::Fire: case Control::Scope:return aim|scope;
        case Control::Swap: case Control::Target: case Control::FireMode:
        case Control::AimUp: case Control::AimDown:return aim;
        case Control::ZoomIn: case Control::ZoomOut:return scope;
        case Control::Skip: case Control::DoorSkip: case Control::TitleStart: case Control::DemoExit:return 0;
        case Control::Prev: case Control::Next:return menu;
        case Control::InspectIn: case Control::InspectOut:return inspect;
        case Control::BoxPrev: case Control::BoxNext:return box;
        case Control::MapChange: case Control::MapIn: case Control::MapOut:return map;
        // Inventory tabs, examine and item box still sample both shortcuts.
        case Control::Inventory:return walk|aim|scope|menu|inspect|box;
        case Control::Map:return walk|aim|scope|menu|inspect|box|map;
        case Control::Confirm:return menu|inspect|box;
        case Control::Cancel: case Control::MenuUp: case Control::MenuDown:
        case Control::MenuLeft: case Control::MenuRight:return menu|inspect|box|map;
        case Control::Forward: case Control::Back:return walk|aim;
        case Control::Left: case Control::Right:return walk|aim|scope;
        default:return walk|aim|scope;
        }
    }
    static bool same_input(bool pad,unsigned a,unsigned b) {
        return a && b && (a==b || (pad && recvx_control_button(a)==recvx_control_button(b)));
    }
    static bool incompatible(bool pad,unsigned a,unsigned b) {
        if(same_input(pad,a,b))return true;
        if(!pad)return false;
        // Opposite POV directions and halves of the same analog axis.
        if(a>=129 && a<=132 && b>=129 && b<=132)return a+2==b || b+2==a;
        const auto axis=[](unsigned v){return v==7?139u:v==8?141u:v;};
        a=axis(a);b=axis(b);
        return a>=133 && b>=133 && (a-133)/2==(b-133)/2;
    }
    static bool overlap(Control a,Control b,bool modern) {
        if(!(contexts(a)&contexts(b)))return false;
        const auto pair=[=](Control x,Control y){return (a==x && b==y) || (b==x && a==y);};
        // Original aliases and edge consumers intentionally share these.
        if(pair(Control::Run,Control::QuickTurn) || pair(Control::Map,Control::FireMode) ||
           pair(Control::Inventory,Control::FireMode) || pair(Control::Scope,Control::Target) ||
           pair(Control::Scope,Control::FireMode))return false;
        if(!modern && ((a==Control::Forward || a==Control::Back) && prerequisite(b)==Control::Aim))
            return false;
        if(!modern && ((b==Control::Forward || b==Control::Back) && prerequisite(a)==Control::Aim))
            return false;
        return true;
    }
    static bool bound(const RecvxSlots &slots) {return slots[0] || slots[1] || slots[2];}
    static bool invalid_pair(unsigned p,Control a,const RecvxSlots &left,Control b,const RecvxSlots &right) {
        const bool pad=p>=2;
        const bool chord=prerequisite(a)==b || prerequisite(b)==a;
        if(!chord && !overlap(a,b,(p&1u)!=0))return false;
        for(unsigned x:left)for(unsigned y:right)if(x && y &&
            (chord?incompatible(pad,x,y):same_input(pad,x,y)))return true;
        return false;
    }
    bool binding_collision() {
        // 仅复核实际编辑的布局。地区预设影响两套手柄，切回原地区后仍要核对留下的自定义行。
        const bool region_changed=edits_.count("controller.region")!=0;
        for(unsigned p=0;p<4;++p) {
            const std::string prefix=std::string(recvx_profiles[p])+".";
            const auto first=edits_.lower_bound(prefix);
            if(!(p>=2 && region_changed) && (first==edits_.end() || first->first.rfind(prefix,0)!=0))continue;
            const auto &before=state_.keyboard.controls[p];
            RecvxLayout after{};
            for(unsigned n=0;n<recvx_control_count;++n)after[n]=draft_slots(p,Control(n));
            if(p>=2 && !pad_menu_rows(p,after)) {
                message_=Label{L"Use distinct buttons for Confirm, Back and map navigation.",
                    L"返回键不能与确认、切换地图共用。",L"返回鍵不能與確認、切換地圖共用。",
                    L"戻るボタンは決定や地図切替と分けてください。"}.get();
                return true;
            }
            for(unsigned j=0;j<recvx_control_count;++j) {
                if(!control_visible(Control(j),(p&1u)!=0) || after[j]==before[j])continue;
                for(unsigned x:after[j]) {
                    if(!x || std::find(before[j].begin(),before[j].end(),x)!=before[j].end())continue;
                    for(unsigned k=0;k<recvx_control_count;++k) {
                        if(j==k || !control_visible(Control(k),(p&1u)!=0) ||
                           !invalid_pair(p,Control(j),RecvxSlots{x,0,0},Control(k),after[k]))continue;
                        const auto layout=(p&1u)?Label{L"Modern",L"现代越肩",L"現代越肩",L"肩越し"}:
                            Label{L"Classic",L"经典模式",L"經典模式",L"従来"};
                        const auto device=p>=2?Label{L"Pad",L"手柄",L"控制器",L"パッド"}:
                            Label{L"Keys",L"键鼠",L"鍵鼠",L"キーボード"};
                        binding_warning_=std::wstring(layout.get())+L" · "+device.get()+
                            Label{L" conflict · ",L"冲突 · ",L"衝突 · ",L"の重複 · "}.get()+
                            action_name(Control(j))+L" / "+action_name(Control(k));
                        message_=binding_warning_.c_str();
                        return true;
                    }
                }
            }
        }
        return false;
    }
    int assign(unsigned code) {
        if(binding_>=rows_.size())return RECVX_OPTIONS_STAY;
        const auto action=rows_[binding_].action;
        auto slots=row_slots(action);
        if(same_input(pad_keys_,code,slots[binding_slot_]))code=0;
        slots[binding_slot_]=code;
        const auto text=recvx_control_text(pad_keys_,slots);
        RecvxSlots checked{};
        capture(false);
        if(!recvx_control_parse_row(state_.keyboard,profile(),unsigned(action),text,checked) || checked!=slots) {
            message_=Label{L"Reserved, unsupported or duplicate input",L"系统保留键、暂不支持或本行已绑定",L"系統保留鍵、暫不支援或本行已綁定",L"予約済み、未対応または重複した入力"}.get();
            return RECVX_OPTIONS_BACK;
        }
        const auto menu_key=[&](unsigned value) {
            // Enhanced panels own both pointer buttons and wheel notches.
            return value && (pad_keys_ || (value<recvx_wheel_up && value!=VK_LBUTTON && value!=VK_RBUTTON));
        };
        if(((action==Control::Confirm || action==Control::Cancel) &&
            !std::any_of(slots.begin(),slots.end(),menu_key)) ||
           (!pad_keys_ && code>=recvx_wheel_up && (action==Control::Aim ||
            (!shoulder_keys_ && action==Control::Back)))) {
            message_=Label{L"Keep a menu key. Use a holdable key for chords.",L"确认和返回必须保留按键，组合前置键需能按住",L"確認和返回必須保留按鍵，組合前置鍵需能按住",L"決定と戻るは必須です。組み合わせには長押しできるキーを指定してください"}.get();
            return RECVX_OPTIONS_BACK;
        }
        for(const auto &other:rows_) {
            const auto b=other.action;
            if(b==action)continue;
            const auto prior=row_slots(b);
            const auto needs=[&](Control x,Control y) {
                return prerequisite(x)==y || (shoulder_keys_ && zoom_action(x) && y==Control::Scope);
            };
            if((needs(action,b) && bound(slots) && !bound(prior)) ||
               (needs(b,action) && bound(prior) && !bound(slots)) ||
               (code && invalid_pair(profile(),action,RecvxSlots{code,0,0},b,prior))) {
                binding_warning_=Label{L"Check required or conflicting input · ",L"缺少前置键或按键冲突 · ",L"缺少前置鍵或按鍵衝突 · ",L"必要なキーまたは重複を確認 · "}.get();
                binding_warning_+=action_name(b);
                message_=binding_warning_.c_str();
                return RECVX_OPTIONS_BACK;
            }
        }
        const auto key=row_key(action);
        const bool inherited=!state_.keyboard.custom_controls[profile()][unsigned(action)];
        if(inherited && pad_keys_ && edits_.count("controller.region")) {
            const auto defaults=recvx_default_slots(state_.keyboard,profile(),unsigned(action),
                recvx_japanese_buttons(get("controller.region")));
            if(slots==defaults) {edits_.erase(key);expected_.erase(key);}
            else {expected_.emplace(key,current(key).value);edits_[key]=text;}
        } else draft(key,text);
        message_=nullptr;
        return RECVX_OPTIONS_ACCEPT;
    }
    // Alternatives are separated by a slash. The teal plus joins the
    // read-only held input to the three independent editable alternatives.
    static void slot_icons(std::vector<RecvxUiLine> &lines,const RecvxSlots &slots,
                           bool pad,RecvxInputDevice device,int x,int y,int width) {
        const int count=int(slots[0]!=0)+int(slots[1]!=0)+int(slots[2]!=0);
        if(!count) {
            option_text(lines,L"—",x,y,width,24,13,recvx::menu::muted,true);
            return;
        }
        const int pitch=(std::min)(width/count,52);
        int left=x+(width-count*pitch)/2;
        int index=0;
        for(unsigned code:slots)if(code) {
            if(index++>0)option_text(lines,L"/",left-7,y,14,24,12,recvx::menu::muted,true);
            const auto icon=pad?recvx_controller_prompt(device,recvx_pad_name(code)):
                recvx_ui_key(recvx_control_name(false,code));
            const auto before=lines.size();
            recvx_ui_badge(lines,icon,left+pitch/2,y,(count==1?pitch:pitch-9),24);
            if(lines.size()>before)recvx_ui_menu_style(lines.back(),RecvxMenuRole::Body);
            left+=pitch;
        }
    }
    void chord_prefix(std::vector<RecvxUiLine> &lines,Control action,RecvxInputDevice device,int end,int y) const {
        const auto parent=prerequisite(action);
        if(parent==Control::Count)return;
        slot_icons(lines,row_slots(parent),pad_keys_,device,end-136,y,116);
        option_text(lines,L"+",end-20,y,20,24,16,recvx::menu::teal,true);
    }
    bool diagram_=false,toggle_hover_=false;
    size_t diagram_detail_=0,diagram_count_=0;
    static constexpr int toggle_left=225,toggle_right=415;
    template<class Box,class Text>
    bool pad_toggle(Box &box,Text &label,std::vector<RecvxUiLine> &lines) const {
        if(!box(toggle_left,425,toggle_right-toggle_left,26,toggle_hover_?0xff345052u:0xff213138u))return false;
        recvx_ui_badge(lines,recvx_ui_prompt(4u),245,425,38,26);
        recvx_ui_badge(lines,recvx_ui_prompt(8u),395,425,38,26);
        label((diagram_?Label{L"Bindings",L"键位列表",L"按鍵列表",L"キー一覧"}:
            Label{L"Diagram",L"手柄图示",L"控制器圖示",L"パッド図"}).get(),264,425,112,26,14,0xffffd895u,true);
        return true;
    }
    template<class Box,class Text>
    bool pad_diagram(Box &box,Text &label,std::vector<RecvxUiLine> &lines) {
        constexpr uint32_t ink=0xfff7f2e8u,gold=0xffffd895u,muted=0xffb5c6cbu,teal=0xff87e1d4u;
        const auto device=recvx_input_pad_family(state_.keyboard.controller);
        const bool ps4=device==RecvxInputDevice::DualShock4,ps5=device==RecvxInputDevice::DualSense;
        const bool xbox=!ps4 && !ps5;
        const auto model=ps4?L"PS4":ps5?L"PS5":L"Xbox";
        label(std::wstring(model)+L"  /  "+(shoulder_keys_?
            Label{L"Shoulder",L"越肩",L"越肩",L"肩越し"}:Label{L"Classic",L"经典",L"經典",L"従来"}).get(),
            40,82,560,28,17,gold,true);
        RecvxUiLine picture{model,140,120,360,252,14,ink,true};
        picture.prompt=ps4?"pad.ps4":ps5?"pad.ps5":"pad.xbox";
        lines.push_back(std::move(picture));

        // Mirrors make_pad_diagrams.py. Positions 18/19 are stick motion,
        // independent of click buttons 11/12. Physical ordering never changes
        // when the draft swaps two actions.
        static constexpr unsigned left_ps[]={7,5,9,14,17,16,15,11,18};
        static constexpr unsigned left_xb[]={7,5,9,11,18,14,17,16,15};
        static constexpr unsigned right_side[]={8,6,10,4,3,2,1,12,19};
        const auto *left_side=xbox?left_xb:left_ps;
        std::wstring captions[20];
        bool changed[20]={};
        std::vector<Control> extra;
        for(const auto &row:rows_) {
            const auto action=row.action;
            const auto slots=row_slots(action);
            if(bound(slots))extra.push_back(action);
            for(unsigned code:slots)if(code) {
                const auto key=recvx_pad_name(code);
                const auto caption=std::wstring(action_name(action));
                const auto position=code>=133u && code<=136u?18u:
                    ((code>=137u && code<=138u) || code==143u || code==144u)?19u:
                    recvx_controller_position(key);
                const bool edited=edits_.count(row_key(action))!=0;
                if(position && position<20 && position!=13) {
                    if(captions[position].empty())captions[position]=position==18u?
                        Label{L"Left stick",L"左摇杆",L"左搖桿",L"左スティック"}.get():position==19u?
                        Label{L"Right stick",L"右摇杆",L"右搖桿",L"右スティック"}.get():caption;
                    changed[position]|=edited;
                }
            }
        }
        for(int side=0;side<2;++side)for(int n=0;n<9;++n) {
            const auto position=(side?right_side:left_side)[n];
            const auto &name=captions[position];
            const int y=125+n*27;
            const bool click=position==11 || position==12;
            const auto color=name.empty()?0xff95a6abu:changed[position]?teal:position>=18?gold:ink;
            // Badges sit outside the leaders, in the same fixed order as
            // the physical buttons. Stick motion is separate from LS/RS.
            const bool badge=xbox && position<18;
            const auto empty=Label{L"Unbound",L"未绑定",L"未綁定",L"未割当"}.get();
            option_text(lines,name.empty()?empty:name,side?(badge?525:503):(badge?20:27),y,badge?96:110,25,badge?12u:13u,color);
            lines.back().right_aligned=!side;
            if(badge) {
                static const char *const pov[]={"pov_up","pov_right","pov_down","pov_left"};
                const auto key=position>=14?std::string(pov[position-14]):"button"+std::to_string(position);
                recvx_ui_badge(lines,recvx_controller_prompt(RecvxInputDevice::XInput,key),side?512:128,y,22,25);
            }
            if(click && !name.empty() && !box(side?(badge?527:505):(badge?98:119),y+21,16,1,gold))return false;
        }
        diagram_count_=extra.size();
        if(extra.empty()) {
            const auto note=!recvx_input_pad_connected()?
                Label{L"No pad connected. Showing the Xbox layout.",L"未连接手柄，显示 Xbox 布局。",L"未連接控制器，顯示 Xbox 配置。",L"パッド未接続。Xbox 配置を表示します。"}:
                device==RecvxInputDevice::DirectInput?
                Label{L"Xbox reference layout. Check custom buttons in Bindings.",L"按 Xbox 布局示意，自定义键位请查看列表。",L"以 Xbox 配置示意，自訂按鍵請查看列表。",L"Xbox 配置の参考図です。詳細はキー一覧で確認。"}:
                Label{L"Gold text indicates movement. Underlining indicates a stick press.",L"金色表示摇杆移动，短线表示按下摇杆。",L"金色表示搖桿移動，短線表示按下搖桿。",L"金色はスティック操作、下線は押し込みです。"};
            label(note.get(),36,396,568,27,14,muted,true);
        } else {
            const size_t index=diagram_detail_%extra.size();
            if(extra.size()>1) {
                label(L"<",42,396,50,27,16,gold,true);
                label(L">",548,396,50,27,16,gold,true);
            }
            const auto action=extra[index];
            label(std::to_wstring(index+1)+L" / "+std::to_wstring(extra.size()),92,396,54,27,14,muted,true);
            option_text(lines,action_name(action),150,396,158,27,13,teal,true);
            chord_prefix(lines,action,device,444,397);
            slot_icons(lines,row_slots(action),true,device,444,397,104);
        }
        if(!pad_toggle(box,label,lines))return false;
        recvx_ui_badge(lines,recvx_ui_prompt(back_mask_),498,425,38,26);
        label(Label{L"Back",L"返回",L"返回",L"戻る"}.get(),520,425,84,26,14,teal);
        return true;
    }
    int key_input(int action) {
        if(!state_.binding_capture && wheel_ && action==RECVX_OPTIONS_IDLE)
            action=wheel_>0?RECVX_OPTIONS_UP:RECVX_OPTIONS_DOWN;
        const bool footer=click_==1 && pointer_y_>=425 && pointer_y_<452;
        const int primary_end=binding_==rows_.size()?toggle_left:145;
        const bool primary=footer && pointer_x_>=35 && pointer_x_<primary_end;
        const bool erase=footer && pointer_x_>=primary_end && pointer_x_<toggle_left;
        if(state_.binding_capture) {
            if(state_.capture_literal)return assign(state_.captured_key);
            if(state_.captured_key==VK_ESCAPE || (pad_keys_ && state_.captured_key==VK_RBUTTON)) {
                capture(false);message_=nullptr;return RECVX_OPTIONS_BACK;
            }
            if(state_.captured_key==VK_DELETE)return assign(0);
            const auto code=pad_keys_?state_.captured_pad:state_.captured_key;
            if(code)return assign(code);
            return RECVX_OPTIONS_STAY;
        }
        const bool cancel=action==RECVX_OPTIONS_CANCEL || click_==2 ||
            (footer && pointer_x_>=476 && pointer_x_<604);
        if(pad_keys_) {
            if(action!=RECVX_OPTIONS_IDLE)toggle_hover_=false;
            else if(moved_) {
                const bool previous=toggle_hover_;
                toggle_hover_=pointer_x_>=toggle_left && pointer_x_<toggle_right &&
                    pointer_y_>=425 && pointer_y_<452;
                if(toggle_hover_ && !previous && !click_)return RECVX_OPTIONS_MOVE;
            }
            const bool toggle=action==RECVX_OPTIONS_PREV || action==RECVX_OPTIONS_NEXT ||
                (footer && pointer_x_>=toggle_left && pointer_x_<toggle_right);
            if(toggle || (diagram_ && (cancel || action==RECVX_OPTIONS_CONFIRM))) {
                resetting_=false;diagram_=!diagram_;diagram_detail_=diagram_count_=0;message_=nullptr;
                return diagram_?RECVX_OPTIONS_ACCEPT:RECVX_OPTIONS_BACK;
            }
            if(diagram_) {
                const bool arrow=click_==1 && pointer_y_>=396 && pointer_y_<423;
                const bool next=action==RECVX_OPTIONS_DOWN || action==RECVX_OPTIONS_RIGHT ||
                    (arrow && pointer_x_>=548 && pointer_x_<598);
                const bool prev=action==RECVX_OPTIONS_UP || action==RECVX_OPTIONS_LEFT ||
                    (arrow && pointer_x_>=42 && pointer_x_<92);
                if(diagram_count_>1 && (next || prev)) {
                    diagram_detail_=cycle(diagram_detail_,diagram_count_,next);
                    return RECVX_OPTIONS_MOVE;
                }
                return RECVX_OPTIONS_STAY;
            }
        }
        if(cancel) {
            if(resetting_)resetting_=false;
            else keys_open_=false;
            message_=nullptr;
            return RECVX_OPTIONS_BACK;
        }
        if(erase)return assign(0);
        const size_t old=binding_,column=binding_slot_;
        bool select=primary || action==RECVX_OPTIONS_CONFIRM;
        if(action==RECVX_OPTIONS_UP || action==RECVX_OPTIONS_DOWN)
            binding_=cycle(binding_,rows_.size()+1u,action==RECVX_OPTIONS_DOWN);
        else if(action==RECVX_OPTIONS_LEFT || action==RECVX_OPTIONS_RIGHT) {
            if(binding_<rows_.size())binding_slot_=cycle(binding_slot_,3,action==RECVX_OPTIONS_RIGHT);
        } else if(moved_ && !wheel_ && pointer_x_>=38 && pointer_x_<602 &&
                  pointer_y_>=106 && pointer_y_<106+int(visible_keys+1)*25) {
            const size_t line=size_t((pointer_y_-106)/25);
            if(line==visible_keys) {
                binding_=rows_.size();
                select=click_==1;
            } else if(scroll_+line<rows_.size()) {
                binding_=scroll_+line;
                if(pointer_x_>=slot_left)binding_slot_=size_t((pointer_x_-slot_left)/slot_width);
                select=click_==1 && pointer_x_>=slot_left;
            }
        }
        if(old!=binding_ || column!=binding_slot_) {resetting_=false;message_=nullptr;}
        if(binding_<scroll_)scroll_=binding_;
        if(binding_>=scroll_+visible_keys && binding_<rows_.size())scroll_=binding_+1-visible_keys;
        if(select) {
            message_=nullptr;
            if(binding_!=rows_.size())capture(true);
            else if(resetting_)reset_profile_defaults();
            else resetting_=true;
            return RECVX_OPTIONS_ACCEPT;
        }
        if(old!=binding_ || column!=binding_slot_)return RECVX_OPTIONS_MOVE;
        return RECVX_OPTIONS_STAY;
    }
    template<class Box,class Text>
    bool key_draw(Box &box,Text &label,std::vector<RecvxUiLine> &lines) {
        if(pad_keys_ && diagram_)return pad_diagram(box,label,lines);
        constexpr uint32_t ink=0xfff7f2e8u,gold=0xffffd895u,muted=0xffb5c6cbu,teal=0xff87e1d4u;
        const auto device=recvx_input_pad_family(state_.keyboard.controller);
        const auto layout=shoulder_keys_?Label{L"Modern",L"现代越肩",L"現代越肩",L"肩越し"}:
            Label{L"Classic",L"经典模式",L"經典模式",L"従来"};
        const auto input_name=pad_keys_?Label{L"Pad",L"手柄",L"控制器",L"パッド"}:
            Label{L"Keys / mouse",L"键鼠",L"鍵鼠",L"キーボード"};
        label(std::wstring(layout.get())+L" · "+input_name.get(),44,80,288,25,15,gold,false,true);
        for(int j=0;j<3;++j)label(std::to_wstring(j+1),slot_left+slot_width*j,80,slot_width,25,15,teal,true,true);
        for(size_t j=0;j<visible_keys && scroll_+j<rows_.size();++j) {
            const auto &row=rows_[scroll_+j];
            const int y=106+int(j)*25;
            const bool selected=binding_==scroll_+j;
            if(!box(38,y,564,24,selected?0xff294147u:j%2?0xff18252cu:0xff142027u))return false;
            if(edits_.count(row_key(row.action)) && !box(38,y+4,3,16,teal))return false;
            const auto slots=row_slots(row.action);
            option_text(lines,action_name(row.action),48,y,prerequisite(row.action)==Control::Count?292:162,24,14,selected?gold:ink);
            chord_prefix(lines,row.action,device,slot_left,y);
            for(size_t n=0;n<3;++n) {
                const int x=slot_left+slot_width*int(n);
                const bool active=selected && n==binding_slot_;
                if(active && !box(x,y,slot_width-1,24,0xff466269u))return false;
                if(active && state_.binding_capture)option_text(lines,L"…",x,y,slot_width,24,14,gold,true);
                else if(!slots[n])option_text(lines,L"—",x,y,slot_width,24,13,active?gold:muted,true);
                else slot_icons(lines,RecvxSlots{slots[n],0,0},pad_keys_,device,x,y,slot_width);
            }
        }
        constexpr int track=int(visible_keys)*25;
        if(!list_bar(List::Bindings).draw(box,teal))return false;
        const bool reset_selected=binding_==rows_.size();
        const int reset_y=106+track;
        if(!box(38,reset_y,564,24,reset_selected?0xff345052u:0xff203139u))return false;
        label(setting_text(resetting_?SettingText::Again:SettingText::Restore),
            42,reset_y,556,24,15,reset_selected?gold:teal,true);
        const auto hint=state_.binding_capture?
            Label{L"Final key only · Esc cancels · Del clears · Hold Shift first to bind either",L"只按要修改的键。Esc 取消，Del 清空。先按住 Shift 可绑定这两键",L"只按要修改的鍵。Esc 取消，Del 清空。先按住 Shift 可綁定這兩鍵",L"変更するキーのみ入力・Esc 取消・Del 解除・事前に Shift で両キーを登録"}:
            reset_selected?Label{L"Other profiles stay unchanged",L"仅恢复本页，保存后生效",L"僅恢復本頁，儲存後生效",L"このページのみ保存後に反映"}:
            (binding_<rows_.size() && zoom_action(rows_[binding_].action))?Label{L"Open the scope first. Hold Aim while zooming.",L"先开镜，保持瞄准并按缩放键",L"先開鏡，保持瞄準並按縮放鍵",L"スコープ使用中は構えたままズーム"}:
            (binding_<rows_.size() && prerequisite(rows_[binding_].action)!=Control::Count)?
            Label{L"Hold a key on the left of + · Edit only the right side",L"按住 + 左侧任一键，仅可编辑右侧键位",L"按住 + 左側任一鍵，僅可編輯右側按鍵",L"+ の左側は長押し・右側のみ変更できます"}:
            Label{L"Choose a slot · Repeat a binding to clear it",L"左右选择键位，重复绑定同一个键可清空",L"左右選擇鍵位，重複綁定同一個鍵可清空",L"左右で選択・同じ入力で解除"};
        // Show the separate scope toggle on focus. It is not a third held key.
        const bool scope_hint=!message_ && !state_.binding_capture && !reset_selected &&
            shoulder_keys_ && zoom_action(rows_[binding_].action);
        if(scope_hint)slot_icons(lines,row_slots(Control::Scope),pad_keys_,device,40,397,112);
        label(message_?message_:hint.get(),scope_hint?154:36,396,scope_hint?357:475,27,14,message_?gold:muted,true);
        recvx_ui_menu_style(lines.back(),RecvxMenuRole::Body);
        if(!reset_selected)label(std::to_wstring(binding_+1)+L" / "+std::to_wstring(rows_.size()),510,396,90,27,14,teal,true);
        if(!state_.binding_capture) {
            recvx_ui_badge(lines,recvx_ui_prompt(ok_mask_),54,425,34,26);
            if(reset_selected)label(recvx_ui_text(RecvxUiText::MenuConfirm),74,425,140,26,14,gold);
            else {
                label(Label{L"Edit",L"编辑",L"編輯",L"変更"}.get(),74,425,66,26,14,teal);
                label(Label{L"Clear",L"删除",L"刪除",L"解除"}.get(),145,425,78,26,14,gold,true);
            }
            if(pad_keys_ && !pad_toggle(box,label,lines))return false;
            recvx_ui_badge(lines,recvx_ui_prompt(back_mask_),498,425,38,26);
            label(Label{L"Back",L"返回",L"返回",L"戻る"}.get(),520,425,84,26,14,teal);
        }
        return true;
    }
    bool track_click_=false;
    int pointer_input(int action) {
        if(action!=RECVX_OPTIONS_IDLE)return action;
        if(click_==2)return RECVX_OPTIONS_CANCEL;
        const int x=pointer_x_,y=pointer_y_;
        // Crossing into the panel also pins pages without hoverable rows.
        if((moved_ || wheel_) && focus_==Focus::Pages && (in_game_ || page_!=last_page()) &&
           x>=197 && x<616 && y>=83 && y<394)enter_page();
        if(wheel_) {
            if(focus_!=Focus::Prompt && pointer_x_>=34 && pointer_x_<190 &&
               pointer_y_>=tab_top && pointer_y_<tab_top+int(visible_tabs)*tab_step) {
                const int first=std::clamp(int(first_tab_)-wheel_,0,list_bar(List::Tabs).limit());
                scroll_tabs(size_t(first),-wheel_);
                return RECVX_OPTIONS_IDLE;
            }
            if(focus_!=Focus::Prompt && page_==manual_page() && pointer_x_>=198 && pointer_x_<616 &&
               pointer_y_>=89 && pointer_y_<382) {
                scroll_contents(std::clamp(guide_first_-wheel_,0,list_bar(List::Contents).limit()));
                return RECVX_OPTIONS_IDLE;
            }
            if(focus_!=Focus::Prompt && is_travel_page() && pointer_x_>=197 && pointer_x_<604) {
                const auto field=travel_hit(pointer_x_,pointer_y_);
                if(field<travel_action) {
                    focus_=Focus::Rows;row_=field;
                    return wheel_>0?RECVX_OPTIONS_LEFT:RECVX_OPTIONS_RIGHT;
                }
                return RECVX_OPTIONS_IDLE;
            }
            if(focus_!=Focus::Prompt && page_<pages().size() && pointer_x_>=190) {
                const size_t count=visible_rows().size();
                if(!count)return RECVX_OPTIONS_IDLE;
                // Scroll the selection and viewport together, independent of the hovered line.
                const int last=(std::max)(0,int(count)-int(row_count));
                first_row_=size_t(std::clamp(int(first_row_)-wheel_,0,last));
                row_=size_t(std::clamp(int(row_)-wheel_,0,int(count)-1));
                frame_row(count);
                focus_=Focus::Rows;
                return RECVX_OPTIONS_IDLE;
            }
            if(focus_!=Focus::Prompt && (x<190 || !tabs_locked()))return RECVX_OPTIONS_IDLE;
            return wheel_>0?RECVX_OPTIONS_UP:RECVX_OPTIONS_DOWN;
        }
        if(!moved_)return action;

        if(y>=424 && y<452 && click_==1) {
            if(x>=42 && x<116) {
                if(focus_==Focus::Rows && (music_open() || session_page() || is_bag_page() || is_travel_page() ||
                   (page_<pages().size() && !submenu(visible_rows()[row_].kind) &&
                    !resources(visible_rows()[row_]).disabled())))
                    return x<79?RECVX_OPTIONS_LEFT:RECVX_OPTIONS_RIGHT;
                return x<79?RECVX_OPTIONS_UP:RECVX_OPTIONS_DOWN;
            }
            if(x>=212 && x<342)return RECVX_OPTIONS_CONFIRM;
            if(x>=344 && x<474)return RECVX_OPTIONS_CANCEL;
            if(x>=474 && x<608 && focus_!=Focus::Prompt)return x<513?RECVX_OPTIONS_PREV:RECVX_OPTIONS_NEXT;
        }
        if(focus_==Focus::Prompt) {
            if(x>=152 && x<488 && y>=188 && y<332 && (y-188)%48<40) {
                choice_=size_t((y-188)/48);
                if(click_==1)return RECVX_OPTIONS_CONFIRM;
            }
        } else if(x>=34 && x<176 && y>=tab_top && y<tab_top+int(visible_tabs)*tab_step) {
            const size_t next=first_tab_+size_t((y-tab_top)/tab_step);
            if(next<tab_count()) {
                if(tabs_locked()) {
                    if(click_!=1) {
                        tab_hover_=int(next);
                        return RECVX_OPTIONS_IDLE;
                    }
                    if(page_==next) {
                        if(armed_) {armed_=false;message_=nullptr;}
                        return RECVX_OPTIONS_IDLE;
                    }
                }
                // Only the page layer consumes this click, never the first control.
                if(page_!=next)row_=first_row_=0;
                guide_hover_=-1;
                page_=next;focus_=Focus::Pages;
                if(click_==1)return RECVX_OPTIONS_CONFIRM;
            }
        } else if(x>=197 && x<604 && y>=row_top && y<row_top+row_step*int(row_count) && page_<pages().size()) {
            const auto &rows=visible_rows();
            frame_row(rows.size());
            const size_t next=first_row_+size_t((y-row_top)/row_step);
            const int dy=(y-row_top)%row_step;
            if(next<rows.size() && dy<row_height) {
                focus_=Focus::Rows;row_=next;
                if(click_!=1)return action;
                if(submenu(rows[row_].kind))return RECVX_OPTIONS_CONFIRM;
                if(dy>=2 && dy<row_height-2) {
                    if(x>=arrow_left && x<arrow_left+arrow_width)return RECVX_OPTIONS_LEFT;
                    if(x>=arrow_right && x<arrow_right+arrow_width)return RECVX_OPTIONS_RIGHT;
                }
                if(adjustment(rows[row_].kind) && dy>=row_height-10 &&
                   x>=scale_left-3 && x<=scale_left+scale_width+3) {
                    track_click_=true;
                    if(state_.key_down[VK_LBUTTON] && !GetCapture()) {
                        SetCapture(window_);
                        dragging_=GetCapture()==window_;
                    }
                    return RECVX_OPTIONS_RIGHT;
                }
            }
        } else if(is_travel_page() && x>=197 && x<604) {
            const auto field=travel_hit(x,y);
            if(field<=travel_action) {
                focus_=Focus::Rows;row_=field;
                if(click_==1) {
                    if(field==travel_action)return RECVX_OPTIONS_CONFIRM;
                    if(x>=travel_left && x<travel_left+arrow_width)return RECVX_OPTIONS_LEFT;
                    if(x>=arrow_right && x<arrow_right+arrow_width)return RECVX_OPTIONS_RIGHT;
                    if(field==travel_link)return RECVX_OPTIONS_CONFIRM;
                }
            }
        } else if(page_==manual_page() && x>=198 && x<602 && y>=101 && y<382) {
            const bool chapter_hit=y>=guide_top && y<guide_top+guide_visible*guide_step && (y-guide_top)%guide_step<26;
            if(chapter_hit)guide_hover_=guide_first_+(y-guide_top)/guide_step;
            if(click_==1 && (chapter_hit || (y>=352 && x>=365 && x<435)))return RECVX_OPTIONS_CONFIRM;

        } else if(session_page() && x>=197 && x<604 && y>=97 && y<343) {
            const auto rows=session_rows();
            const size_t next=size_t((y-97)/41);
            if(next<rows.size()) {
                row_=next;focus_=Focus::Rows;
                if(click_==1 && uses_slot(rows[next].action) && x>=461) {
                    const int dy=(y-97)%41;
                    if(dy>=5 && dy<31) {
                        if(x<461+arrow_width)return RECVX_OPTIONS_LEFT;
                        if(x>=567 && x<567+arrow_width)return RECVX_OPTIONS_RIGHT;
                    }
                    return RECVX_OPTIONS_IDLE;
                }
                if(click_==1)return RECVX_OPTIONS_CONFIRM;
            }
        } else if(!in_game_ && page_==last_page() && x>=198 && x<602 && y>=160 && y<246 && click_==1)
            return RECVX_OPTIONS_CONFIRM;
        return action;
    }
