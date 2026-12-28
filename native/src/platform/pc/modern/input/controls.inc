// Included by keyboard.cpp so legacy names use exactly the same VK codec.
const char *const recvx_profiles[]={"classic_keys","modern_keys","classic_pad","modern_pad"};
const RecvxControlInfo recvx_controls[]={
    {"aim",L"Aim",L"瞄准",L"瞄準",L"構える",{"X,Mouse2","Mouse2,Q","button6","button7"}},
    {"fire",L"Aim + Fire / knife",L"瞄准 + 射击或挥刀",L"瞄準 + 射擊或揮刀",L"構え + 攻撃",{"C,J,Mouse1","Mouse1,E","button1,button2","button8"}},
    {"reload",L"Reload",L"换弹",L"換彈",L"リロード",{"R","R","button12","button1"}},
    {"interact",L"Interact",L"互动／调查",L"互動／調查",L"調べる",{"J,Space,C","F,Space","button2,button1","button2"}},
    {"run",L"Run",L"跑步",L"跑步",L"走る",{"V","Shift","button3","button11"}},
    {"swap",L"Aim + Swap shoulder",L"瞄准 + 换肩",L"瞄準 + 換肩",L"構え + 肩切替",{"None","Shift","none","button11"}},
    {"fire_mode",L"Aim + Fire mode",L"瞄准 + 单发／连发",L"瞄準 + 單發／連發",L"構え + 単発／連射",{"B","B","button4","button4"}},
    {"scope",L"Aim + MR-7 scope",L"瞄准 + 开关 MR-7 狙击镜",L"瞄準 + 開關 MR-7 狙擊鏡",L"構え + MR-7 スコープ",{"None","Mouse3,V","none","button6"}},
    {"zoom_in",L"Scope + Zoom in",L"开镜 + 放大",L"開鏡 + 放大",L"スコープ + 拡大",{"WheelUp,E","WheelUp,X","pov_up","pov_up"}},
    {"zoom_out",L"Scope + Zoom out",L"开镜 + 缩小",L"開鏡 + 縮小",L"スコープ + 縮小",{"WheelDown,Q","WheelDown,Z","pov_down","pov_down"}},
    {"target",L"Aim + Next target",L"瞄准 + 切换目标",L"瞄準 + 切換目標",L"構え + 標的切替",{"Shift","Mouse4,C","button5","button5"}},
    {"light",L"Flashlight",L"手电筒",L"手電筒",L"ライト",{"None","T","none","button12"}},
    {"inventory",L"Inventory",L"道具栏",L"道具欄",L"アイテム",{"Z,O","Tab,O","button10","button4"}},
    {"map",L"Map",L"地图",L"地圖",L"マップ",{"Tab,I","M","button4","button9"}},
    {"options",L"Options / Pause",L"设置／暂停菜单",L"設定／暫停選單",L"設定／ポーズ",{"LCtrl,Esc,Pause","Esc,LCtrl,Pause","button9","button10"}},
    {"skip",L"Skip scene",L"跳过剧情",L"跳過劇情",L"スキップ",{"LCtrl,Z","Esc,Space","button9,button10","button10"}},
    {"forward",L"Forward",L"前进",L"前進",L"前進",{"W,Up","W,Up","pov_up","pov_up,y-"}},
    {"back",L"Back",L"后退",L"後退",L"後退",{"S,Down","S,Down","pov_down","pov_down,y+"}},
    {"left",L"Left",L"向左",L"向左",L"左",{"A,Left","A,Left","pov_left","pov_left,x-"}},
    {"right",L"Right",L"向右",L"向右",L"右",{"D,Right","D,Right","pov_right","pov_right,x+"}},
    {"move_3d_up",L"3D Up",L"3D 向上",L"3D 向上",L"3D 上",{"Num8","None","y-","none"}},
    {"move_3d_down",L"3D Down",L"3D 向下",L"3D 向下",L"3D 下",{"Num5","None","y+","none"}},
    {"move_3d_left",L"3D Left",L"3D 向左",L"3D 向左",L"3D 左",{"Num4","None","x-","none"}},
    {"move_3d_right",L"3D Right",L"3D 向右",L"3D 向右",L"3D 右",{"Num6","None","x+","none"}},
    {"aim_up",L"Aim + Raise",L"瞄准 + 上举",L"瞄準 + 上舉",L"構え + 上",{"W,Up","None","pov_up,y-","none"}},
    {"aim_down",L"Aim + Lower",L"瞄准 + 下压",L"瞄準 + 下壓",L"構え + 下",{"S,Down","None","pov_down,y+","none"}},
    {"quick_turn",L"Back + Quick turn",L"后退 + 快速转身",L"後退 + 快速轉身",L"後退 + クイックターン",{"V","None","button3","none"}},
    {"look_up",L"Look up",L"镜头向上",L"鏡頭向上",L"視点・上",{"None","None","none","rz-"}},
    {"look_down",L"Look down",L"镜头向下",L"鏡頭向下",L"視点・下",{"None","None","none","rz+"}},
    {"look_left",L"Look left",L"镜头向左",L"鏡頭向左",L"視点・左",{"None","None","none","z-"}},
    {"look_right",L"Look right",L"镜头向右",L"鏡頭向右",L"視点・右",{"None","None","none","z+"}},
    {"confirm",L"Menu confirm",L"菜单确认",L"選單確認",L"決定",{"C,J,Space","Enter,F,Space","button2,button1","button2"}},
    {"cancel",L"Menu back",L"菜单返回",L"選單返回",L"戻る",{"V,Esc","Esc,Backspace","button3","button3"}},
    {"menu_up",L"Menu up",L"菜单上移",L"選單上移",L"メニュー上",{"Up,W","W,Up","pov_up,y-","pov_up,y-"}},
    {"menu_down",L"Menu down",L"菜单下移",L"選單下移",L"メニュー下",{"Down,S","S,Down","pov_down,y+","pov_down,y+"}},
    {"menu_left",L"Menu left",L"菜单左移",L"選單左移",L"メニュー左",{"Left,A","A,Left","pov_left,x-","pov_left,x-"}},
    {"menu_right",L"Menu right",L"菜单右移",L"選單右移",L"メニュー右",{"Right,D","D,Right","pov_right,x+","pov_right,x+"}},
    {"prev",L"Previous tab",L"上一页／上个标签",L"上一頁／上個標籤",L"前のタブ",{"Shift,Q","Q","button5","button5"}},
    {"next",L"Next tab",L"下一页／下个标签",L"下一頁／下個標籤",L"次のタブ",{"X,E","E","button6","button6"}},
    {"inspect_in",L"Inspect item / Zoom in",L"查看道具时放大",L"查看道具時放大",L"アイテム調査・拡大",{"Q","Q","button5","button5"}},
    {"inspect_out",L"Inspect item / Zoom out",L"查看道具时缩小",L"查看道具時縮小",L"アイテム調査・縮小",{"E","E","button6","button6"}},
    {"box_prev",L"Item box / Page up",L"道具箱向上翻页",L"道具箱向上翻頁",L"アイテムボックス・前頁",{"Q","Q","button5","button5"}},
    {"box_next",L"Item box / Page down",L"道具箱向下翻页",L"道具箱向下翻頁",L"アイテムボックス・次頁",{"E","E","button6","button6"}},
    {"map_in",L"Map zoom in",L"地图放大",L"地圖放大",L"地図拡大",{"E,WheelUp","E,WheelUp","button8","button8"}},
    {"map_out",L"Map zoom out",L"地图缩小",L"地圖縮小",L"地図縮小",{"Q,WheelDown","Q,WheelDown","button7","button7"}},
    {"map_change",L"Change map",L"切换地图",L"切換地圖",L"地図切替",{"C,J,Space","F,Enter","button2","button2"}},
    {"door_skip",L"Skip door / stairs",L"跳过开门或楼梯",L"跳過開門或樓梯",L"ドア・階段をスキップ",{"Space,C,J","Space,F,Esc","button2,button1,button10","button2,button10"}},
    {"title_start",L"Title / Start",L"标题画面开始",L"標題畫面開始",L"タイトル・開始",{"Enter","Enter","button10","button10"}},
    {"demo_exit",L"Exit demo",L"退出演示",L"退出示範",L"デモ終了",{"Enter","Enter","button10","button10"}}
};
namespace {
struct ExtraKey {unsigned code;const char *name;};
constexpr ExtraKey extra_keys[]={
    {VK_LBUTTON,"Mouse1"},{VK_RBUTTON,"Mouse2"},{VK_MBUTTON,"Mouse3"},
    {VK_XBUTTON1,"Mouse4"},{VK_XBUTTON2,"Mouse5"},{recvx_wheel_up,"WheelUp"},
    {recvx_wheel_down,"WheelDown"},{VK_ESCAPE,"Esc"},{VK_PAUSE,"Pause"},
    {VK_PRIOR,"PageUp"},{VK_NEXT,"PageDown"},{VK_OEM_1,"Semicolon"},{VK_OEM_2,"Slash"},
    {VK_OEM_3,"Grave"},{VK_OEM_4,"LBracket"},{VK_OEM_5,"Backslash"},{VK_OEM_6,"RBracket"},
    {VK_OEM_7,"Quote"},{VK_OEM_COMMA,"Comma"},{VK_OEM_PERIOD,"Period"},{VK_CAPITAL,"CapsLock"},
    {VK_MULTIPLY,"NumMultiply"},{VK_DIVIDE,"NumDivide"},{VK_DECIMAL,"NumDecimal"}
};
bool control_reserved(const RecvxKeyboardConfig &config,unsigned vk) {
    if(!vk || vk>=256)return false;
    if(vk==VK_HOME || recvx_keyboard_host_action(config,vk)!=RecvxHostAction::Count ||
       recvx_keyboard_state_key(config,vk))return true;
    for(unsigned key:config.soft_reset)if(key==vk)return true;
    return false;
}
bool control_index(const std::string &key,unsigned &profile,unsigned &action) {
    const auto sep=key.find('.');
    if(sep==std::string::npos)return false;
    for(profile=0;profile<4;++profile)if(key.compare(0,sep,recvx_profiles[profile])==0) {
        for(action=0;action<recvx_control_count;++action)
            if(key.compare(sep+1,std::string::npos,recvx_controls[action].name)==0)return true;
    }
    return false;
}
}
std::string recvx_control_key(unsigned profile,unsigned action) {
    return std::string(recvx_profiles[profile])+"."+recvx_controls[action].name;
}
std::string recvx_control_name(bool pad,unsigned code) {
    if(pad)return recvx_pad_name(code);
    for(auto &e:extra_keys)if(e.code==code)return e.name;
    if(code>=VK_NUMPAD0 && code<=VK_NUMPAD9)return "Num"+std::to_string(code-VK_NUMPAD0);
    return recvx_keyboard_key_name(code);
}
std::string recvx_control_text(bool pad,const RecvxSlots &slots) {
    std::string result;
    for(unsigned j=0;j<3;++j) {
        if(j)result+=",";
        result+=recvx_control_name(pad,slots[j]);
    }
    return result;
}
std::string recvx_control_value(const RecvxKeyboardConfig &config,const std::string &key) {
    unsigned p=0,n=0;
    if(!control_index(key,p,n))return {};
    return recvx_control_text(p>=2,config.controls[p][n]);
}
bool recvx_control_parse(const RecvxKeyboardConfig &config,bool pad,const std::string &text,RecvxSlots &slots) {
    RecvxSlots parsed{};
    if(text.empty() || text.back()==',')return false;
    std::istringstream stream(text);
    std::string part;
    unsigned index=0;
    while(std::getline(stream,part,',')) {
        if(index>=3)return false;
        const auto name=clean(part);
        unsigned code=pad?recvx_pad_code(name):key_code(name);
        if(!pad && !code) {
            for(auto &e:extra_keys)if(clean(e.name)==name)code=e.code;
            if(name.size()==4 && name.compare(0,3,"num")==0 && name[3]>='0' && name[3]<='9')
                code=VK_NUMPAD0+unsigned(name[3]-'0');
        }
        if((!code && name!="none") || (!pad && control_reserved(config,code)))return false;
        for(unsigned prior:parsed)if(prior && (prior==code ||
            (pad && recvx_control_button(prior)==recvx_control_button(code))))return false;
        parsed[index++]=code;
    }
    slots=parsed;
    return true;
}
bool recvx_control_parse_row(const RecvxKeyboardConfig &config,unsigned profile,unsigned action,
    const std::string &text,RecvxSlots &slots) {
    RecvxSlots parsed{};
    if(!recvx_control_parse(config,profile>=2,text,parsed))return false;
    // Even if all state chords are cleared, reserve the number row for
    // shortcuts. Num0..Num9 are distinct VKs, not aliases for these digits.
    if(profile==0 && action>=unsigned(RecvxControl::MoveUp) && action<=unsigned(RecvxControl::MoveRight))
        for(unsigned key:parsed)if(key>='0' && key<='9')return false;
    slots=parsed;
    return true;
}
bool recvx_japanese_buttons(const std::string &region) {
    if(region!="auto")return region=="jp";
    const auto language=PRIMARYLANGID(GetUserDefaultUILanguage());
    return language==LANG_CHINESE || language==LANG_JAPANESE;
}
RecvxSlots recvx_default_slots(const RecvxKeyboardConfig &config,unsigned profile,unsigned action,bool japanese) {
    // Decode the factory row before filtering host reservations, so a reserved
    // secondary key never removes the other two slots.
    RecvxSlots row{};
    const bool pad=profile>=2;
    const auto text=recvx_controls[action].defaults[profile];
    if(!recvx_control_parse(config,pad,text,row)) {
        if(pad)return {};
        std::istringstream parts(text);
        std::string part;
        for(unsigned j=0;j<row.size() && std::getline(parts,part,',');++j) {
            RecvxSlots single{};
            if(recvx_control_parse(config,false,part,single))row[j]=single[0];
        }
    }
    // Swap the physical south/east buttons in the factory rows only. This
    // includes classic run/turn/attack, map change, interaction and door skip.
    if(pad && japanese)for(auto &code:row) {
        if(code==2u)code=3u;
        else if(code==3u)code=2u;
    }
    return row;
}
// A pre-profile INI can override only one face button. Keep custom rows
// intact and use the other regional default for an inherited opposite action.
// MapChange replaces Confirm while in the map. Both are paired with Cancel.
bool recvx_resolve_pad_menu(RecvxLayout &rows,const std::array<bool,recvx_control_count> &custom) {
    using A=RecvxControl;
    const unsigned cancel=unsigned(A::Cancel);
    const auto used=[](const RecvxSlots &slots,unsigned code) {
        return std::find(slots.begin(),slots.end(),code)!=slots.end();
    };
    if(!custom[cancel]) {
        unsigned &back=rows[cancel][0];
        const auto taken=[&](unsigned code) {
            for(A action:{A::Confirm,A::MapChange})
                if(custom[unsigned(action)] && used(rows[unsigned(action)],code))return true;
            return false;
        };
        if(taken(back))back=5u-back; // factory Cancel is always button 2 or 3
        if(taken(back))return false;
    }
    for(A action:{A::Confirm,A::MapChange}) {
        const unsigned n=unsigned(action);
        if(custom[n])continue;
        auto &row=rows[n];
        for(unsigned &key:row)if(key && used(rows[cancel],key)) {
            const unsigned other=key==2u?3u:key==3u?2u:0u;
            key=other && !used(rows[cancel],other)?other:0u;
        }
        if(!row[0] && !row[1] && !row[2])return false;
    }
    return true;
}
bool recvx_pad_region(RecvxKeyboardConfig &config,const std::string &region) {
    if(region!="auto" && region!="jp" && region!="us")return false;
    const bool japanese=recvx_japanese_buttons(region);
    auto next=config.controls;
    for(unsigned p=2;p<4;++p) {
        for(unsigned n=0;n<recvx_control_count;++n)if(!config.custom_controls[p][n])
            next[p][n]=recvx_default_slots(config,p,n,japanese);
        if(!recvx_resolve_pad_menu(next[p],config.custom_controls[p]))return false;
    }
    config.pad_region=region;
    config.controls=next;
    return true;
}
bool recvx_bind(RecvxKeyboardConfig &config,const std::wstring &assignment) {
    if(assignment.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.,=+ -")!=std::wstring::npos)return false;
    std::string text;
    for(wchar_t c:assignment)text+=static_cast<char>(c);
    const auto split=text.find('=');
    unsigned p=0,n=0;
    if(split==std::string::npos || !control_index(clean(text.substr(0,split)),p,n) ||
       !recvx_control_parse_row(config,p,n,text.substr(split+1),config.controls[p][n]))return false;
    config.custom_controls[p][n]=true;
    return true;
}
