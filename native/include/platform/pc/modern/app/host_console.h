#pragma once
#include "platform/pc/modern/app/host_overlay.h"
#include "platform/pc/modern/input/keyboard.h"
#include <filesystem>
#include <functional>
#include <vector>

// Resolve the exact stored case, independently of the currently displayed room.
// The travel selector already marks supplemental names in the bilingual caption.
std::wstring recvx_host_room_label(unsigned stage,unsigned room,unsigned room_case,bool mark_editorial=true);

// The settings selector and console help share presentation order. Keep
// serialized names and the runtime enum independent of the order below.
struct RecvxAppearanceGroup {
    struct Name {const wchar_t *en,*cn,*tw,*jp;} label;
    const char *keys[4];
    bool numbered=false;
};
inline constexpr RecvxAppearanceGroup recvx_appearance_groups[]={
    {{L"Default",L"当前角色默认",L"目前角色預設",L"標準"}, {"original"}},
    // Playable characters and costumes.
    {{L"Claire",L"克莱尔",L"克蕾兒",L"クレア"}, {"claire"}},
    {{L"Claire · Racing",L"克莱尔 · 赛车女郎",L"克蕾兒 · 賽車女郎",L"クレア・レース"}, {"claire-racing"}},
    {{L"Chris",L"克里斯",L"克里斯",L"クリス"}, {"chris"}},
    {{L"Steve",L"史蒂夫",L"史提夫",L"スティーブ"}, {"steve"}},
    {{L"Wesker",L"威斯克",L"威斯卡",L"ウェスカー"}, {"wesker"}},
    // Story characters and forms.
    {{L"Alfred",L"阿尔弗雷德",L"阿爾弗雷德",L"アルフレッド"}, {"alfred"}},
    {{L"Alexia · Dress",L"阿莱克西亚 · 礼服",L"亞蕾克西亞 · 禮服",L"アレクシア・ドレス"}, {"alexia-dress"}},
    {{L"Alexia I",L"阿莱克西亚 I",L"亞蕾克西亞 I",L"アレクシア I"}, {"alexia-first-form"}},
    {{L"Rodrigo",L"罗德里戈",L"羅德里戈",L"ロドリゴ"}, {"rodrigo"}},
    // Named zombies, then the unnumbered prisoner and its variants.
    {{L"Steve's Father Zombie",L"史蒂夫父亲丧尸",L"史提夫父親喪屍",L"スティーブの父親ゾンビ"}, {"zombie-scripted-prisoner"}},
    {{L"Anatomist",L"解剖师丧尸",L"解剖師喪屍",L"解剖医ゾンビ"}, {"zombie-anatomist"}},
    {{L"Prisoner",L"囚犯丧尸",L"囚犯喪屍",L"囚人ゾンビ"}, {"zombie-prisoner"}},
    {{L"Prisoner Zombie",L"囚犯丧尸",L"囚犯喪屍",L"囚人ゾンビ"},
     {"zombie-01", "zombie-31"}, true},
    {{L"Prison Guard Zombie",L"监狱看守丧尸",L"監獄看守喪屍",L"看守ゾンビ"},
     {"zombie-02", "zombie-03", "zombie-32", "zombie-33"}, true},
    {{L"Graveyard Zombie",L"墓地丧尸",L"墓地喪屍",L"墓地ゾンビ"},
     {"zombie-09", "zombie-10"}, true},
    {{L"Admin Zombie",L"管理员丧尸",L"管理員喪屍",L"管理人ゾンビ"},
     {"zombie-07", "zombie-08"}, true},
    {{L"Senior Admin Zombie",L"高级管理员丧尸",L"高級管理員喪屍",L"上級管理人ゾンビ"},
     {"zombie-37", "zombie-38"}, true},
    {{L"Researcher Zombie",L"研究员丧尸",L"研究員喪屍",L"研究員ゾンビ"},
     {"zombie-05", "zombie-06"}, true},
    {{L"Bio Lab Zombie",L"生物实验室丧尸",L"生物實驗室喪屍",L"生物実験室ゾンビ"},
     {"zombie-39"}, true},
    {{L"Engineer Zombie",L"工程师丧尸",L"工程師喪屍",L"技師ゾンビ"},
     {"zombie-35", "zombie-36", "zombie-42"}, true},
    {{L"Antarctic Zombie",L"南极基地丧尸",L"南極基地喪屍",L"南極基地ゾンビ"},
     {"zombie-04", "zombie-21", "zombie-34"}, true},
    {{L"HCF Zombie",L"HCF 丧尸",L"HCF 喪屍",L"HCFゾンビ"},
     {"zombie-40", "zombie-41"}, true},
};

