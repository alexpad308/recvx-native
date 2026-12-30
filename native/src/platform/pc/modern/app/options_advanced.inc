// Native edit controls provide Unicode composition, selection and paste.
// A dialog edits a single draft value. Only the Options transaction writes it.
    int draft_render_size(bool aspect,const std::string &next) {
        auto target=state_.keyboard;
        const auto size=aspect?get("graphics.internal_resolution"):next;
        if(!recvx_render_size(size,target.graphics.internal_width,target.graphics.internal_height))
            return RECVX_OPTIONS_BACK;
        if(aspect)recvx_select_aspect(target,next=="16:9");
        else target.wide_aspect=recvx_render_wide(target.graphics.internal_width,target.graphics.internal_height);
        if(target.wide_aspect && !target.wide_available) {
            message_=Label{L"16:9 requires HD artwork.",L"缺少 16:9 高清素材。",L"缺少 16:9 高畫質素材。",L"16:9 用の HD 素材がありません。"}.get();
            return RECVX_OPTIONS_BACK;
        }
        for(const char *key:{"display.aspect","graphics.internal_resolution"}) {
            const auto original=current(key).value;
            const std::string selected=std::string_view(key)=="display.aspect"?
                (target.wide_aspect?"16:9":"4:3"):
                std::to_string(target.graphics.internal_width)+"x"+std::to_string(target.graphics.internal_height);
            if(original==selected)edits_.erase(key);
            else edits_[key]=selected;
            expected_.emplace(key,original);
        }
        if(!edits_.count("display.aspect") && !edits_.count("graphics.internal_resolution")) {
            expected_.erase("display.aspect");expected_.erase("graphics.internal_resolution");
        }
        return RECVX_OPTIONS_MOVE;
    }
    static bool advanced_member(std::string_view group,std::string_view key) {
        if(group=="display.resolution")return key==group || key=="graphics.internal_resolution" ||
            key=="display.render_fps" || key=="gameplay.mouse_sensitivity";
        if(group=="states.load_0")return key.substr(0,7)=="states." && key!="states.directory" &&
            key!="states.history_limit" && key!="states.autosave" && key!="states.protect_auto" && key!="states.overlay";
        if(group=="hotkeys.fps_overlay")return key.substr(0,8)=="hotkeys." || key=="keyboard.soft_reset";
        if(group=="keyboard.up")return (key.substr(0,9)=="keyboard." && key!="keyboard.enabled" &&
            key!="keyboard.soft_reset") || key.substr(0,18)=="shoulder_keyboard.";
        if(group=="controller.up")return key.substr(0,11)=="controller." && key!="controller.backend" && key!="controller.device" &&
            key!="controller.enabled" && key!="controller.region" && key!="controller.vibration" &&
            key!="controller.deadzone" && key!="controller.device_index" && key!="controller.switch_hint" &&
            key!="controller.trigger_threshold" && key!="controller.left_x" && key!="controller.left_y" &&
            key!="controller.right_x" && key!="controller.right_y";
        if(group=="ui.font_en")return key.substr(0,8)=="ui.font_";
        return key==group;
    }
    bool advanced_changed(const Row &item) const {
        for(const auto &entry:edits_)if(advanced_member(item.key,entry.first))return true;
        return false;
    }
    struct SettingDialog {
        TitleOptions &menu;
        const Row &item;
        std::vector<std::string> keys;
        std::string key,text;
        bool history=false;
        void select_key(HWND dialog) {
            const auto index=SendDlgItemMessageW(dialog,RECVX_SETTING_KEY,CB_GETCURSEL,0,0);
            if(index<0 || size_t(index)>=keys.size())return;
            key=keys[size_t(index)];
            SetDlgItemTextW(dialog,RECVX_SETTING_HINT,RecvxHostConsole::setting_help(key).c_str());
            SetDlgItemTextW(dialog,RECVX_SETTING_VALUE,RecvxHostConsole::decode(menu.get(key)).c_str());
            SendDlgItemMessageW(dialog,RECVX_SETTING_VALUE,EM_SETSEL,0,-1);
        }
        static INT_PTR CALLBACK handle(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) {
            if(msg==WM_INITDIALOG) {
                auto &form=*reinterpret_cast<SettingDialog *>(lp);
                SetWindowLongPtrW(dialog,DWLP_USER,lp);
                SetWindowTextW(dialog,form.item.label.get());
                SetDlgItemTextW(dialog,IDOK,Label{L"OK",L"确认",L"確認",L"決定"}.get());
                SetDlgItemTextW(dialog,IDCANCEL,Label{L"Cancel",L"取消",L"取消",L"キャンセル"}.get());
                if(form.history) {
                    ShowWindow(GetDlgItem(dialog,RECVX_SETTING_KEY),SW_HIDE);
                    SetDlgItemTextW(dialog,RECVX_SETTING_HINT,form.item.label.get());
                    SendDlgItemMessageW(dialog,RECVX_SETTING_VALUE,EM_SETLIMITTEXT,128,0);
                    SetDlgItemTextW(dialog,RECVX_SETTING_VALUE,RecvxHostConsole::decode(form.text).c_str());
                    SendDlgItemMessageW(dialog,RECVX_SETTING_VALUE,EM_SETSEL,0,-1);
                    SetFocus(GetDlgItem(dialog,RECVX_SETTING_VALUE));
                    return FALSE;
                }
                for(const auto &name:form.keys) {
                    const auto title=RecvxHostConsole::decode(name);
                    if(SendDlgItemMessageW(dialog,RECVX_SETTING_KEY,CB_ADDSTRING,0,
                            reinterpret_cast<LPARAM>(title.c_str()))<0) {
                        EndDialog(dialog,-1);return TRUE;
                    }
                }
                SendDlgItemMessageW(dialog,RECVX_SETTING_KEY,CB_SETCURSEL,0,0);
                SendDlgItemMessageW(dialog,RECVX_SETTING_VALUE,EM_SETLIMITTEXT,32767,0);
                form.select_key(dialog);
                SetFocus(GetDlgItem(dialog,form.keys.size()==1?RECVX_SETTING_VALUE:RECVX_SETTING_KEY));
                return FALSE;
            }
            if(msg!=WM_COMMAND)return FALSE;
            auto *form=reinterpret_cast<SettingDialog *>(GetWindowLongPtrW(dialog,DWLP_USER));
            if(!form)return FALSE;
            if(LOWORD(wp)==RECVX_SETTING_KEY && HIWORD(wp)==CBN_SELCHANGE)form->select_key(dialog);
            else if(LOWORD(wp)==IDCANCEL)EndDialog(dialog,IDCANCEL);
            else if(LOWORD(wp)==IDOK) {
                std::wstring buffer(32768,L'\0');
                buffer.resize(GetDlgItemTextW(dialog,RECVX_SETTING_VALUE,buffer.data(),int(buffer.size())));
                form->text=RecvxHostConsole::encode(buffer);
                if((!buffer.empty() && form->text.empty()) || form->text.find_first_of(form->history?"\r\n":";\r\n#")!=std::string::npos) {
                    MessageBeep(MB_ICONWARNING);
                    return TRUE;
                }
                EndDialog(dialog,IDOK);
            } else return FALSE;
            return TRUE;
        }
    };
    int edit_advanced(const Row &item) {
        SettingDialog form{*this,item,{},{},{}};
        for(const auto &key:RecvxHostConsole::setting_keys())
            if(advanced_member(item.key,key))form.keys.push_back(key);
        if(form.keys.empty())return RECVX_OPTIONS_BACK;
        stop_drag();
        const auto answer=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(RECVX_SETTING_DIALOG),
            window_,SettingDialog::handle,reinterpret_cast<LPARAM>(&form));
        consume_options_edges();
        if(answer==-1)message_=Label{L"Cannot open editor",L"无法打开编辑器",L"無法開啟編輯器",L"編集画面を開けません"}.get();
        if(answer!=IDOK || form.key.empty())return RECVX_OPTIONS_BACK;
        if(form.key=="graphics.internal_resolution")return draft_render_size(false,form.text);
        draft(form.key,form.text);
        return RECVX_OPTIONS_ACCEPT;
    }
