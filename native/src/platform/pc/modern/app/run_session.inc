// Local timing and slot preferences never modify the original save payload.
static const wchar_t *run_label(const wchar_t *en,const wchar_t *zh,const wchar_t *tw,const wchar_t *jp)
{
    switch(recvx_ui_language()) {
    case RecvxUiLanguage::Chinese:return zh;
    case RecvxUiLanguage::TraditionalChinese:return tw;
    case RecvxUiLanguage::Japanese:return jp;
    default:return recvx_ui_extended_label(en);
    }
}
static std::filesystem::path run_file(const std::wstring &name)
{
    return std::filesystem::path(recvx_save_store_directory())/L"personal"/name;
}
static bool run_write(const std::filesystem::path &path,const std::string &data,bool replace=true)
{
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return false;
    auto temp=path;
    temp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::ofstream file(temp,std::ios::binary|std::ios::trunc);
    file<<data;
    file.close();
    if(file && MoveFileExW(temp.c_str(),path.c_str(),(replace?MOVEFILE_REPLACE_EXISTING:0u)|MOVEFILE_WRITE_THROUGH))return true;
    std::filesystem::remove(temp,ec);
    return false;
}

static const wchar_t *run_route_label(const std::string &route)
{
    if(route=="chapters")return run_label(L"Chapters",L"剧情章节",L"劇情章節",L"チャプター");
    if(route=="boss")return run_label(L"Bosses",L"首领战",L"首領戰",L"ボス");
    if(route=="any")return run_label(L"Any%",L"Any%",L"Any%",L"Any%");
    if(route=="any-ds")return run_label(L"Any% DS",L"Any% 跳门",L"Any% 跳門",L"Any% ドアスキップ");
    if(route=="rocket")return run_label(L"Rocket",L"火箭筒",L"火箭筒",L"ロケラン");
    if(route=="rocket-ds")return run_label(L"Rocket DS",L"火箭筒跳门",L"火箭筒跳門",L"ロケラン DS");
    if(route=="knife")return run_label(L"Knife",L"小刀",L"小刀",L"ナイフ");
    if(route=="knife-ds")return run_label(L"Knife DS",L"小刀跳门",L"小刀跳門",L"ナイフ DS");
    if(route=="srank")return run_label(L"S-Rank",L"S 评价",L"S 評價",L"S ランク");
    if(route=="srank-ds")return run_label(L"S-Rank DS",L"S 跳门无漏洞",L"S 跳門無漏洞",L"S ランク DS");
    if(route=="srank-glitch")return run_label(L"S-Rank DS Glitched",L"S 跳门有漏洞",L"S 跳門有漏洞",L"S ランク DS バグ有");
    if(route=="rooms")return run_label(L"Room practice",L"逐房练习",L"逐房練習",L"部屋練習");
    if(route=="custom")return run_label(L"Custom",L"自定义",L"自訂",L"自作");
    if(route=="battle")return run_label(L"Battle",L"战斗模式",L"戰鬥模式",L"バトル");
    return nullptr;
}