static_assert([] {
    unsigned count=0;
    for(const auto &group:recvx_appearance_groups)
        for(const char *value:group.keys)if(value)++count;
    return count==RECVX_PLAYER_APPEARANCE_COUNT;
}(), "Update the appearance menu when adding a model");

class RecvxHostConsole {
public:
    using Edits=std::map<std::string,std::string>;
    static const std::vector<std::string> &setting_keys();
    static const std::vector<std::string> &appearance_keys();
    static std::wstring setting_help(const std::string &key);
    static std::wstring decode(const std::string &text);
    static std::string encode(const std::wstring &text);
    static bool load_config(const std::filesystem::path &,const std::vector<std::wstring> &,
                            RecvxKeyboardConfig &,Edits &,std::string &error);
    bool initialize(const std::filesystem::path &,const RecvxKeyboardConfig &,const Edits &launch={});
    bool open() const {return open_;}
    void toggle();
    void character(wchar_t,RecvxKeyboardConfig &,const std::function<void()> &apply);
    void key(unsigned,RecvxKeyboardConfig &,const std::function<void()> &apply);
    void publish(RecvxHostOverlay &,unsigned width,unsigned height);
    void synchronize(const RecvxKeyboardConfig &);
    void reject_story_cast(RecvxKeyboardConfig &,const RecvxStoryCast &installed);
    void changed_hotkey(const RecvxKeyboardConfig &,const char *key);
    enum class SaveResult { Saved, Invalid, External, WriteFailed, NoFile, Conflict };
    struct Option {std::string value;bool live;};
    Option option(const RecvxKeyboardConfig &config,const std::string &key) const;
    Edits grade_preview(const std::string &preset) const;
    SaveResult save_options(RecvxKeyboardConfig &config,const Edits &edits,const Edits &expected);
    bool has_ini() const {return !path_.empty();}
    // The callback queues mutations; console rendering never restores a room.
    void bind_state_handler(const std::function<std::wstring(const RecvxStateCommand &)> &handler) { state_handler_=handler; }
    // The host loop calls this after the model transaction, outside the window callback.
    bool appearance_pending() const {return appearance_pending_;}
    SaveResult appearance_feedback(bool accepted,RecvxPlayerAppearance requested,const char *error);
private:
    bool open_=false;size_t cursor_=0,history_index_=0,scroll_=0;
    std::wstring input_,draft_;
    std::vector<std::wstring> history_;
    struct Output {std::string command,key,value;int kind=0;};
    std::deque<Output> output_;
    std::filesystem::path path_;
    std::string original_;
    Edits changes_,launch_;
    Edits projected(const Edits &pending,const Edits &replaced={}) const;
    bool project_live(const std::string &text,const RecvxKeyboardConfig &config,
                      const Edits &pending,const Edits &replaced,RecvxKeyboardConfig &next) const;
    bool render_edited_=false;
    SaveResult write_ini(const std::string &text);
    RecvxKeyboardConfig staged_=recvx_keyboard_defaults();
    std::function<std::wstring(const RecvxStateCommand &)> state_handler_;
    RecvxPlayerAppearance accepted_appearance_=RECVX_PLAYER_APPEARANCE_ORIGINAL;
    bool appearance_pending_=false,save_appearance_on_accept_=false;
    void execute(RecvxKeyboardConfig &,const std::function<void()> &);
    void append(int,const std::string &command={},const std::string &key={},const std::string &value={});
    std::wstring describe(const Output &) const;
};
