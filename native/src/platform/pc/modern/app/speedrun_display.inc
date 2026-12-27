    static std::wstring stamp(int ticks) {
        if(ticks<0)return L"—";
        const auto full=clock_text(ticks);
        return ticks<216000?full.substr(3):full;
    }
    static std::wstring margin(int ticks) {
        return (ticks<0?L"−":L"+")+stamp(std::abs(ticks));
    }
    void paint(const RecvxKeyboardConfig &config,Clock::time_point now) {
        using P=SpeedPanel;
        if(!panel)panel=std::make_unique<P>();
        auto &p=*panel;
        if(!p.pixels)return;
        const bool compact=layout=="compact";
        const bool ordered=course && course->timer;
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>((at_goal?ended:now)-started).count();
        const int session=(std::max)(0,igt-origin);
        const bool practice=(reasons&(RecvxRunContinue|RecvxRunTravel))!=0;
        const size_t index=ordered?course->cursor:splits.size();
        const size_t count=ordered?course->nodes.size():index+(at_goal?0u:1u);
        const int last=index?(ordered?course->nodes[index-1].at:splits.back().end):origin;
        const int past=index && ordered?course->nodes[index-1].pb:-1;
        const int target=ordered && index<count?course->nodes[index].pb:-1;
        const bool live=target>=0 && igt-target>(past>=0?last-past:0);
        const int delta=live?igt-target:past>=0?last-past:0;
        const auto accent=delta<=0?P::green:P::red;
        const auto total=history.find("total");
        const int pb=ordered?course->total:total!=history.end()?total->second.best:-1;
        const bool new_pb=(ordered?recorded:saved) && (pb<0 || igt<pb);
        const auto *route_name=ordered?run_route_label(selected):run_label(L"Rooms",L"房间分段",L"房間分段",L"部屋別");
        const std::wstring title=route_name?std::wstring(route_name):speed_wide(selected);
        std::wstring status=grade();
        if(new_pb)status=run_label(L"NEW PB",L"刷新个人纪录",L"更新個人紀錄",L"自己ベスト更新");
        if(course && course->invalid)status=run_label(L"Invalid route.txt",L"路线文件无效",L"路線檔案無效",L"ルート無効");
        else if(course && course->blocked)status=run_label(L"LSS read-only",L"分段文件只读",L"分段檔案唯讀",L"LSS 読み取り専用");
        else if(ordered && at_goal && !course->complete)status=run_label(L"Missed split",L"漏段 · 未写入路线",L"漏段 · 未寫入路線",L"区間未通過");
        p.box(0,0,396,compact?158:574,P::base);
        p.box(0,0,396,32,P::band);p.box(0,0,4,32,P::gold);
        p.text(14,5,192,15,P::ink,L"CVX  /  "+title);
        p.text(204,5,178,14,new_pb?P::gold:P::muted,status,true);
        p.text(14,39,114,15,P::muted,practice?run_label(L"Session time",L"本次用时",L"本次用時",L"今回"):L"IGT");
        p.text(14,63,110,18,accent,live || past>=0?margin(delta):practice?speed_wide(current):L"—");
        p.text(125,35,259,41,new_pb?P::gold:accent,time_text(int64_t(session)*1000/60),true);
        p.box(14,92,368,1,P::rule);
        p.text(14,96,181,15,P::muted,L"RTA   "+time_text(elapsed));
        p.text(192,96,190,15,P::muted,practice?L"IGT   "+clock_text(igt):L"LRT*   "+clock_text(lrt),true);
        if(compact) {
            p.box(0,122,396,36,P::active);
            p.text(14,128,242,16,P::ink,at_goal?run_label(L"Finish",L"通关",L"通關",L"クリア"):
                ordered && index<count?course->nodes[index].label():room_label);
            p.text(260,128,122,16,P::green,at_goal?stamp(session):stamp(igt-last),true);
            p.publish(config.speedrun_layout);
            return;
        }
        p.box(0,122,396,28,P::band);
        p.text(14,125,124,14,P::muted,ordered?std::to_wstring((std::min)(index+1,count))+L" / "+
            std::to_wstring(count):speed_wide(current));
        p.text(130,125,80,14,P::muted,ordered && pb>=0?L"Δ PB":
            run_label(L"Time",L"本段",L"本段",L"区間"),true);
        p.text(212,125,78,14,P::gold,run_label(L"Best",L"段最佳",L"段最佳",L"区間最速"),true);
        p.text(294,125,88,14,P::muted,run_label(L"Split",L"累计",L"累計",L"通過"),true);
        const size_t first=count<=7?0:(std::min)(index>4?index-4:0,count-7);
        for(size_t i=first;i<(std::min)(count,first+7);++i) {
            const int y=150+int(i-first)*30;
            const bool here=i==index && !at_goal;
            if(here) {p.box(0,y,396,30,P::active);p.box(0,y,4,30,P::green);}
            else if(i%2==1)p.box(0,y,396,30,0x0e1923);
            std::wstring label;
            int at=-1,best=-1,compare=-1,length=-1;
            if(ordered) {
                const auto &node=course->nodes[i];
                label=node.label();at=node.at;best=node.best;compare=node.pb;
                if(at>=0)length=at-(i?course->nodes[i-1].at:0);
            } else {
                const auto found=history.find(i<index?splits[i].key:key);
                if(found!=history.end())best=found->second.best;
                label=i<index?splits[i].label:room_label;
                if(i<index) {at=splits[i].end-origin;length=splits[i].ticks;}
            }
            const bool fast=best>=0 && length>=0 && length<best;
            p.text(14,y+4,125,15,here?P::green:P::ink,label);
            if(at>=0 && compare>=0)p.text(141,y+4,69,14,at>compare?P::red:P::green,margin(at-compare),true);
            else if(here && (!ordered || pb<0))p.text(141,y+4,69,14,P::green,stamp(igt-last),true);
            else if(here && live)p.text(141,y+4,69,14,accent,margin(delta),true);
            else if(length>=0)p.text(141,y+4,69,14,P::ink,stamp(length),true);
            p.text(212,y+4,78,14,fast?P::gold:P::muted,stamp(fast?length:best),true);
            p.text(294,y+4,88,15,fast?P::gold:here?P::green:at>=0?P::ink:P::muted,
                stamp(here?session:at>=0?at:compare),true);
        }
        std::vector<int> deltas{0};
        if(ordered)for(size_t i=0;i<index;++i) {
            const auto &node=course->nodes[i];
            if(node.pb>=0)deltas.push_back(node.at-node.pb);
        }
        if(deltas.size()>1)p.graph(deltas);
        else if(!ordered) {
            const auto record=history.find(key);
            const std::wstring info=record!=history.end()?
                std::wstring(run_label(L"Last visit  ",L"上次用时  ",L"上次用時  ",L"前回  "))+stamp(record->second.last):
                run_label(L"Room practice",L"逐房练习",L"逐房練習",L"部屋練習");
            p.text(14,376,368,14,P::muted,info+L"   ·   "+std::to_wstring(splits.size())+L"   "+room_label);
        }
        else p.text(14,376,368,14,P::muted,pb>=0?
            run_label(L"Waiting for first split",L"等待首个分段",L"等待第一個分段",L"最初の区間を待機") :
            run_label(L"Complete a run to compare splits",L"完成首局后显示分段趋势",L"完成首局後顯示分段趨勢",L"完走すると推移を表示"));
        const auto metric=[&](int x,int y,const wchar_t *name,const std::wstring &result,unsigned color) {
            p.text(x,y,80,14,P::muted,name);
            p.text(x+81,y,93,16,color,result.empty()?L"—":result,true);
        };
        if(!ordered) {
            p.box(0,419,396,1,P::rule);
            metric(14,428,run_label(L"Last split",L"上一段",L"上一段",L"前区間"),
                stamp(index?splits.back().ticks:-1),P::ink);
            metric(208,428,run_label(L"Current",L"当前段",L"目前區間",L"現在区間"),
                stamp(at_goal?-1:igt-last),P::green);
            metric(14,462,L"IGT",stamp(igt),P::ink);
            metric(208,462,L"LRT*",stamp(lrt),P::ink);
            metric(14,496,run_label(L"Rooms",L"已过房间",L"已過房間",L"通過部屋"),std::to_wstring(index),P::ink);
            if(!practice)metric(208,496,L"PB",stamp(new_pb?igt:pb),P::gold);
            p.box(0,538,396,36,P::band);
            p.text(14,544,368,15,P::muted,practice?
                run_label(L"Practice · full-run PB protected",L"练习计时 · 不更新新开局纪录",L"練習計時 · 不更新新開局紀錄",L"練習・通し記録は更新しません"):
                run_label(L"Room history",L"按房间和访问顺序比较",L"按房間和造訪順序比較",L"部屋と訪問順で比較"));
            p.publish(config.speedrun_layout);
            return;
        }
        int best_finish=-1;
        {
            if(!at_goal && now>=next_forecast) {
                course->forecast();
                next_forecast=now+std::chrono::milliseconds(500);
            }
            int64_t remaining=0;
            for(size_t j=index;j<count;++j) {
                if(course->nodes[j].best<0) {remaining=-1;break;}
                remaining+=j==index?(std::max)(igt-last,course->nodes[j].best):course->nodes[j].best;
            }
            if(remaining>=0 && remaining+last<=216000000)best_finish=int(remaining+last);
        }
        p.box(0,419,396,1,P::rule);p.box(0,538,396,36,P::band);
        metric(14,426,L"PB",stamp(new_pb?igt:pb),P::ink);
        metric(208,426,run_label(L"Pace",L"预计通关",L"預計通關",L"予想"),at_goal?stamp(session):
            course->pace,P::green);
        metric(14,454,run_label(L"SoB",L"最佳之和",L"最佳總和",L"理論値"),stamp(course->sum),P::gold);
        metric(208,454,run_label(L"Best pace",L"最快可达",L"最快可達",L"最速予想"),stamp(best_finish),P::gold);
        metric(14,482,run_label(L"Last",L"上一段",L"上一段",L"前区間"),
             stamp(!index?-1:last-(index>1?course->nodes[index-2].at:0)),P::ink);
        metric(208,482,run_label(L"Save",L"可节省",L"可節省",L"短縮可能"),!at_goal?course->possible:L"",P::ink);
        metric(14,510,run_label(L"PB chance",L"破纪录率",L"破紀錄率",L"更新確率"),!at_goal?course->chance:L"",P::green);
        metric(208,510,run_label(L"Finishes",L"历史完赛",L"歷史完賽",L"完走数"),
             std::to_wstring(course->completions+(recorded?1u:0u)),P::ink);
        p.text(14,544,232,15,P::ink,speed_wide(current)+L"   "+room_label);
        p.text(247,544,link?68:135,14,P::green,at_goal?L"":stamp(igt-last),true);
        if(link) {
            const int connection=link->state.load();
            p.text(318,544,64,14,connection==2?P::red:P::green,
                std::wstring(L"LS  ")+(connection==2?run_label(L"Off",L"关",L"關",L"オフ"):
                    connection==1?run_label(L"On",L"开",L"開",L"オン"):L"…"),true);
        }
        p.publish(config.speedrun_layout);
    }