static const wchar_t *merc_hud_hint(RecvxMercHint hint)
{
    switch(hint) {
    case RECVX_MERC_HINT_STOPPED:return run_label(L"Stopped",L"已停止",L"已停止",L"停止");
    case RECVX_MERC_HINT_DOOR:return run_label(L"Door transition",L"过门中",L"過門中",L"移動中");
    case RECVX_MERC_HINT_READY:return run_label(L"Ready",L"准备就绪",L"準備就緒",L"準備完了");
    case RECVX_MERC_HINT_ACTIVE:return run_label(L"Active",L"进行中",L"進行中",L"進行中");
    case RECVX_MERC_HINT_EXIT:return run_label(L"Extract",L"撤离",L"撤離",L"脱出");
    case RECVX_MERC_HINT_EXTRACTED:return run_label(L"Extracted",L"撤离成功",L"撤離成功",L"脱出成功");
    case RECVX_MERC_HINT_TIMEOUT:return run_label(L"Time up",L"时间到",L"時間到",L"時間切れ");
    case RECVX_MERC_HINT_DEAD:return run_label(L"Dead",L"死亡",L"死亡",L"死亡");
    case RECVX_MERC_HINT_EXAMINE_EXIT:return run_label(L"Examine to extract",L"调查以撤离",L"調查以撤離",L"調べて脱出");
    case RECVX_MERC_HINT_EXAMINE_BONUS:return run_label(L"Examine for bonus",L"调查获取奖励",L"調查取得獎勵",L"調べてボーナス獲得");
    case RECVX_MERC_HINT_EXAMINE_TIME:return run_label(L"Examine for +20s",L"调查增加20秒",L"調查增加20秒",L"調べて20秒追加");
    case RECVX_MERC_HINT_FORWARD:return run_label(L"Travel",L"前往",L"前往",L"移動");
    case RECVX_MERC_HINT_BACK:return run_label(L"Back",L"返回",L"返回",L"戻る");
    case RECVX_MERC_HINT_PICKUP:return run_label(L"Pick up",L"拾取",L"拾取",L"拾う");
    case RECVX_MERC_HINT_WAVE:return run_label(L"Reinforcements incoming",L"增援即将到达",L"增援即將抵達",L"増援接近");
    case RECVX_MERC_HINT_DAMAGE_WAIT:return run_label(L"Resolving damage",L"等待伤害结算",L"等待傷害結算",L"ダメージ判定中");
    case RECVX_MERC_HINT_DISTANCE:return run_label(L"Move away from orange markers to trigger reinforcements",L"远离橙色标记以引出增援",L"遠離橙色標記以引出增援",L"オレンジの印から離れると増援出現");
    case RECVX_MERC_HINT_RESCUE:return run_label(L"Hold Examine to rescue",L"按住调查救援",L"按住調查救援",L"調べる長押しで救助");
    case RECVX_MERC_HINT_FULL:return run_label(L"Inventory full",L"道具栏已满",L"道具欄已滿",L"所持品がいっぱいです");
    case RECVX_MERC_HINT_HOME_EXIT:return L"HOME merc extract";
    case RECVX_MERC_HINT_HOME_USE:return L"HOME merc use";
    default:return run_label(L"Unknown",L"未知",L"未知",L"不明");
    }
}

static const wchar_t *merc_contact_name(RecvxMercFighter contact)
{
    switch(contact) {
    case RECVX_MERC_CLAIRE:return recvx_ui_player(0);
    case RECVX_MERC_CHRIS:return recvx_ui_player(1);
    case RECVX_MERC_STEVE:return recvx_ui_player(2);
    case RECVX_MERC_RODRIGO:return run_label(L"Rodrigo",L"罗德里戈",L"羅德里戈",L"ロドリゴ");
    case RECVX_MERC_ALFRED:return run_label(L"Alfred",L"阿尔弗雷德",L"阿爾弗雷德",L"アルフレッド");
    case RECVX_MERC_ALEXIA:return run_label(L"Alexia",L"阿莱克西亚",L"亞蕾克西亞",L"アレクシア");
    default:return L"";
    }
}

static const wchar_t *merc_seconds_unit()
{
    return run_label(L"s",L"秒",L"秒",L"秒");
}

static std::wstring merc_herb_name(bool mixed)
{
    // Prefer the current inventory catalog, including user overrides.
    auto item=recvx_game_item_label(mixed?29u:21u);
    if(!item.empty())return item;
    return mixed?run_label(L"Mixed Herb",L"混合草药",L"混合草藥",L"調合したハーブ"):
                 run_label(L"Green Herb",L"绿草药",L"綠草藥",L"グリーンハーブ");
}

