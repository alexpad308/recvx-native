    using HistoryAction=room_history::Action;
    using HistoryEntry=room_history::Entry;
    enum class HistoryTool : size_t { Load, Star, Note, Export, Import, Back, Filter, Search, SessionId, Build, DeleteOne, Clear };
    static constexpr size_t history_page_size=7;
    struct HistoryView {
        std::vector<HistoryEntry> rows;
        std::vector<size_t> filtered;
        size_t index=0,filter=0;
        uint64_t session=0;
        std::string build,query;
        HistoryTool tool=HistoryTool::Load;
        HistoryAction waiting=HistoryAction::None;
        bool armed=false,skipped=false;
        int initial_slot=-1;
        RoomStateStrip::Photo image,uploaded;
        const wchar_t *status=nullptr;
    } history_;
    static constexpr Label history_name{L"Save history",L"存档历史",L"存檔歷史",L"保存履歴",SettingText::Count};
    static constexpr Label history_filters[]={
        {L"All saves",L"全部存档",L"全部存檔",L"すべて",SettingText::Count},
        {L"Auto",L"自动",L"自動",L"自動",SettingText::Count},
        {L"Manual save",L"手动",L"手動",L"手動",SettingText::Count},
        {L"Favorites",L"收藏",L"收藏",L"お気に入り",SettingText::Count}
    };
    static constexpr Label history_tools[]={
        {L"Load modern save",L"读取存档",L"讀取存檔",L"ロード",SettingText::Count},
        {L"Favorite",L"收藏",L"收藏",L"お気に入り",SettingText::Count},
        {L"Note",L"备注",L"備註",L"メモ",SettingText::Count},
        {L"Export",L"导出",L"匯出",L"書き出し",SettingText::Count},
        {L"Import",L"导入",L"匯入",L"取り込み",SettingText::Count},
        {L"Back",L"返回",L"返回",L"戻る",SettingText::Count},
        {L"All saves",L"全部存档",L"全部存檔",L"すべて",SettingText::Count},
        {L"Search",L"搜索",L"搜尋",L"検索",SettingText::Count},
        {L"Same session",L"同一会话",L"同一工作階段",L"同じセッション",SettingText::Count},
        {L"Same build",L"同一版本",L"同一版本",L"同じバージョン",SettingText::Count},
        {L"Delete",L"删除",L"刪除",L"削除",SettingText::Count},
        {L"Clear archives",L"清理旧自动档",L"清理舊自動檔",L"過去の自動保存を削除",SettingText::Count}
    };
    static std::wstring history_room(const HistoryEntry &row) {
        const auto &m=row.info.metadata;
        wchar_t code[32]{};
        swprintf_s(code,L"RM_%04u  ",unsigned(m.stage)*1000u+unsigned(m.room)*10u+unsigned(m.room_case));
        return code+recvx_host_room_label(m.stage,m.room,m.room_case,false);
    }
    static std::wstring history_time(const HistoryEntry &row) {
        const auto ticks=row.ticks/60u;
        const auto stamp=row.info.utc_filetime;
        const FILETIME file={DWORD(stamp),DWORD(stamp>>32)};
        SYSTEMTIME utc{},local{};
        wchar_t date[64]{},play[40]{};
        if(FileTimeToSystemTime(&file,&utc) && SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local))
            swprintf_s(date,L"%04u-%02u-%02u  %02u:%02u:%02u",unsigned(local.wYear),unsigned(local.wMonth),
                       unsigned(local.wDay),unsigned(local.wHour),unsigned(local.wMinute),unsigned(local.wSecond));
        swprintf_s(play,L"%02u:%02u:%02u",ticks/3600u,ticks/60u%60u,ticks%60u);
        return std::wstring(play)+L"     ·     "+date;
    }
    const HistoryEntry *history_row() const {
        const auto &view=history_;
        return view.index<view.filtered.size()?&view.rows[view.filtered[view.index]]:nullptr;
    }
    void history_send(HistoryAction action,room_history::Request request={}) {
        auto ticket=std::make_shared<HistoryTicket>();
        ticket->directory=state_.history.directory;
        request.action=action;
        ticket->request=std::move(request);
        state_.history.ticket=std::move(ticket);
        history_.waiting=action;
    }
    void history_select() {
        history_.armed=false;
        history_.image.reset();
        if(const auto *row=history_row()) {
            room_history::Request request;
            request.entry=*row;
            history_send(HistoryAction::Preview,std::move(request));
        } else {
            state_.history.ticket.reset();
            history_.waiting=HistoryAction::None;
        }
    }
    void history_filter(const HistoryEntry *keep=nullptr) {
        auto &view=history_;
        view.filtered.clear();view.index=0;
        const auto query=RecvxHostConsole::decode(view.query);
        for(size_t i=0;i<view.rows.size();++i) {
            const auto &row=view.rows[i];
            if((view.filter==1 && !row.info.automatic) || (view.filter==2 && row.info.automatic) ||
               (view.filter==3 && !row.star) || (view.session && view.session!=row.info.session_id) ||
               (!view.build.empty() && view.build!=row.info.build_identity))continue;
            if(!query.empty()) {
                auto text=history_room(row)+L" "+RecvxHostConsole::decode(row.note);
                text+=L" RM"+text.substr(3,4);
                if(FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,
                      text.c_str(),-1,query.c_str(),-1,nullptr,nullptr,nullptr,0)<0)continue;
            }
            if(keep && room_history::same(*keep,row))view.index=view.filtered.size();
            view.filtered.push_back(i);
        }
        history_select();
    }
    int history_open(bool shortcut=false) {
        if(!in_game_ || !state_.keyboard.modern_saves || state_.extra_session || state_.playing_title_demo ||
           sys->gm_mode==3) {
            message_=Label{L"Modern saves unavailable",L"请先开启并保存现代存档设置",L"請先開啟並儲存現代存檔設定",L"モダンセーブは利用できません"}.get();
            return RECVX_OPTIONS_BACK;
        }
        stop_drag();armed_=false;message_=nullptr;
        page_=last_page();focus_=Focus::Rows;row_=2;first_row_=0;frame_tabs();
        history_={};
        if(!shortcut)history_.initial_slot=int(state_.state_slot);
        state_.history.active=true;
        state_.history.directory=state_.keyboard.states.directory;
        history_send(HistoryAction::List);
        return RECVX_OPTIONS_ACCEPT;
    }
    void history_close() {
        state_.history.active=false;
        state_.history.ticket.reset();
        history_={};
        consume_options_edges();
    }
    void history_complete() {
        auto &view=history_;
        auto ticket=state_.history.ticket;
        if(!ticket || !ticket->ready)return;
        state_.history.ticket.reset();
        const auto action=view.waiting;
        view.waiting=HistoryAction::None;
        if(!ticket->ok) {
            view.status=Label{L"File unavailable",L"文件不可用或已变更",L"檔案不可用或已變更",L"ファイルを利用できません"}.get();
            if(action==HistoryAction::Clear || action==HistoryAction::DeleteOne)history_send(HistoryAction::List);
            return;
        }
        if(action==HistoryAction::Preview) {
            if(history_row() && room_history::same(*history_row(),ticket->request.entry))
                view.image=std::move(ticket->picture);
            return;
        }
        if(action==HistoryAction::List) {
            HistoryEntry keep;
            if(history_row())keep=*history_row();
            view.rows=std::move(ticket->reply.rows);
            view.skipped=ticket->reply.skipped;
            if(view.initial_slot>=0) {
                for(const auto &row:view.rows)
                    if(!row.archived && int(row.info.slot)==view.initial_slot)keep=row;
                view.initial_slot=-1;
            }
            history_filter(&keep);
            return;
        }
        if(action==HistoryAction::Inspect) {
            // The main thread approved these exact bytes. Never reopen the import path.
            history_send(HistoryAction::Import,std::move(ticket->request));
            return;
        }
        view.status=Label{L"Saved",L"操作完成",L"操作完成",L"完了"}.get();
        if(action==HistoryAction::Export) {
            view.status=Label{L"Saved to exports/",L"已导出至快照目录的 exports/ 文件夹",L"已匯出至快照目錄的 exports/ 資料夾",L"exports/ に保存しました"}.get();
            return;
        }
        if(action==HistoryAction::Import) {
            view.filter=3;view.session=0;view.build.clear();view.query.clear();
            view.filtered.clear();
        }
        history_send(HistoryAction::List);
    }
    bool history_edit(bool search,std::string &text) {
        const Row field{"",history_tools[size_t(search?HistoryTool::Search:HistoryTool::Note)]};
        SettingDialog form{*this,field,{}, {},text,true};
        const auto answer=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(RECVX_SETTING_DIALOG),
            window_,SettingDialog::handle,reinterpret_cast<LPARAM>(&form));
        consume_options_edges();
        if(answer!=IDOK)return false;
        text=std::move(form.text);
        return true;
    }
    int history_import() {
        std::vector<wchar_t> file(32768);
        OPENFILENAMEW dialog{};
        dialog.lStructSize=DWORD(sizeof(dialog));dialog.hwndOwner=window_;
        dialog.lpstrFile=file.data();dialog.nMaxFile=DWORD(file.size());
        dialog.lpstrFilter=L"RECVX (*.rqz)\0*.rqz\0";
        dialog.lpstrInitialDir=state_.history.directory.c_str();
        dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
        const bool accepted=GetOpenFileNameW(&dialog)!=FALSE;
        consume_options_edges();
        if(!accepted)return RECVX_OPTIONS_BACK;
        room_history::Request request;
        request.path=file.data();
        history_send(HistoryAction::Inspect,std::move(request));
        return RECVX_OPTIONS_ACCEPT;
    }
    static bool history_cleanable(const HistoryEntry &entry) {
        return entry.archived && entry.info.automatic && !entry.star;
    }
    int history_activate() {
        auto &view=history_;
        const auto *row=history_row();
        const auto tool=view.tool;
        const bool confirmed=view.armed;
        view.armed=false;view.status=nullptr;
        using T=HistoryTool;
        if(tool==T::Back) {history_close();return RECVX_OPTIONS_BACK;}
        if(tool==T::Import)return history_import();
        room_history::Request request;
        if(tool==T::Filter || tool==T::Search || tool==T::SessionId || tool==T::Build) {
            if(tool==T::Filter)view.filter=cycle(view.filter,std::size(history_filters),true);
            if(tool==T::Search && !history_edit(true,view.query))return RECVX_OPTIONS_BACK;
            if(tool==T::SessionId)view.session=(view.session || !row)?0:row->info.session_id;
            if(tool==T::Build)view.build=(!view.build.empty() || !row)?"":row->info.build_identity;
            history_filter(row);
            return RECVX_OPTIONS_MOVE;
        }
        if(!row)return RECVX_OPTIONS_BACK;
        request.entry=*row;
        if(tool==T::Star)history_send(HistoryAction::Star,std::move(request));
        else if(tool==T::Note) {
            request.note=row->note;
            if(!history_edit(false,request.note))return RECVX_OPTIONS_BACK;
            history_send(HistoryAction::Note,std::move(request));
        } else if(tool==T::Export)history_send(HistoryAction::Export,std::move(request));
        else {
            if(tool==T::DeleteOne && row->star) {
                view.status=Label{L"Protected slot",L"请先取消收藏",L"請先取消收藏",L"お気に入りを解除してください"}.get();
                return RECVX_OPTIONS_BACK;
            }
            if(tool==T::Clear) {
                for(const size_t index:view.filtered) {
                    const auto &target=view.rows[index];
                    if(!history_cleanable(target))continue;
                    if(!confirmed) {view.armed=true;return RECVX_OPTIONS_ACCEPT;}
                    request.targets.push_back(target);
                }
                if(request.targets.empty()) {
                    view.status=Label{L"No matching saves",L"没有可清理的旧自动档",L"沒有可清理的舊自動檔",L"該当する記録なし"}.get();
                    return RECVX_OPTIONS_BACK;
                }
            }
            if(!confirmed) {view.armed=true;return RECVX_OPTIONS_ACCEPT;}
            if(tool==T::Load) {
                state_.history.selected=*row;
                requested_=Session::History;
                history_close();
                const int result=finish();
                return result==RECVX_OPTIONS_LEAVE?RECVX_OPTIONS_SAVED:result;
            }
            history_send(tool==T::Clear?HistoryAction::Clear:HistoryAction::DeleteOne,std::move(request));
        }
        return RECVX_OPTIONS_ACCEPT;
    }
    int history_input(int action) {
        auto &view=history_;
        if(!state_.keyboard.modern_saves || state_.keyboard.states.directory!=state_.history.directory) {
            history_close();row_=0;return RECVX_OPTIONS_BACK;
        }
        history_complete();
        const bool back=action==RECVX_OPTIONS_CANCEL || click_==2;
        if(back) {
            if(view.waiting!=HistoryAction::None && view.waiting!=HistoryAction::Preview &&
               view.waiting!=HistoryAction::List && view.waiting!=HistoryAction::Inspect)return RECVX_OPTIONS_STAY;
            if(view.armed)view.armed=false;
            else history_close();
            return RECVX_OPTIONS_BACK;
        }
        if(view.waiting!=HistoryAction::None && view.waiting!=HistoryAction::Preview)return RECVX_OPTIONS_STAY;
        const size_t count=view.filtered.size();
        const int x=pointer_x_,y=pointer_y_;
        if(click_==1 && x>=35 && x<605 && y>=362 && y<420) {
            const size_t index=size_t((x-35)/95+(y>=391?6:0));
            if(index>=std::size(history_tools))return RECVX_OPTIONS_STAY;
            const auto tool=HistoryTool(index);
            if(view.tool!=tool)view.armed=false;
            view.tool=tool;
            return history_activate();
        }
        if(click_==1 && y>=32 && y<72 && x>=514 && x<605)
            action=x<559?RECVX_OPTIONS_PREV:RECVX_OPTIONS_NEXT;
        if(click_==1 && x>=35 && x<385 && y>=81 && y<361) {
            const size_t next=view.index/history_page_size*history_page_size+size_t((y-81)/40);
            if(next>=count)return RECVX_OPTIONS_STAY;
            if(next!=view.index || view.tool!=HistoryTool::Load) {
                view.index=next;view.tool=HistoryTool::Load;
                view.status=nullptr;history_select();
                return RECVX_OPTIONS_MOVE;
            }
            return history_activate();
        }
        if(action==RECVX_OPTIONS_CONFIRM)return history_activate();
        if(action==RECVX_OPTIONS_LEFT || action==RECVX_OPTIONS_RIGHT) {
            view.armed=false;view.status=nullptr;
            view.tool=HistoryTool(cycle(size_t(view.tool),std::size(history_tools),action==RECVX_OPTIONS_RIGHT));
            return RECVX_OPTIONS_MOVE;
        }
        if(!count)return RECVX_OPTIONS_STAY;
        const bool page=action==RECVX_OPTIONS_NEXT || action==RECVX_OPTIONS_PREV;
        if(!page && !wheel_ && action!=RECVX_OPTIONS_UP && action!=RECVX_OPTIONS_DOWN)return RECVX_OPTIONS_STAY;
        const bool forward=wheel_?wheel_<0:action==RECVX_OPTIONS_DOWN || action==RECVX_OPTIONS_NEXT;
        const size_t step=page?history_page_size:wheel_?size_t(std::abs(wheel_)):1u;
        const auto next=forward?(std::min)(view.index+step,count-1):view.index-(std::min)(view.index,step);
        view.armed=false;view.status=nullptr;
        view.tool=HistoryTool::Load;
        if(next==view.index)return RECVX_OPTIONS_STAY;
        view.index=next;history_select();
        return page?RECVX_OPTIONS_PAGE:RECVX_OPTIONS_MOVE;
    }
    template<class Box,class Text>
    bool history_draw(unsigned white,Box &box,Text &label,std::vector<RecvxUiLine> &lines) {
        using recvx::menu::gold;
        using recvx::menu::ink;
        using recvx::menu::teal;
        using recvx::menu::muted;
        auto &view=history_;
        const auto *row=history_row();
        const size_t count=view.filtered.size();
        const size_t first=view.index/history_page_size*history_page_size;
        const auto filter=std::wstring(history_filters[view.filter].get());
        label(history_name.get(),38,31,175,40,23,gold,false,true);
        label(filter+L"   "+std::to_wstring(row?view.index+1:0)+L" / "+std::to_wstring(count),
            219,34,162,34,16,teal);
        if(!view.query.empty())label(RecvxHostConsole::decode(view.query),384,34,124,34,14,muted);
        for(int x:{514,559}) {
            if(!box(x,36,42,30,0xff263b40u))return false;
            label(x==514?L"<":L">",x,36,42,30,18,gold,true);
        }
        for(size_t i=first;i<(std::min)(first+history_page_size,count);++i) {
            const auto &item=view.rows[view.filtered[i]];
            const int y=81+int(i-first)*40;
            const bool selected=i==view.index;
            if(!box(35,y,349,38,selected?0xff304e50u:0xff1b292fu))return false;
            const auto number=item.archived?L"#"+std::to_wstring(item.info.sequence):L"["+std::to_wstring(item.info.slot)+L"]";
            const int marker=item.star?16:0;
            if(item.star)favorite_icon(lines,true,38,y,marker,38,12,gold);
            label(number,38+marker,y,57-marker,38,14,item.star?gold:teal,true);
            label(history_room(item),99,y,279,20,15,selected?gold:ink);
            label(history_time(item),99,y+19,279,18,13,selected?ink:muted);
        }
        if(!box(393,82,212,120,0xff0b1319u))return false;
        if(view.image) {
            constexpr unsigned texture=recvx::QuadRenderer::state_photo_slot;
            if(view.uploaded!=view.image || !renderer_.texture_available(texture)) {
                if(!renderer_.texture_slot(texture,RoomStateStrip::width,RoomStateStrip::height,
                    view.image->data(),view.image->size()))return false;
                state_.state_strip.uploaded[0]={};
                view.uploaded=view.image;
            }
            const recvx::Quad preview={393,82,605,202,0,0,1,1,{1,1,1,1}};
            if(!renderer_.select_texture(texture) || !renderer_.draw(preview,true,true) ||
               !renderer_.select_texture(white))return false;
        }
        if(row) {
            static constexpr Label players[]={
                {L"Claire",L"克莱尔",L"克蕾兒",L"クレア"},{L"Chris",L"克里斯",L"克里斯",L"クリス"},
                {L"Steve",L"史蒂夫",L"史提夫",L"スティーブ"},{L"Wesker",L"威斯克",L"威斯卡",L"ウェスカー"}
            };
            const auto &info=row->info;
            const auto id=info.metadata.player;
            std::wstring actor=id<std::size(players)?players[id].get():L"?";
            actor+=L"   ·   ";actor+=history_filters[info.automatic?1:2].get();
            label(actor,394,208,211,23,16,gold);
            label(history_room(*row),394,233,211,22,14,ink);
            auto version=RecvxHostConsole::decode(info.build_identity);
            if(version.find(L"native-room-state ")==0)version.erase(0,18);
            label(version,394,256,211,21,13,muted);
            wchar_t session[36]{};
            swprintf_s(session,L"%016llX   ·   #%llu",static_cast<unsigned long long>(info.session_id),
                static_cast<unsigned long long>(info.sequence));
            label(session,394,277,211,20,13,muted);
            if(!row->note.empty())label(RecvxHostConsole::decode(row->note),394,301,211,49,15,teal);
        } else if(view.waiting==HistoryAction::None)
            label(Label{L"No matching saves",L"没有符合条件的存档",L"沒有符合條件的存檔",L"該当する記録なし"}.get(),
                  40,172,338,45,17,muted,true);
        for(size_t i=0;i<std::size(history_tools);++i) {
            const int x=35+int(i%6)*95,y=362+int(i/6)*29;
            const auto tool=HistoryTool(i);
            const bool selected=tool==view.tool;
            const bool active=(tool==HistoryTool::Build && !view.build.empty()) ||
                (tool==HistoryTool::SessionId && view.session) || (tool==HistoryTool::Search && !view.query.empty()) ||
                (tool==HistoryTool::Star && row && row->star) || (tool==HistoryTool::Filter && view.filter);
            if(!box(x,y,92,26,selected?(view.armed?0xff814433u:0xff765531u):active?0xff285056u:0xff213238u))return false;
            std::wstring name=tool==HistoryTool::Filter?filter:history_tools[i].get();
            if(tool==HistoryTool::Star && row && row->star)
                name=Label{L"Unfavorite",L"取消收藏",L"取消收藏",L"お気に入り解除"}.get();
            label(name,x+3,y,86,26,14,selected?gold:active?teal:ink,true);
        }
        std::wstring hint;
        if(view.armed) {
            hint=history_tools[size_t(view.tool)].get();
            if(view.tool==HistoryTool::Clear) {
                size_t total=0;
                for(const auto i:view.filtered)if(history_cleanable(view.rows[i]))++total;
                hint+=L" × "+std::to_wstring(total);
            }
            hint+=L"   ·   ";
            hint+=Label{L"Confirm again to proceed",L"再次确认以执行此操作",L"再次確認以執行此操作",L"もう一度決定すると実行します"}.get();
        } else if(view.waiting!=HistoryAction::None && view.waiting!=HistoryAction::Preview)
            hint=Label{L"Loading…",L"正在处理…",L"正在處理…",L"処理中…"}.get();
        else if(view.status)hint=view.status;
        else if(view.skipped)hint=Label{L"Some saves unavailable",L"部分存档不可用，已跳过",L"部分存檔不可用，已略過",L"一部の記録は利用できません"}.get();
        else hint=Label{L"Up/down · Saves    Left/right · Actions    L1/R1 · Pages",L"上下选档　左右选操作　L1 / R1 翻页　确认执行　返回取消",L"上下選檔　左右選操作　L1 / R1 翻頁　確認執行　返回取消",L"上下で選択　左右で操作　L1 / R1 でページ切替"}.get();
        label(hint,38,422,564,28,14,view.armed?gold:muted,true);
        return true;
    }