static std::wstring merc_prompt_text(const RecvxMercHud &hud)
{
    const auto room_name=[](unsigned key) {
        return recvx_host_room_label(key/1000u,key/10u%100u,key%10u,false);
    };
    if(hud.hint==RECVX_MERC_HINT_ACTIVE && hud.room) {
        std::wstring text=room_name(hud.room);
        text+=L"   ";
        text+=run_label(L"Enemies left",L"剩余敌人",L"剩餘敵人",L"残りの敵");
        text+=L" "+std::to_wstring(hud.room_left);
        if(hud.next_tier)text+=L"   "+std::to_wstring(hud.kills)+L" / "+std::to_wstring(hud.next_tier)+
            L"  >  +"+std::to_wstring(recvx_merc_time_rate(hud.next_tier))+L"/"+merc_seconds_unit();
        else if(const auto rate=recvx_merc_time_rate(hud.kills))text+=L"   +"+std::to_wstring(rate)+L"/"+merc_seconds_unit();
        return text;
    }
    std::wstring text=merc_hud_hint(hud.hint);
    if(hud.destination) {
        text+=hud.hint==RECVX_MERC_HINT_BACK?L"  <  ":L"  >  ";
        text+=room_name(hud.destination);
    }
    if(hud.hint==RECVX_MERC_HINT_RESCUE && hud.rescue.visible)
        text+=std::wstring(L"  ·  ")+merc_contact_name(hud.contact)+L"  +35"+merc_seconds_unit();
    if(hud.hint==RECVX_MERC_HINT_FULL)text+=L"  8/8";
    if(hud.pickup.kind!=RECVX_MERC_NONE) {
        text+=L"  ";
        if(hud.pickup.kind==RECVX_MERC_GREEN_HERB)text+=merc_herb_name(false);
        else text+=run_label(L"Ammo",L"弹药",L"彈藥",L"弾薬");
        text+=L" ×"+std::to_wstring(hud.pickup.quantity);
    }
    return text;
}

static std::wstring merc_clock_text(unsigned seconds)
{
    wchar_t stamp[16]{};
    swprintf_s(stamp,L"%02u:%02u",seconds/60u,seconds%60u);
    return stamp;
}

static std::wstring merc_score_text(const RecvxMercHud &hud)
{
    std::wstring line;
    if(hud.solo && hud.legs) {
        line+=run_label(L"Room",L"房间",L"房間",L"部屋");
        line+=L" "+std::to_wstring(hud.leg)+L"/"+std::to_wstring(hud.legs)+L"   ";
    }
    line+=run_label(L"Score",L"得分",L"得分",L"スコア");
    line+=L" "+std::to_wstring(hud.total);
    line+=L"   ";
    line+=run_label(L"Kills",L"击杀",L"擊殺",L"撃破");
    line+=L" "+std::to_wstring(hud.kills);
    if(hud.solo)line+=L"/"+std::to_wstring(hud.target);
    line+=L"   ";
    line+=run_label(L"Combo",L"连击",L"連擊",L"コンボ");
    line+=L" "+std::to_wstring(hud.chain);
    line+=L"   ";
    line+=run_label(L"Chest",L"宝箱",L"寶箱",L"宝箱");
    line+=L" "+std::to_wstring(hud.chest_seconds);
    line+=merc_seconds_unit();
    if(hud.solo) {
        if(hud.chest_bonus)line+=L" +"+std::to_wstring(hud.chest_bonus);
        line+=L"   ";
        line+=run_label(L"Rescues",L"救援",L"救援",L"救助");
        line+=L" "+std::to_wstring(hud.rescues)+L"/2";
    }
    return line;
}

// Console practice and the final notice share the arena's score formatting.
static std::wstring merc_hud_text(const RecvxMercHud &hud)
{
    std::wstring line=recvx_ui_text(RecvxUiText::Mercenaries);
    line+=L" ";
    line+=hud.solo?run_label(L"Solo",L"单人",L"單人",L"ソロ"):run_label(L"Practice",L"练习",L"練習",L"練習");
    return line+L"  "+merc_clock_text(hud.seconds)+L"   "+merc_score_text(hud)+L"   "+merc_hud_hint(hud.hint);
}

#include "speedrun_route.inc"
#include "speedrun_link.inc"
#include "speedrun_panel.inc"

struct RunSession {
    using Clock=std::chrono::steady_clock; // MSVC uses QueryPerformanceCounter.
    struct Record {int last=0,best=0;};
    struct Segment {std::string key;int ticks,end;std::wstring label;};
    std::map<std::string,Record> history;
    std::map<std::string,unsigned> visits;
    std::vector<Segment> splits;
    RecvxRunEvents events{};
    Clock::time_point started{},ended{},next_draw{};
    unsigned reasons=0,announced=0;
    unsigned history_rules=~0u;
    int mode=0,actor=0,eye=-1,igt=0,lrt=0,entered=0;
    uint64_t baseline=0,generation=0;
    bool active=false,battle=false,finished=false,loaded=false,saved=false;
    bool initial_shoulder=false;
    static constexpr unsigned mixed_view=4096u;
    std::string previous,current,key;
    std::wstring group;
    std::unique_ptr<SpeedRoute> course;
    std::unique_ptr<SpeedLink> link;
    Clock::time_point next_link{};
    std::unique_ptr<SpeedPanel> panel;
    std::string selected,layout;
    unsigned bucket=0,room_id=~0u;
    int origin=0;
    std::wstring room_label;
    bool at_goal=false,recorded=false,allow_link=false;
    Clock::time_point next_forecast{};
    unsigned rules() const {
        // Keep existing LiveSplit categories. Online eligibility checks all reasons.
        return reasons&RecvxRunView?reasons&~unsigned(RecvxRunQuick):reasons;
    }
    void stop(RecvxHostOverlay &overlay) {
        *this=RunSession{};
        overlay.clear_prefix("speed-");
    }
    void mark(unsigned bits) {
        if(active && !at_goal)reasons|=bits;
    }
    void inspect(const RecvxKeyboardConfig &config) {
        if(!active || at_goal || !sys)return;
        mark(recvx_run_rules(config,mode,battle?0:-1));
        if(!battle && initial_shoulder!=bool(config.shoulder_view))mark(mixed_view);
        if(sys->retry_ct)mark(RecvxRunContinue);
        if(recvx_monitor_selected_appearance()!=RECVX_PLAYER_APPEARANCE_ORIGINAL)mark(RecvxRunLook);
        if(recvx_monitor_travel_practice())mark(RecvxRunTravel);
        if(battle && recvx_monitor_battle_view()==RECVX_BATTLE_MODERN)mark(RecvxRunView);
    }
    void begin(int result,const RecvxKeyboardConfig &config,RecvxHostOverlay &overlay) {
        stop(overlay);
        events=recvx_monitor_run_events();
        if(result!=2 && result!=3 && result!=6)return;
        battle=result==6;
        initial_shoulder=bool(config.shoulder_view);
        selected=battle?"battle":config.speedrun_route;
        allow_link=config.speedrun_link;
        active=!battle;
        mode=battle?3:sys->hard_story?4:sys->gm_mode;
        started=Clock::now();baseline=recvx_system_loading_vblanks();
        if(result==3)mark(RecvxRunContinue);
        inspect(config);
    }
    const wchar_t *grade() const {
        if(reasons&RecvxRunTravel)return run_label(L"Practice · no records",L"练习模式 · 本局不计成绩",L"練習模式 · 本局不計成績",L"練習・記録対象外");
        if(reasons&RecvxRunContinue)return run_label(L"Continue",L"继续",L"繼續",L"続ける");
        if(reasons&~unsigned(RecvxRunView))return run_label(L"Custom",L"自定义",L"自訂",L"カスタム");
        return run_label(L"Standard rules",L"标准规则",L"標準規則",L"標準ルール");
    }
    static const wchar_t *reason(unsigned bits) {
        if(bits&RecvxRunQuick)return run_label(L"Quick switch",L"快捷切枪",L"快捷切換",L"武器切替");
        if(bits&RecvxRunGod)return run_label(L"Invincibility",L"无敌",L"無敵",L"無敵");
        if(bits&RecvxRunHealth)return run_label(L"HP protection",L"生命保护",L"生命保護",L"HP 保護");
        if(bits&RecvxRunHealing)return run_label(L"Infinite healing items",L"无限恢复药品",L"無限恢復藥品",L"回復アイテム無限");
        if(bits&RecvxRunAmmo)return run_label(L"Infinite ammo",L"无限弹药",L"無限彈藥",L"弾数無限");
        if(bits&RecvxRunBoost)return run_label(L"Handgun boost",L"手枪强化",L"手槍強化",L"ハンドガン強化");
        if(bits&mixed_view)return run_label(L"View changed",L"切换视角",L"切換視角",L"視点変更");
        if(bits&RecvxRunModern)return run_label(L"Modern saves",L"现代存档",L"現代存檔",L"モダンセーブ");
        if(bits&RecvxRunLook)return run_label(L"Character look",L"角色外观",L"角色外觀",L"外見変更");
        if(bits&RecvxRunCrit)return run_label(L"Random crits off",L"随机爆头关闭",L"隨機爆頭關閉",L"確率即死オフ");
        return L"";
    }
    static std::wstring time_text(int64_t ms) {
        wchar_t text[40]{};
        swprintf_s(text,L"%02lld:%02lld:%02lld.%02lld",ms/3600000,(ms/60000)%60,(ms/1000)%60,(ms/10)%100);
        return text;
    }
    static std::wstring clock_text(int ticks) {return time_text(int64_t(ticks)*1000/60);}
    void open_history() {
        if(!group.empty() && history_rules==reasons)return;
        history_rules=reasons;
        // Compare the same start, rules revision and applied assists only.
        const auto name=L"igt-v1-"+std::to_wstring(mode)+L"-"+std::to_wstring(actor)+L"-"+
            std::to_wstring(eye+1)+L"-"+std::to_wstring(reasons)+L".txt";
        group=name;history.clear();
        if(reasons&(RecvxRunContinue|RecvxRunTravel))return;
        std::ifstream input(run_file(name));
        std::string id;
        Record record;
        while(history.size()<4097 && input>>std::setw(100)>>id>>record.last>>record.best) {
            if(record.best>0 && record.best<=record.last && record.last<=216000000)history[id]=record;
        }
    }
    void split() {
        if(!key.empty() && igt>entered && splits.size()<4096)splits.push_back({key,igt-entered,igt,room_label});
    }
    void arrival() {
        const auto next=recvx_monitor_room_generation();
        if(!next || generation==next || !recvx_monitor_room_frame_ready() || recvx_monitor_door_active() ||
           (battle && sys->stg_no==5 && sys->rom_no==50))return;
        if(!generation && !battle) {
            actor=int(sys->ply_id);
            mode=sys->hard_story?4:sys->gm_mode;
        }
        split();
        previous=current;
        generation=next;
        char code[32]{};
        sprintf_s(code,"RM%u%02u%u",unsigned(uint8_t(sys->stg_no)),unsigned(uint8_t(sys->rom_no)),unsigned(uint8_t(sys->rcase)));
        current=code;
        room_label=recvx_host_room_label(uint8_t(sys->stg_no),uint8_t(sys->rom_no),uint8_t(sys->rcase),false);
        const auto route=(previous.empty()?"start":previous)+"-"+current;
        key=route+"-"+std::to_string(++visits[route]);
        entered=igt;
    }
    bool save(RecvxHostOverlay &overlay) {
        if(!generation || igt<=0 || (reasons&(RecvxRunContinue|RecvxRunTravel)))return false;
        auto records=history;
        const auto add=[&](const std::string &id,int ticks) {
            auto &record=records[id];record.last=ticks;
            if(!record.best || ticks<record.best)record.best=ticks;
        };
        for(const auto &entry:splits)add(entry.key,entry.ticks);
        add("total",igt);
        std::ostringstream output;
        for(const auto &row:records)output<<row.first<<" "<<row.second.last<<" "<<row.second.best<<"\n";
        if(!run_write(run_file(group),output.str())) {
            overlay.put("speed-error",run_label(L"PB save failed",L"个人纪录保存失败",L"個人紀錄儲存失敗",L"タイム保存失敗"),5,3.0);
            return false;
        }
        return true;
    }
#include "speedrun_display.inc"

    void tick(const RecvxKeyboardConfig &config,RecvxHostOverlay &overlay) {
        const auto now=Clock::now();
        const auto event=recvx_monitor_run_events();
        if(battle && event.battle_starts!=events.battle_starts) {
            const bool continued=loaded || events.loads!=event.loads;
            begin(6,config,overlay);
            active=true;actor=event.contestant;eye=recvx_monitor_battle_view();
            started=now;
            if(continued)mark(RecvxRunContinue);
        }
        if(events.loads!=event.loads) {
            const unsigned prior=reasons;
            begin(battle?6:3,config,overlay);
            loaded=true;
            mark(prior);
        }
        const bool finish=events.finishes!=event.finishes;
        const bool goal=events.goals!=event.goals;
        const unsigned pickup=events.pickups!=event.pickups?event.pickup_id:0;
        events=event;
        if(!active)return;
        if(!config.speedrun_link) {allow_link=false;link.reset();}
        if(!at_goal) {
            inspect(config);
            const int previous_igt=igt;
            igt=(std::max)(0,goal?event.goal_ticks:finish?event.finish_ticks:sys->save_time);
            if(generation && igt<previous_igt) {
                mark(RecvxRunContinue);
                origin=entered=igt;started=now;splits.clear();baseline=recvx_system_loading_vblanks();
            }
            const auto prior=generation;
            arrival();
            const bool initial=!prior && generation;
            if(initial) {
                bucket=rules();
                if(reasons&(RecvxRunContinue|RecvxRunTravel)) {
                    origin=igt;baseline=recvx_system_loading_vblanks();started=now;
                } else {
                    course=std::make_unique<SpeedRoute>();
                    const auto id=std::to_string(mode)+"-"+std::to_string(actor)+"-"+
                        std::to_string(eye+1)+"-"+std::to_string(bucket);
                    if(course->build(selected,id))course->start(config.speedrun_link || config.speedrun_timer);
                    if(allow_link && config.speedrun_link && course->timer && !course->blocked)
                        link=std::make_unique<SpeedLink>(*course);
                }
            }
            if(generation && bucket!=rules()) {
                bucket=rules();
                // No cross-category PB or invented Real Time history after a rule change.
                link.reset();
                course.reset();
                if(reasons&RecvxRunTravel) {
                    origin=entered=igt;started=now;splits.clear();baseline=recvx_system_loading_vblanks();
                }
            }
            const auto loading=recvx_system_loading_vblanks();
            if(loading<baseline)baseline=loading;
            const int session=(std::max)(0,igt-origin);
            lrt=session-int((std::min)(uint64_t(session),loading-baseline));
            if(generation)open_history();
            else entered=igt;
            const unsigned next=unsigned(uint8_t(sys->stg_no))*256u+uint8_t(sys->rom_no);
            const bool entry=generation!=prior && room_id!=next;
            if(generation!=prior)room_id=next;
            if(course) {
                const auto cursor=course->cursor;
                course->observe(igt,room_id,entry,pickup,goal || finish);
                if(link && !course->blocked) {
                    for(size_t pos=cursor;pos<course->cursor;++pos)link->publish(igt,pos,true);
                    if(course->cursor==cursor && now>=next_link && !goal && !finish) {
                        link->publish(igt,cursor,false);
                        next_link=now+std::chrono::milliseconds(100);
                    }
                }
                if(cursor!=course->cursor) {next_draw={};next_forecast={};}
            }
            if(goal || finish) {at_goal=true;ended=now;split();}
            const auto restrictions=reasons&~unsigned(RecvxRunView);
            if(announced!=restrictions) {
                const auto fresh=restrictions&~announced;
                announced=restrictions;
                std::wstring message=grade();
                if(!(reasons&(RecvxRunTravel|RecvxRunContinue))) {
                    for(unsigned bit=1;bit<=mixed_view;bit<<=1)
                        if(fresh&bit)message+=std::wstring(L" · ")+reason(bit);
                }
                overlay.put("speed-grade",message,4,3.0);
            }
        }
        if(finish && !finished && at_goal) {
            finished=true;
            saved=save(overlay);
            if(igt>0 && course && course->complete && !course->blocked && bucket==rules() &&
               !(reasons&(RecvxRunContinue|RecvxRunTravel))) {
                recorded=course->commit();
                if(!recorded)overlay.put("speed-lss",run_label(L"Split save failed",L"分段保存失败",
                    L"分段儲存失敗",L"区間保存失敗"),5,3.0);
            }
        }
        if(!config.speedrun_timer || !generation) {panel.reset();next_draw={};return;}
        if(at_goal && !goal && !finish && panel && layout==config.speedrun_layout &&
           !(layout=="window" && panel->window && panel->window->closed && panel->rgba.empty()))return;
        if(!finish && !goal && layout==config.speedrun_layout && now<next_draw)return;
        next_draw=now+std::chrono::milliseconds(100);
        layout=config.speedrun_layout;
        paint(config,now);
    }
};
