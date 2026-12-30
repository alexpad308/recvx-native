#include "platform/pc/modern/app/host_console.h"
#include "platform/pc/modern/app/ui_text.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/room_directory.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <locale>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace {
std::wstring wide(const std::string &s) {
    if(s.empty())return {};
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(count<=0)return {};
    std::wstring result(static_cast<size_t>(count),L'\0');
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),result.data(),count)==count?result:std::wstring();
}
std::string narrow(const std::wstring &s) {
    if(s.empty())return {};
    const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
    if(count<=0)return {};
    std::string result(static_cast<size_t>(count),'\0');
    return WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),result.data(),count,nullptr,nullptr)==count?result:std::string();
}
const wchar_t *tr(const wchar_t *en,const wchar_t *zh,const wchar_t *ja) {return recvx_host_localized(en,zh,ja);}
// console numbers are ASCII only: the whole line is rejected above 0x7f except paths.
bool number(const std::string &text,unsigned &out) {
    if(text.empty()||text.size()>4)return false;
    unsigned value=0;
    for(char c:text) {if(c<'0'||c>'9')return false;value=value*10u+unsigned(c-'0');}
    out=value;return true;
}
std::wstring atlas_text(const char *ja,const char *zh,const char *en) {
    const auto language=recvx_ui_language();
    if(language==RecvxUiLanguage::TraditionalChinese) {
        const auto simplified=wide(zh);
        return tr(L"",simplified.c_str(),L"");
    }
    if(recvx_ui_language_extended(language)) {
        const auto name=wide(en);
        return recvx_ui_extended_label(name.c_str());
    }
    return wide(language==RecvxUiLanguage::Chinese?zh:language==RecvxUiLanguage::Japanese?ja:en);
}
std::wstring teleport_refusal(int result) {
    if(result==-1)return tr(L"Teleport unavailable: no live game session.",L"无法传送：当前没有运行中的游戏。",L"テレポート不可：実行中のゲームがありません。");
    if(result==-2)return tr(L"Teleport refused: a door transition is running.",L"拒绝传送：正在门转场中。",L"拒否：ドア遷移中です。");
    if(result==-3)return tr(L"Teleport refused: another teleport is still in flight.",L"拒绝传送：上一次传送还没完成。",L"拒否：別のテレポートが進行中です。");
    return tr(L"Room or entrance unavailable in this mode.",L"当前模式下无法选择该房间或入口。",L"このモードではこの部屋または入口を選べません。");
}
std::wstring chapter_label(unsigned index) {
    const RecvxRoomChapter *chapter=recvx_room_chapter(index);
    if(!chapter)return L"";
    return atlas_text(chapter->name_ja,chapter->name_zh,chapter->name_en);
}
unsigned visible_rooms(unsigned first,unsigned count) {
    unsigned total=0;
    for(unsigned i=0;i<count;++i)if(recvx_room_travel_visible(first+i))++total;
    return total;
}
std::wstring dir_label(unsigned index) {
    const RecvxRoomDirectoryEntry *entry=recvx_room_directory_entry(index);
    if(!entry)return L"";
    wchar_t key[16];
    swprintf_s(key,L"RM%u%02u%u",unsigned(entry->stage),unsigned(entry->room),unsigned(entry->room_case));
    const std::wstring name=recvx_host_room_label(entry->stage,entry->room,entry->room_case);
    const auto *route=recvx_room_route(index);
    const auto note=route && !route->positions?tr(L" (preview only)",L"（仅预览）",L"（プレビューのみ）"):L"";
    return std::wstring(key)+L"  "+name+note;
}
struct Setting {std::string key;const wchar_t *en,*zh,*ja;bool live;const wchar_t *tw=nullptr;};
const char *actions[]={"l2","r2","l1","r1","triangle","circle","cross","square","select","l3","r3","start","up","right","down","left"};
const char *axes[]={"left_x","left_y","right_x","right_y"};
struct FontKey {std::string key;unsigned language,region,field;};
const std::vector<FontKey> &font_keys() {
    static const auto keys=[] {
        std::vector<FontKey> result;
        constexpr const char *languages[]={"en","zh","ja","zh_tw"};
        constexpr const char *fields[]={"","_file","_weight"};
        for(unsigned l=0;l<4;++l)for(unsigned r=0;r<unsigned(RecvxUiRegion::Count);++r)
            for(unsigned f=0;f<3;++f)
                result.push_back({std::string("ui.font_")+languages[l]+recvx_ui_regions[r]+fields[f],l,r,f});
        return result;
    }();
    return keys;
}
bool text_setting(const std::string &key) {
    return key.rfind("ui.font_",0)==0 || key=="ui.text_catalog" || key=="postprocess.lut_path";
}
std::vector<Setting> settings()
{
    std::vector<Setting> result={
        {"overlay.fps_row",L"FPS row: -1 first, 0..31 below",L"FPS行位：-1首行，0..31依次向下",L"FPS行：-1が先頭、0..31がその下",true},
        {"overlay.input_row",L"Input hint row: -1 first, 0..31 below",L"输入提示行位：-1首行，0..31依次向下",L"入力通知の行：-1が先頭、0..31がその下",true},
        {"ui.language",L"UI language: auto, en, zh-CN, zh-TW, ja, fr, de, es, ru, ko, it, pt-BR, pl, tr, uk, es-419, pt-PT, cs, ar",L"界面语言：auto、en、zh-CN、zh-TW、ja、fr、de、es、ru、ko、it、pt-BR、pl、tr、uk、es-419、pt-PT、cs、ar",L"表示言語：auto, en, zh-CN, zh-TW, ja, fr, de, es, ru, ko, it, pt-BR, pl, tr, uk, es-419, pt-PT, cs, ar",true},
        {"audio.output",L"Output mix, stereo or mono. Mono combines both channels.",
            L"声音输出可选 stereo 立体声或 mono 单声道。",L"音声出力。stereo はステレオ、mono はモノラル。",true,
            L"聲音輸出可選 stereo 立體聲或 mono 單聲道。"},
        {"movies.hd",L"HD movies: true/false; next movie; missing/invalid replacement uses original",L"高清影片：true/false；下部影片生效，缺失或无效时使用原版",L"HD動画：true/false。次の動画から適用。未配置・無効時は原版",true},
        {"ui.subtitles",L"Dialogue/narration subtitles: auto/true/false",L"对白/解说字幕：auto/true/false",L"台詞・ナレーション字幕：auto/true/false",true,
            L"對白/解說字幕：auto/true/false"},
        {"ui.text_catalog",L"Text catalog file (restart)",L"文本目录文件，重启生效",L"テキストファイル（再起動）",false},
        {"postprocess.lut_path",L"Color LUT file, empty disables (restart)",L"调色 LUT 文件，留空关闭，重启生效",L"LUT ファイル。空欄で解除（再起動）",false},
        {"keyboard.soft_reset",L"Soft reset keys or None",L"软复位键，None 禁用",L"ソフトリセットキー。None で解除",true},
        {"hotkeys.fps_overlay",L"FPS shortcut or None",L"帧率显示快捷键，None 禁用",L"FPS 表示キー。None で解除",true},
        {"hotkeys.door_skip",L"Door mode shortcut or None",L"过门模式快捷键，None 禁用",L"ドア省略キー。None で解除",true},
        {"hotkeys.handgun_headshots",L"Handgun boost shortcut or None",L"手枪强化快捷键，None 禁用",L"ハンドガン強化キー。None で解除",true},
        {"hotkeys.head_gore",L"Headshot effect shortcut or None",L"爆头表现快捷键，None 禁用",L"ヘッドショット演出キー。None で解除",true},
        {"debug.fps_overlay",L"Presentation FPS counter: true/false",L"显示实际呈现帧率：true/false",L"描画FPS表示：true/false",true},
#ifndef RECVX_DISTRIBUTION
        {"debug.shadow_lighting",L"Character shadow light debug geometry/text: true/false",L"人物阴影光源/方向调试绘制与文字：true/false",L"人物影の光源・方向デバッグ表示：true/false",true},
#ifdef _DEBUG
        {"debug.aim_ray",L"Show shot rays and hit markers in shoulder view. (true/false)",L"越肩瞄准时显示射击路径和命中标记。可选 true/false",L"肩越し照準時に弾道と命中位置を表示します。true/false",true,L"越肩瞄準時顯示射擊路徑和命中標記。可選 true/false"},
#endif
#endif
        {"gameplay.player_appearance",L"Switch character or model. Close Home to apply, then reopen to save. original restores the story character.",L"切换操作角色或外观。按 Home 关闭控制台后生效，切换成功后可重新打开并用 save 保存。original 恢复剧情角色。",L"操作キャラクターまたは外見を切り替えます。Home で閉じると反映されます。切り替え後に再度開いて save で保存できます。original で本編のキャラクターに戻します。",true},
        {"gameplay.mouse_sensitivity",L"Mouse look and aim, 25–300 percent",L"鼠标镜头与瞄准灵敏度，25–300%",L"マウス視点と照準感度 25–300%",true},
        {"gameplay.mouse_invert_x",L"Invert mouse look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的鼠标方向。",L"肩越しの視点移動と照準、スコープでマウス操作を反転します。",true,L"反轉越肩觀察、舉槍和開鏡時的滑鼠方向。"},
        {"gameplay.mouse_invert_y",L"Invert mouse look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的鼠标方向。",L"肩越しの視点移動と照準、スコープでマウス操作を反転します。",true,L"反轉越肩觀察、舉槍和開鏡時的滑鼠方向。"},
        {"gameplay.stick_move_invert_x",L"Invert stick movement in classic 3D and shoulder view only.",L"仅反转经典 3D 和越肩模式下的摇杆移动。",L"クラシックの3D移動と肩越し移動でのみスティック操作を反転します。",true,L"僅反轉經典 3D 和越肩模式下的搖桿移動。"},
        {"gameplay.stick_move_invert_y",L"Invert stick movement in classic 3D and shoulder view only.",L"仅反转经典 3D 和越肩模式下的摇杆移动。",L"クラシックの3D移動と肩越し移動でのみスティック操作を反転します。",true,L"僅反轉經典 3D 和越肩模式下的搖桿移動。"},
        {"gameplay.stick_look_invert_x",L"Invert stick look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的摇杆方向。",L"肩越しの視点移動と照準、スコープでスティック操作を反転します。",true,L"反轉越肩觀察、舉槍和開鏡時的搖桿方向。"},
        {"gameplay.stick_look_invert_y",L"Invert stick look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的摇杆方向。",L"肩越しの視点移動と照準、スコープでスティック操作を反転します。",true,L"反轉越肩觀察、舉槍和開鏡時的搖桿方向。"},
        {"gameplay.classic_default_run",L"Default movement in classic view. Run switches speeds.",L"经典视角下的默认移动方式。用跑步键切换走跑。",L"従来視点の通常移動。走行ボタンで歩きと走りを切り替えます。",true,L"經典視角下的預設移動方式。用跑步鍵切換走跑。"},
        {"gameplay.classic_run_toggle",L"Classic run toggle instead of hold",L"经典跑步切换，关闭为长按",L"従来の走行切替、オフで長押し",true},
        {"gameplay.classic_3d_default_run",L"Classic 3D movement. Choose walk or run for the left stick and keypad.",L"设置经典视角下左摇杆和小键盘 3D 移动的默认速度。",L"左スティックとテンキーでの3D移動時に歩くか走るかを選びます。",true,L"設定經典視角下左搖桿和數字鍵盤 3D 移動的預設速度。"},
        {"gameplay.classic_3d_run_toggle",L"Classic 3D run. Tap Run to switch speeds or hold it for a temporary change.",L"经典 3D 移动时，点按跑步键切换走跑，或仅在按住时改变速度。",L"3D移動中に走行ボタンで切り替えるか、押している間だけ変更します。",true,L"經典 3D 移動時，點按跑步鍵切換走跑，或僅在按住時改變速度。"},
        {"gameplay.modern_default_run",L"Default movement in modern view. Run switches speeds.",L"现代视角下的默认移动方式。用跑步键切换走跑。",L"モダン視点の通常移動。走行ボタンで歩きと走りを切り替えます。",true,L"現代視角下的預設移動方式。用跑步鍵切換走跑。"},
        {"gameplay.modern_run_toggle",L"Modern run toggle instead of hold",L"现代跑步切换，关闭为长按",L"モダン走行切替、オフで長押し",true},
        {"gameplay.adaptive_triggers",L"Weapon resistance on supported triggers in modern controls",L"现代模式按武器调整自适应扳机阻力",L"モダン操作で武器に応じてトリガーの重さを調整",true},
        {"gameplay.modern_saves",L"Default room snapshots use RCtrl + 0–9 to load, RAlt + 1–7 to save.",L"进房快照默认右 Ctrl 加 0–9 读档，右 Alt 加 1–7 存档。",L"右 Ctrl＋0–9 で読込、右 Alt＋1–7 で保存。",true},
        {"gameplay.shoulder_view",L"Over-the-shoulder camera and free aim. true/false",L"越肩视角、自由移动和摇杆瞄准。true/false",L"肩越し視点と自由照準。true/false",true},
        {"gameplay.auto_shoulder_swap",L"Switch shoulders if your view is blocked while aiming. Turn off for manual switching only.",L"瞄准时视野受阻会自动换肩。关闭后仅手动换肩，仍会贴墙收近。",L"照準中に視界が遮られると自動で肩を切り替えます。オフでも手動で切り替えられます。",true,L"瞄準時視野受阻會自動換肩。關閉後僅手動換肩，仍會貼牆拉近。"},
        {"hotkeys.hd_textures",L"HD world shortcut (F11 by default, None to disable)",L"切换高清场景与角色。默认 F11，None 禁用",L"高解像度テクスチャの切替。標準 F11、None で無効",true,L"切換高畫質場景與角色。預設 F11，None 停用"},
        {"hotkeys.shoulder_view",L"View shortcut or None",L"切换越肩视角。默认 F10，None 禁用",L"肩越し視点の切替。標準 F10、None で無効",true},
        {"gameplay.auto_skip_doors",L"Door skip: off/manual/auto",L"跳过开门：off 关闭 / manual 手动 / auto 自动",L"ドア演出：off 無効 / manual 手動 / auto 自動",true},
        {"gameplay.terminal_keyboard",L"Type terminal passwords with the keyboard (true/false)",L"用键盘直接输入终端密码（true/false）",L"キーボードで端末に直接入力（true/false）",true},
        {"gameplay.auto_skip_cutscenes",L"Skip cutscenes automatically. Unskippable scenes fast-forward.",L"自动跳过剧情，无法直接跳过时快进（true/false）",L"イベントを自動スキップ。省略できない場面は早送りします。",true},
        {"gameplay.quick_weapons",L"Tap 1-4 or D-pad to equip, empty to unequip. Hold to edit",L"现代模式短按 1–4 或十字键切换，空槽卸装，长按编辑",L"肩越しで 1–4・十字キーで切替、空き枠で装備解除、長押しで編集",true},
        {"gameplay.speedrun_timer",L"Show IGT, RTA, practice LRT and room splits",L"显示速攻计时与房间分段",L"タイムと部屋ごとの区間記録を表示",true},
        {"gameplay.speedrun_layout",L"Choose the in-game panel, separate window or both (compact|full|window|both)",L"选择游戏内面板、独立窗口或同时显示 (compact|full|window|both)",L"ゲーム内、別ウィンドウ、または両方に表示します (compact|full|window|both)",true},
        {"gameplay.speedrun_route",L"Applies next run. Battle uses its own route. Custom reads personal/route.txt (chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom)",L"下一局生效。战斗模式单独分段。自定义读取 personal/route.txt (chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom)",L"次のプレイから反映。バトルは専用、自作は personal/route.txt (chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom)",true},
        {"gameplay.speedrun_position",L"Position of the in-game timer (right|left)",L"设置游戏内计时面板的位置 (right|left)",L"ゲーム内のタイマー位置を選びます (right|left)",true},
        {"gameplay.speedrun_opacity",L"Opacity of the in-game panel (90|100|75|60|45)",L"调节游戏内面板的不透明度 (90|100|75|60|45)",L"ゲーム内の表示濃度を選びます (90|100|75|60|45)",true},
        {"gameplay.speedrun_link",L"Mirror next run to matching local LiveSplit Server",L"下一局联动本机相同路线的 LiveSplit",L"次回から同じルートの LiveSplit と連携",true},
        {recvx_wii_keys[0],L"Darkside Claire (0/1/2)",L"暗黑历代记 克莱尔（0/1/2）",L"ダークサイド クレア（0/1/2）",true,L"黑暗編年史 克蕾兒（0/1/2）"},
        {recvx_wii_keys[1],L"Darkside Chris (0/1/2)",L"暗黑历代记 克里斯（0/1/2）",L"ダークサイド クリス（0/1/2）",true,L"黑暗編年史 克里斯（0/1/2）"},
        {recvx_wii_keys[2],L"Darkside Steve (0/1/2)",L"暗黑历代记 史蒂夫（0/1/2）",L"ダークサイド スティーブ（0/1/2）",true,L"黑暗編年史 史提夫（0/1/2）"},
        {recvx_wii_keys[3],L"Darkside Alfred (0/1)",L"暗黑历代记 阿尔弗雷德（0/1）",L"ダークサイド アルフレッド（0/1）",true,L"黑暗編年史 阿爾弗雷德（0/1）"},
        {recvx_wii_keys[4],L"Darkside Alexia · Dress (0/1)",L"暗黑历代记 阿莱克西亚 · 裙装（0/1）",L"ダークサイド アレクシア・ドレス（0/1）",true,L"黑暗編年史 亞蕾克西亞 · 裙裝（0/1）"},
        {recvx_wii_keys[5],L"Darkside Alexia · First form (0/1)",L"暗黑历代记 阿莱克西亚 · 第一形态（0/1）",L"ダークサイド アレクシア・第一形態（0/1）",true,L"黑暗編年史 亞蕾克西亞 · 第一形態（0/1）"},
        {"gameplay.dc_duel",L"Original Wesker duel on room entry (true/false)",L"下次进房使用初版对决（true/false）",L"次の入場で初期版の対決（true/false）",true,L"下次進房使用初版對決（true/false）"},
        {"gameplay.claire_costume",L"Claire story costume (auto/default/alternate)",L"克莱尔剧情服装（auto/default/alternate）",L"クレアの本編衣装（auto/default/alternate）",true,L"克蕾兒劇情服裝（auto/default/alternate）"},
        {"gameplay.dc_steve",L"Dreamcast Steve hair and pictures on next resource load (true/false)",L"初版史蒂夫发型和配图，下次载入资源生效（true/false）",L"初期版スティーブの髪型と画像。次の読み込みから反映（true/false）",true},
        {"gameplay.dc_wesker",L"Dreamcast Wesker Battle photos and results (true/false)",L"初版威斯克选人照和结算图（true/false）",L"初期版ウェスカーの選択写真とリザルト画像（true/false）",true},
        {"gameplay.skip_intro",L"Skip logos and opening video on next launch (true/false)",L"下次启动跳过标志和开场影片（true/false）",L"次の起動時にロゴとオープニングを省略（true/false）",true},
        {"handgun_kills.all",L"Global handgun test for supported enemies. Use help on each enemy key to see its hit threshold. When off, use individual switches.",L"已接入敌人的全局手枪测试。各敌人的命中阈值见独立项帮助。关闭后按独立开关生效。",L"対応済みの敵へのハンドガンテスト。必要な命中数は各敵の設定ヘルプを参照。オフ時は個別設定が有効。",true},
        {"gameplay.invincible",L"Ignore player hits and instant death. Overrides lock_hp. true/false",L"无敌，免受攻击和即死，优先于锁血。true/false",L"無敵。攻撃と即死を無効化。HP固定より優先。true/false",true},
        {"gameplay.lock_hp",L"off/full/caution/one. Full prevents poison. Floors of 30/1 HP allow poison. All active modes prevent instant death.",L"off 关闭，full 始终满血并免疫中毒，caution 橙血保底（30），one 1 血保底。两种保底均可中毒，开启后均防即死。",L"off 無効、full 常に全快・毒無効、caution HP30 保障、one HP1 保障。保障時は毒有効。全モードで即死を防止（off を除く）。",true},
        {"gameplay.enemy_health",L"Show enemy HP continuously or for 3 seconds after damage. (always|damaged|off)",L"持续显示敌人血量，或在敌人受伤后显示 3 秒。 (always|damaged|off)",L"敵のHPを常に表示するか、ダメージを受けてから3秒間表示します。 (always|damaged|off)",true,L"持續顯示敵人血量，或在敵人受傷後顯示 3 秒。 (always|damaged|off)"},
        {"gameplay.enemy_health_style",L"Show a bar, remaining HP or both above each enemy. (both|bar|number)",L"在敌人头顶显示血条、剩余生命值或两者。 (both|bar|number)",L"敵の頭上にゲージ、残りHP、または両方を表示します。 (both|bar|number)",true,L"在敵人頭頂顯示血條、剩餘生命值或兩者。 (both|bar|number)"},
        {"gameplay.enemy_damage_numbers",L"Enabling enemy HP also turns on damage numbers. You can toggle them separately. (true/false)",L"开启敌人血量时一并开启伤害数字，之后可单独开关。 (true/false)",L"敵のHPを表示するとダメージ数値もオンになります。個別に変更できます。 (true/false)",true,L"開啟敵人血量時同時開啟傷害數字，之後可單獨開關。 (true/false)"},
        {"gameplay.infinite_healing",L"Keep healing items after use. Mixing still consumes ingredients.",L"使用恢复药品时不消耗，合成仍消耗材料。",L"回復アイテムは使用しても減りません。調合時は材料を消費します。",true,L"使用恢復藥品時不消耗，合成仍消耗材料。"},
        {"gameplay.infinite_ammo",L"Unlimited shots without consuming loaded ammo. true/false",L"无限弹，射击不消耗已装弹药。true/false",L"弾数無限。発射しても装填弾を消費しない。true/false",true},
        {"gameplay.handgun_random_headshot",L"Bullet critical kills for zombies/dogs: true/false (handgun_kills takes priority)",L"丧尸/犬类概率致死：true/false（handgun_kills优先）",L"ゾンビ・犬への確率即死：true/false（handgun_killsが優先）",true},
        {"graphics.enhanced_lighting",L"Enhanced world lighting (true/false)",L"增强场景光照（true/false）",L"シーンの照明強化（true/false）",true},
        {"graphics.lighting_quality",L"Local light budget (low/medium/high/ultra)",L"局部光源数量（low/medium/high/ultra）",L"局所光源の数（low/medium/high/ultra）",true},
        {"graphics.reduced_fog",L"Reduce fog per camera, room average over the shoulder: true/false",L"按镜头减淡雾气，越肩取房间平均值：true/false",L"カメラごとの霧の軽減（肩越しは部屋ごとに一定）：true/false",true,
            L"按鏡頭減淡霧氣，越肩取房間平均值：true/false"},
        {"graphics.character_shadows",L"silhouette/original (mutually exclusive; default silhouette)",L"silhouette人物轮廓 / original原版（互斥，默认silhouette）",L"輪郭silhouette / original（排他、既定silhouette）",true},
        {"graphics.hunter_decapitation",L"Hunter finisher decapitation: true/false",L"猎杀者首狩断头效果：true/false",L"ハンターの首狩り演出：true/false",true},
        {"graphics.head_gore",L"Headshot presentation: true/false",L"爆头表现：true/false",L"ヘッドショット表現：true/false",true},
        {"keyboard.enabled",L"Keyboard game input: true/false",L"键盘游戏输入：true/false",L"キーボード操作：true/false",true},
        {"controller.region",L"Pad defaults: auto (Windows UI), jp (Circle confirms), us (Cross confirms). Custom rows take priority.",
            L"手柄默认键位。auto 跟随系统，jp 圆圈确认，us 叉确认。自定义键位优先。",
            L"パッド初期設定。auto は OS に従う、jp は○決定、us は×決定。個別設定を優先。",true,
            L"控制器預設按鍵。auto 跟隨系統，jp 圓圈確認，us 叉確認。自訂按鍵優先。"},
        {"controller.vibration",L"Motor vibration, true or false. Adaptive triggers are separate.",
            L"手柄震动可选 true 或 false，自适应扳机单独设置。",L"パッド振動は true または false。トリガーは別設定。",true,
            L"控制器震動可選 true 或 false，自適應扳機可單獨設定。"},

        {"controller.enabled",L"Controller game input: true/false",L"手柄游戏输入：true/false",L"コントローラー操作：true/false",true},
        {"controller.switch_hint",L"Input switch notification: true/false",L"输入切换提示：true/false",L"入力切替通知：true/false",true},
        {"controller.device",L"Controller selection (default or local key)",L"指定手柄（default 或本机设备键）",L"パッド選択（default またはローカルキー）",true,L"指定控制器（default 或本機裝置鍵）"},
        {"controller.backend",L"Controller driver: auto/xinput/directinput",L"手柄驱动：auto/xinput/directinput",L"入力ドライバー：auto/xinput/directinput",false},
        {"controller.device_index",L"Controller index: 0..15",L"手柄序号：0..15",L"デバイス番号：0..15",false},
        {"controller.deadzone",L"Stick dead zone: 0..50 percent",L"摇杆死区：0..50%",L"スティックのデッドゾーン：0..50%",true},
        {"controller.trigger_threshold",L"Trigger threshold: 1..99 percent",L"扳机阈值：1..99%",L"トリガーしきい値：1..99%",true},
        {"display.offset_x",L"Horizontal offset from -10 to 10. Positive moves right, 0 centers.",
            L"画面水平位置 -10 到 10，正值向右，0 居中。",L"画面の横位置 -10～10。正の値は右、0 は中央。",true,
            L"畫面水平位置 -10 到 10，正值向右，0 置中。"},
        {"display.offset_y",L"Vertical offset from -10 to 10. Positive moves down, 0 centers.",
            L"画面垂直位置 -10 到 10，正值向下，0 居中。",L"画面の縦位置 -10～10。正の値は下、0 は中央。",true,
            L"畫面垂直位置 -10 到 10，正值向下，0 置中。"},
        {"display.render_fps",L"Presentation limit: 0 (unlimited), 30..240",L"呈现帧率上限：0（无限制）、30..240",L"描画上限：0（無制限）、30..240",true},
        {"display.resolution",L"Window size: WIDTHxHEIGHT or INI preset",L"窗口尺寸：宽x高或INI预设",L"ウィンドウサイズ：幅x高さ、またはINIプリセット",true},
        {"display.aspect",L"Aspect: 16:9 (default), 4:3. Missing HD artwork forces 4:3.",L"画幅：16:9（默认）或 4:3。缺少高清素材时使用 4:3。",L"画面比率：16:9（既定）または 4:3。HD 素材がない場合は 4:3。",true},
        {"display.fullscreen",L"Borderless fullscreen: true/false",L"无边框全屏：true/false",L"ボーダーレス全画面：true/false",true},
        {"graphics.backend",L"Graphics API: d3d11/d3d12/vulkan",L"图形接口：d3d11/d3d12/vulkan",L"描画API：d3d11/d3d12/vulkan",false},
        {"graphics.internal_resolution",L"Scene size: WIDTHxHEIGHT or INI preset",L"场景渲染尺寸：宽x高或INI预设",L"内部解像度：幅x高さ、またはINIプリセット",true},
        {"graphics.msaa_samples",L"MSAA samples: 1/2/4/8",L"MSAA采样：1/2/4/8",L"MSAAサンプル数：1/2/4/8",false},
        {"graphics.fxaa",L"FXAA: true/false",L"FXAA抗锯齿：true/false",L"FXAA：true/false",false},
        {"graphics.temporal_aa",L"Temporal AA: off/taa/dlss/dlaa/xess",L"时域抗锯齿：off/taa/dlss/dlaa/xess",L"時間AA：off/taa/dlss/dlaa/xess",false},
        {"graphics.upscaler",L"Spatial upscaler: off/fsr1",L"空间放大：off/fsr1",L"空間アップスケーラー：off/fsr1",false},
        {"graphics.dlss_quality",L"quality/balanced/performance/ultra_performance",L"quality/balanced/performance/ultra_performance",L"quality/balanced/performance/ultra_performance",false},
        {"graphics.xess_quality",L"quality/balanced/performance/ultra_performance",L"quality/balanced/performance/ultra_performance",L"quality/balanced/performance/ultra_performance",false},
        {"graphics.fsr_quality",L"quality/balanced/performance",L"quality/balanced/performance",L"quality/balanced/performance",false},
        {"textures.hd_ui",L"HD interface and backgrounds (true/false). Off uses 4:3 after restart.",L"高清界面与背景（true/false）。关闭后重启使用 4:3。",L"HD UI と背景（true/false）。オフで再起動後は 4:3。",false,L"高畫質介面與背景（true/false）。關閉後重新啟動使用 4:3。"},
        {"textures.hd",L"Use installed HD world textures (true/false)",L"使用已安装的高清场景与角色贴图（true/false）",L"導入済みの高解像度テクスチャを使用（true/false）",true,L"使用已安裝的高畫質場景與角色貼圖（true/false）"},
        {"textures.filter",L"World texture filter: authored/nearest/linear",L"场景纹理过滤：authored/nearest/linear",L"テクスチャフィルター：authored/nearest/linear",false},
        {"textures.anisotropy",L"Anisotropic filtering: 1/2/4/8/16",L"各向异性过滤：1/2/4/8/16",L"異方性フィルター：1/2/4/8/16",false},
        {"postprocess.preset",L"original/neutral/balanced/shadow_clarity",L"original/neutral/balanced/shadow_clarity",L"original/neutral/balanced/shadow_clarity",true},
        {"postprocess.enabled",L"Scene grading: true/false",L"场景调色：true/false",L"シーン色調補正：true/false",true},
        {"postprocess.movies",L"Grade movies: true/false",L"影片调色：true/false",L"動画色調補正：true/false",true},
        {"postprocess.movie_focus",L"Feather movie grading at the edges: true/false",L"影片调色边缘柔化聚焦：true/false",L"動画の周辺を滑らかに減光：true/false",true}
    };
    for(const auto *key:recvx_jacket_keys)
        result.push_back({key,L"Jacket (auto/true/false). Wii models take priority.",L"外套（auto/true/false）。Wii 模型优先。",L"防寒着（auto/true/false）。Wiiモデルを優先。",true,L"外套（auto/true/false）。Wii 模型優先。"});
    for(const auto *key:recvx_npc_keys)
        result.push_back({key,L"Story NPC appearance. original restores the actor.",L"剧情配角外观。original 恢复原角色。",L"本編のNPCの外見。original で元に戻します。",true,L"劇情配角外觀。original 恢復原角色。"});
    for(const auto &font:font_keys())
        result.push_back({font.key,font.field==0?L"Font family":font.field==1?L"Font file":L"Font weight 100–1000",
            font.field==0?L"字体族名":font.field==1?L"字体文件":L"字重 100–1000",
            font.field==0?L"フォント名":font.field==1?L"フォントファイル":L"太さ 100–1000",false,
            font.field==0?L"字型名稱":font.field==1?L"字型檔案":L"字重 100–1000"});
#define RECVX_CONSOLE_HANDGUN(name, id, three_hits) \
    result.push_back({"handgun_kills." #name, \
        (three_hits) ? L"3 accepted handgun hits when all=false." : L"1 accepted handgun hit when all=false.", \
        (three_hits) ? L"all=false 时，三次有效手枪命中致死。" : L"all=false 时，一次有效手枪命中致死。", \
        (three_hits) ? L"all=false 時はハンドガンの有効命中3発。" : L"all=false 時はハンドガンの有効命中1発。",true});
    RECVX_HANDGUN_ENEMIES(RECVX_CONSOLE_HANDGUN)
#undef RECVX_CONSOLE_HANDGUN
    result.push_back({"states.history_limit",L"Autosaves to keep, excluding favorites. 3/10/30/100/unlimited",L"自动快照保留数量，收藏不计入。3/10/30/100/unlimited",L"お気に入りを除く自動保存数。3/10/30/100/unlimited",true,L"自動快照保留數量，收藏不計入。3/10/30/100/unlimited"});
    result.push_back({"states.history_key",L"Open save history in game. None disables.",L"游戏中打开存档历史。None 禁用。",L"ゲーム中に保存履歴を開く。None で無効。",true,L"遊戲中開啟存檔歷史。None 停用。"});
    result.push_back({"states.autosave",L"Room autosaves fill 8, 9, then 0. Once full, 0 holds the newest. (true/false)",L"进房自动快照依次写入 8、9、0 槽。写满后，0 槽最新。（true/false）",L"入室時に８、９、０の順に自動保存。以降は０が最新です。（true/false）",true});
    result.push_back({"states.protect_auto",L"Block manual saves in slots 8, 9 and 0. (true/false)",L"禁止手动覆盖自动槽 8、9、0。（true/false）",L"スロット８、９、０への手動保存を禁止します。（true/false）",true});
    result.push_back({"states.overlay",L"Show the autosave notice and preview. (true/false)",L"显示自动快照提示与底部预览。（true/false）",L"自動保存の通知とプレビューを表示します。（true/false）",true});
    result.push_back({"states.directory",L"State directory, relative to this INI; active after the next request",L"快照目录，相对当前INI；下次请求使用新目录",L"INI基準の保存先。次の要求から使用",true});
    for(unsigned slot=0;slot<10;++slot) {
        result.push_back({"states.load_"+std::to_string(slot),L"Load room entry with RCtrl + digit by default. None disables.",L"读取进房快照，默认右 Ctrl 加数字键。None 禁用。",L"入室時の状態を読み込みます。初期設定は右 Ctrl と数字。None で無効。",true});
        result.push_back({"states.save_"+std::to_string(slot),L"Save room entry with RAlt + digit by default. None disables.",L"保存进房快照，默认右 Alt 加数字键。None 禁用。",L"入室時の状態を保存します。初期設定は右 Alt と数字。None で無効。",true});
    }
    for(const auto name:{"previous","next","save_current","load_current"})
        result.push_back({"states."+std::string(name),L"State action chord; Plus/Minus include keypad aliases; None disables",L"快照操作组合键；Plus/Minus包含小键盘；None禁用",L"状態操作キー。Plus/Minusはテンキーも対応。Noneで無効",true});
    for(const auto &p:recvx::post_parameters) {
        const auto key="postprocess."+std::string(p.name);
        if(key=="postprocess.sharpen")
            result.push_back({key,L"Clarity. Negative softens, positive sharpens except with FSR 1",
                L"清晰度。负值柔化，正值锐化。FSR 1 下不额外锐化",L"鮮明度。負でぼかし、正で鮮明化。FSR 1 は追加の鮮明化なし",true});
        else result.push_back({key,L"Image adjustment, validated against the INI range",
            L"画面调节，按 INI 范围校验",L"画質の数値設定。INI の範囲を検証",true});
    }
    for(unsigned p=0;p<4;++p)for(unsigned n=0;n<recvx_control_count;++n)
        result.push_back({recvx_control_key(p,n),
            p<2?L"Three independent slots, e.g. F,Mouse4,None or WheelUp. None clears one slot. default resets the row.":
                L"Three physical bindings, e.g. button4,pov_up,None. None clears one slot. default resets the row.",
            p<2?L"三个独立键位，用逗号分隔。可用 F,Mouse4,None 或 WheelUp，None 清空对应位置，default 恢复本行默认键位。":
                L"三个实体按键，用逗号分隔。可用 button4,pov_up,None，None 清空对应位置，default 恢复本行默认键位。",
            p<2?L"最大3つ。F,Mouse4,None や WheelUp を指定。None で解除、default で行を初期化。":
                L"物理ボタンを最大3つ。例 button4,pov_up,None。None で解除、default で行を初期化。",true});
    for(const auto action:actions) {
        result.push_back({"keyboard."+std::string(action),L"Legacy seed. Explicit classic_keys actions take priority.",L"旧版初始键位，classic_keys 中的独立动作优先。",L"旧設定。classic_keys の個別設定を優先。",true});
        result.push_back({"shoulder_keyboard."+std::string(action),L"Legacy seed. Explicit modern_keys actions take priority.",L"旧版初始键位，modern_keys 中的独立动作优先。",L"旧設定。modern_keys の個別設定を優先。",true});
    }
    result.push_back({"shoulder_keyboard.flashlight",L"Legacy seed for modern_keys.light",L"旧版手电筒初始键位，优先使用 modern_keys.light",L"旧設定。modern_keys.light を優先",true});
    result.push_back({"shoulder_keyboard.reload",L"Legacy seed for modern_keys.reload",L"旧版换弹初始键位，优先使用 modern_keys.reload",L"旧設定。modern_keys.reload を優先",true});
    for(const auto action:actions)result.push_back({"controller."+std::string(action),L"Legacy pad seed. Action profiles take priority.",L"旧版手柄初始键位，独立动作优先。",L"旧設定。パッドの個別設定を優先。",true});
    for(const auto axis:axes)result.push_back({"controller."+std::string(axis),L"Stick axis: x/y/z/rx/ry/rz/slider0/slider1; optional - prefix",L"摇杆轴：x/y/z/rx/ry/rz/slider0/slider1；负号反向",L"スティック軸：x/y/z/rx/ry/rz/slider0/slider1。-で反転",true});
    return result;
}
std::string numeric(float f) {std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(7)<<f;return s.str();}
std::string value(const RecvxKeyboardConfig &c,const std::string &key)
{
    const auto boolean=[](bool b){return std::string(b?"true":"false");};
    if(key.compare(0,7,"states.")==0)return recvx_state_setting_value(c.states,key.substr(7));
    if(key=="overlay.fps_row")return std::to_string(c.fps_row);
    if(key=="overlay.input_row")return std::to_string(c.input_row);
    if(key=="ui.language")return recvx_ui_language_code(c.language);
    if(key=="ui.subtitles")return c.subtitles==RecvxSubtitleMode::Automatic ? "auto" : boolean(c.subtitles==RecvxSubtitleMode::On);
    if(key=="movies.hd")return boolean(c.hd_movies);
    if(key=="audio.output")return c.mono_output?"mono":"stereo";
    if(key=="ui.text_catalog")return narrow(c.text_catalog);
    if(key=="postprocess.lut_path")return narrow(c.graphics.post.lut_path);
    if(key.rfind("ui.font_",0)==0)for(const auto &font:font_keys())if(font.key==key) {
        const auto &style=c.fonts.styles[font.language][font.region];
        if(font.field==2)return style.weight?std::to_string(style.weight):"";
        return narrow(font.field?style.file:style.face);
    }
    if(key=="debug.fps_overlay")return boolean(c.fps_overlay);
#ifndef RECVX_DISTRIBUTION
    if(key=="debug.shadow_lighting")return boolean(c.shadow_lighting_debug);
#ifdef _DEBUG
    if(key=="debug.aim_ray")return boolean(c.aim_debug);
#endif
#endif
    for(unsigned i=0;i<RECVX_NPC_COUNT;++i)
        if(key==recvx_npc_keys[i])return recvx_player_appearance_name(c.npc_appearance[i]);
    for(unsigned i=0;i<c.jackets.size();++i)
        if(key==recvx_jacket_keys[i])return c.jackets[i]<0?"auto":boolean(c.jackets[i]!=0);
    if(key=="gameplay.player_appearance")return recvx_player_appearance_name(c.player_appearance);
    if(key=="gameplay.auto_skip_doors")return c.door_skip_mode<0?"off":c.door_skip_mode?"auto":"manual";
    if(key=="handgun_kills.all")return boolean(c.handgun_kill_all);
#define RECVX_VALUE_HANDGUN(name, id, boss) if(key=="handgun_kills." #name)return boolean((c.handgun_kill_enemies&(1u<<id))!=0);
    RECVX_HANDGUN_ENEMIES(RECVX_VALUE_HANDGUN)
#undef RECVX_VALUE_HANDGUN
    if(key=="gameplay.mouse_sensitivity")return std::to_string(c.mouse_sensitivity);
    if(key=="gameplay.mouse_invert_x")return boolean(c.mouse_invert_x);
    if(key=="gameplay.mouse_invert_y")return boolean(c.mouse_invert_y);
    if(key=="gameplay.stick_move_invert_x")return boolean(c.stick_move_invert_x);
    if(key=="gameplay.stick_move_invert_y")return boolean(c.stick_move_invert_y);
    if(key=="gameplay.stick_look_invert_x")return boolean(c.stick_look_invert_x);
    if(key=="gameplay.stick_look_invert_y")return boolean(c.stick_look_invert_y);
    if(key=="gameplay.classic_default_run")return boolean(c.classic_default_run);
    if(key=="gameplay.classic_run_toggle")return boolean(c.classic_run_toggle);
    if(key=="gameplay.classic_3d_default_run")return boolean(c.classic_3d_default_run);
    if(key=="gameplay.classic_3d_run_toggle")return boolean(c.classic_3d_run_toggle);
    if(key=="gameplay.modern_default_run")return boolean(c.modern_default_run);
    if(key=="gameplay.modern_run_toggle")return boolean(c.modern_run_toggle);
    if(key=="gameplay.adaptive_triggers")return boolean(c.adaptive_triggers);
    if(key=="gameplay.modern_saves")return boolean(c.modern_saves);
    if(key=="gameplay.quick_weapons")return boolean(c.quick_weapons);
    if(key=="gameplay.speedrun_timer")return boolean(c.speedrun_timer);
    if(key=="gameplay.speedrun_link")return boolean(c.speedrun_link);
    if(key=="gameplay.speedrun_layout")return c.speedrun_layout;
    if(key=="gameplay.speedrun_route")return c.speedrun_route;
    if(key=="gameplay.speedrun_position")return c.speedrun_position;
    if(key=="gameplay.speedrun_opacity")return c.speedrun_opacity;
    if(key=="gameplay.dc_duel")return boolean(c.dc_duel);
    if(key=="gameplay.claire_costume")return c.claire_costume<0?"auto":c.claire_costume?"alternate":"default";
    for(unsigned i=0;i<recvx_wii_count;++i)if(key==recvx_wii_keys[i])return std::to_string(c.wii_cast[i]);
    if(key=="gameplay.dc_steve")return boolean(c.dc_steve);
    if(key=="gameplay.dc_wesker")return boolean(c.dc_wesker);
    if(key=="gameplay.skip_intro")return boolean(c.skip_intro);
    if(key=="gameplay.auto_skip_cutscenes")return boolean(c.auto_skip_cutscenes);
    if(key=="gameplay.terminal_keyboard")return boolean(c.terminal_keyboard);
    if(key=="gameplay.shoulder_view")return boolean(c.shoulder_view);
    if(key=="gameplay.auto_shoulder_swap")return boolean(c.auto_shoulder_swap);
    if(key.rfind("hotkeys.",0)==0)for(unsigned i=0;i<unsigned(RecvxHostAction::Count);++i)
        if(key.substr(8)==recvx_host_actions[i])return recvx_keyboard_key_name(c.host_keys[i]);
    if(key=="gameplay.invincible")return boolean(c.invincible);
    if(key=="gameplay.lock_hp")return recvx_hp_protection_name(c.lock_hp);
    if(key=="gameplay.enemy_health")return c.enemy_health;
    if(key=="gameplay.enemy_health_style")return c.enemy_health_style;
    if(key=="gameplay.enemy_damage_numbers")return boolean(c.enemy_damage_numbers);
    if(key=="gameplay.infinite_healing")return boolean(c.infinite_healing);
    if(key=="gameplay.infinite_ammo")return boolean(c.infinite_ammo);
    if(key=="gameplay.handgun_random_headshot")return boolean(c.handgun_random_headshot);
    if(key=="graphics.enhanced_lighting")return boolean(c.enhanced_lighting);
    if(key=="graphics.lighting_quality") {
        const char *levels[]={"low","medium","high","ultra"};
        return levels[c.lighting_quality];
    }
    if(key=="graphics.reduced_fog")return boolean(c.reduced_fog);
    if(key=="graphics.character_shadows")return c.graphics.character_shadows==recvx::CharacterShadows::Silhouette?"silhouette":"original";
    if(key=="graphics.head_gore")return boolean(c.head_gore);
    if(key=="graphics.hunter_decapitation")return boolean(c.hunter_decapitation);
    if(const auto binding=recvx_control_value(c,key);!binding.empty())return binding;
    if(key=="keyboard.enabled")return boolean(c.enabled);
    if(key.rfind("keyboard.",0)==0 || key.rfind("shoulder_keyboard.",0)==0) {
        const bool shoulder=key[0]=='s';
        const auto action=key.substr(key.find('.')+1);
        const unsigned *row=!shoulder && action=="soft_reset" ? c.soft_reset :
            shoulder && action=="flashlight" ? c.shoulder_flashlight :
            shoulder && action=="reload" ? c.shoulder_reload : nullptr;
        for(unsigned j=0;j<16;++j) if(action==actions[j])row=shoulder ? c.shoulder_keys[j] : c.keys[j];
        if(!row)return {};
        std::string names;
        for(unsigned j=0;j<4;++j)if(row[j]) {
            if(!names.empty())names+=",";
            names+=recvx_keyboard_key_name(row[j]);
        }
        return names.empty() ? "None" : names;
    }
    if(key=="controller.region")return c.pad_region;
    if(key=="controller.vibration")return boolean(c.pad_vibration);
    if(key=="controller.enabled")return boolean(c.controller.enabled);
    if(key=="controller.switch_hint")return boolean(c.controller.switch_hint);
    if(key=="controller.device")return c.controller.device;
    if(key=="controller.backend")return c.controller.backend==0?"auto":c.controller.backend==1?"xinput":"directinput";
    if(key=="controller.device_index")return std::to_string(c.controller.device_index);
    if(key=="controller.deadzone")return std::to_string(c.controller.deadzone);
    if(key=="controller.trigger_threshold")return std::to_string(c.controller.trigger_threshold);
    for(unsigned i=0;i<16;++i)if(key=="controller."+std::string(actions[i]))return c.controller.bindings[i];
    for(unsigned i=0;i<4;++i)if(key=="controller."+std::string(axes[i]))return c.controller.axes[i];
    if(key=="display.render_fps")return std::to_string(c.render_fps);
    if(key=="display.offset_x")return std::to_string(c.display_offset_x);
    if(key=="display.offset_y")return std::to_string(c.display_offset_y);
    if(key=="display.resolution")return std::to_string(c.width)+"x"+std::to_string(c.height);
    if(key=="display.aspect")return c.wide_aspect?"16:9":"4:3";
    if(key=="display.fullscreen")return boolean(c.fullscreen);
    if(key=="graphics.backend")return c.graphics.backend==recvx::RenderBackend::D3D11?"d3d11":c.graphics.backend==recvx::RenderBackend::D3D12?"d3d12":"vulkan";
    if(key=="graphics.internal_resolution")return std::to_string(c.graphics.internal_width?c.graphics.internal_width:640u*c.graphics.internal_scale)+"x"+std::to_string(c.graphics.internal_height?c.graphics.internal_height:480u*c.graphics.internal_scale);
    if(key=="graphics.msaa_samples")return std::to_string(c.graphics.msaa_samples);
    if(key=="graphics.fxaa")return boolean(c.graphics.fxaa);
    if(key=="graphics.temporal_aa") {const char *v[]={"off","taa","dlss","dlaa","xess"};return v[unsigned(c.graphics.temporal)];}
    if(key=="graphics.upscaler")return c.graphics.fsr1?"fsr1":"off";
    const char *quality[]={"quality","balanced","performance","ultra_performance"};
    if(key=="graphics.dlss_quality")return quality[c.graphics.dlss_quality];
    if(key=="graphics.xess_quality")return quality[c.graphics.xess_quality];
    if(key=="graphics.fsr_quality")return quality[c.graphics.fsr_quality];
    if(key=="textures.hd_ui")return boolean(c.hd_ui);
    if(key=="textures.hd")return boolean(c.graphics.hd_textures);
    if(key=="textures.filter") {const char *v[]={"authored","nearest","linear"};return v[unsigned(c.graphics.texture_filter)];}
    if(key=="textures.anisotropy")return std::to_string(c.graphics.anisotropy);
    if(key=="postprocess.enabled")return boolean(c.graphics.post.enabled);
    if(key=="postprocess.movie_focus")return boolean(c.graphics.post.movie_focus);
    if(key=="postprocess.movies")return boolean(c.graphics.post.movies);
    for(const auto &p:recvx::post_parameters)if(key=="postprocess."+std::string(p.name))return numeric(c.graphics.post.*(p.member));
    return {};
}
void copy_live(const RecvxKeyboardConfig &from,RecvxKeyboardConfig &to)
{
    const unsigned backend=to.controller.backend,index=to.controller.device_index;
    to.controller=from.controller;to.controller.backend=backend;to.controller.device_index=index;
    const auto lut=to.graphics.post.lut_path;
    to.graphics.post=from.graphics.post;
    to.graphics.post.lut_path=lut;
    to.graphics.internal_width=from.graphics.internal_width;
    to.graphics.internal_height=from.graphics.internal_height;
    to.graphics.internal_scale=from.graphics.internal_scale;
    to.wide_aspect=from.wide_aspect;
    to.width=from.width;to.height=from.height;to.fullscreen=from.fullscreen;
    to.hd_movies=from.hd_movies;
    to.mono_output=from.mono_output;
    to.pad_vibration=from.pad_vibration;
    to.display_offset_x=from.display_offset_x;
    to.display_offset_y=from.display_offset_y;
    to.language=from.language;to.subtitles=from.subtitles;to.fps_overlay=from.fps_overlay;to.shadow_lighting_debug=from.shadow_lighting_debug;to.door_skip_mode=from.door_skip_mode;
    to.aim_debug=from.aim_debug;
    to.handgun_kill_all=from.handgun_kill_all;to.handgun_kill_enemies=from.handgun_kill_enemies;to.head_gore=from.head_gore;
    to.hunter_decapitation=from.hunter_decapitation;
    to.handgun_random_headshot=from.handgun_random_headshot;
    to.invincible=from.invincible;
    to.shoulder_view=from.shoulder_view;
    to.auto_shoulder_swap=from.auto_shoulder_swap;
    to.mouse_sensitivity=from.mouse_sensitivity;
    to.mouse_invert_x=from.mouse_invert_x;
    to.mouse_invert_y=from.mouse_invert_y;
    to.stick_move_invert_x=from.stick_move_invert_x;
    to.stick_move_invert_y=from.stick_move_invert_y;
    to.stick_look_invert_x=from.stick_look_invert_x;
    to.stick_look_invert_y=from.stick_look_invert_y;
    to.adaptive_triggers=from.adaptive_triggers;
    to.modern_saves=from.modern_saves;
    to.quick_weapons=from.quick_weapons;
    to.speedrun_timer=from.speedrun_timer;
    to.speedrun_link=from.speedrun_link;
    to.speedrun_layout=from.speedrun_layout;
    to.speedrun_route=from.speedrun_route;
    to.speedrun_position=from.speedrun_position;
    to.speedrun_opacity=from.speedrun_opacity;
    to.dc_steve=from.dc_steve;
    to.dc_wesker=from.dc_wesker;
    to.dc_duel=from.dc_duel;
    to.claire_costume=from.claire_costume;
    to.wii_cast=from.wii_cast;
    to.skip_intro=from.skip_intro;
    to.auto_skip_cutscenes=from.auto_skip_cutscenes;
    to.terminal_keyboard=from.terminal_keyboard;
    to.controls=from.controls;
    to.pad_region=from.pad_region;
    to.custom_controls=from.custom_controls;
    to.classic_default_run=from.classic_default_run;
    to.classic_run_toggle=from.classic_run_toggle;
    to.classic_3d_default_run=from.classic_3d_default_run;
    to.classic_3d_run_toggle=from.classic_3d_run_toggle;
    to.modern_default_run=from.modern_default_run;
    to.modern_run_toggle=from.modern_run_toggle;
    for(unsigned j=0;j<4;++j) {
        to.soft_reset[j]=from.soft_reset[j];
        to.shoulder_reload[j]=from.shoulder_reload[j];
        to.shoulder_flashlight[j]=from.shoulder_flashlight[j];
        for(unsigned action=0;action<16;++action) {
            to.keys[action][j]=from.keys[action][j];
            to.shoulder_keys[action][j]=from.shoulder_keys[action][j];
        }
    }
    for(unsigned i=0;i<unsigned(RecvxHostAction::Count);++i)to.host_keys[i]=from.host_keys[i];
    to.lock_hp=from.lock_hp;
    to.enemy_health=from.enemy_health;
    to.enemy_health_style=from.enemy_health_style;
    to.enemy_damage_numbers=from.enemy_damage_numbers;
    to.infinite_healing=from.infinite_healing;
    to.infinite_ammo=from.infinite_ammo;
    to.player_appearance=from.player_appearance;
    to.jackets=from.jackets;
    to.npc_appearance=from.npc_appearance;
    to.enhanced_lighting=from.enhanced_lighting;
    to.lighting_quality=from.lighting_quality;
    to.reduced_fog=from.reduced_fog;
    to.graphics.hd_textures=from.graphics.hd_textures;
    to.graphics.character_shadows=from.graphics.character_shadows;
    to.enabled=from.enabled;to.render_fps=from.render_fps;
    to.fps_row=from.fps_row;to.input_row=from.input_row;
    to.states=from.states;
}
std::string trim(std::string s)
{
    const auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};
    return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
std::string lower(std::string s) {for(auto &c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
bool read_file(const std::filesystem::path &path,std::string &out)
{
    std::ifstream f(path,std::ios::binary);if(!f)return false;std::ostringstream s;s<<f.rdbuf();out=s.str();return !f.bad();
}
// Only the transition from off enables numbers. Explicit edits in the same
// transaction take precedence, including an independent opt-out.
void pair_enemy_display(const RecvxKeyboardConfig &config,RecvxHostConsole::Edits &edits)
{
    const auto mode=edits.find("gameplay.enemy_health");
    if(mode==edits.end())return;
    const bool enable=config.enemy_health=="off" && mode->second!="off";
    edits.emplace("gameplay.enemy_damage_numbers",enable || config.enemy_damage_numbers?"true":"false");
}

// Normalize both keys before validating a draft. An unrelated save must
// never copy a startup fallback or a CLI override into the user's INI.
bool pair_render_settings(const RecvxKeyboardConfig &config,RecvxHostConsole::Edits &edits)
{
    const auto ratio=edits.find("display.aspect"),size=edits.find("graphics.internal_resolution");
    if(ratio==edits.end() && size==edits.end())return true;
    auto next=config;
    if(size!=edits.end()) {
        if(!recvx_render_size(size->second,next.graphics.internal_width,next.graphics.internal_height))return false;
        next.wide_aspect=recvx_render_wide(next.graphics.internal_width,next.graphics.internal_height);
        if(ratio!=edits.end() && ratio->second!=value(next,"display.aspect"))return false;
    } else {
        if(ratio->second!="16:9" && ratio->second!="4:3")return false;
        recvx_select_aspect(next,ratio->second=="16:9");
    }
    if(next.wide_aspect && !config.wide_available)return false;
    edits["graphics.internal_resolution"]=value(next,"graphics.internal_resolution");
    edits["display.aspect"]=value(next,"display.aspect");
    return true;
}

std::string document(const std::string &original,const std::map<std::string,std::string> &changes)
{
    if(changes.empty())return original;
    const char *eol=original.find("\r\n")==std::string::npos?"\n":"\r\n";
    const bool terminated=original.empty() || original.back()=='\n';
    std::map<std::string,std::string> remaining=changes;std::istringstream in(original);std::ostringstream out;
    std::string line,section;
    auto flush=[&]() {for(auto it=remaining.begin();it!=remaining.end();) {
        const auto dot=it->first.find('.');
        if(it->first.substr(0,dot)==section) {out<<it->first.substr(dot+1)<<" = "<<it->second<<eol;it=remaining.erase(it);}else ++it;
    }};
    while(std::getline(in,line)) {
        auto text=lower(trim(line.substr(0,line.find_first_of(";#"))));
        if(text.compare(0,3,"\xEF\xBB\xBF")==0)text.erase(0,3);
        if(text.size()>2 && text.front()=='[' && text.back()==']') {flush();section=text.substr(1,text.size()-2);}
        const auto equal=text.find('=');
        if(equal!=std::string::npos) {
            const auto name=trim(text.substr(0,equal)),key=section+"."+name;
            // Canonical resolution supersedes the parser's legacy alternatives.
            if((section=="display" && (name=="width" || name=="height") && changes.count("display.resolution")) ||
               (key=="graphics.internal_resolution_scale" && changes.count("graphics.internal_resolution")))continue;
            const auto found=remaining.find(key);
            if(found!=remaining.end()) {
                // Preserve spelling, indentation, inline comments and the
                // original CR byte on mixed-ending INIs, even for empty values.
                const size_t start=line.find('=')+1;
                const auto comment=line.find_first_of(";#\r",start);
                const auto end=comment==std::string::npos?line.size():comment;
                auto first=start,last=end;
                while(first<end && (line[first]==' ' || line[first]=='\t'))++first;
                while(last>first && (line[last-1]==' ' || line[last-1]=='\t'))--last;
                out<<line.substr(0,first)<<found->second;
                if(first==end && end<line.size() && line[end]!='\r')out<<' ';
                out<<line.substr(last)<<'\n';remaining.erase(found);continue;
            }
        }
        out<<line<<'\n';
    }
    flush();
    while(!remaining.empty()) {section=remaining.begin()->first.substr(0,remaining.begin()->first.find('.'));out<<eol<<"["<<section<<"]"<<eol;flush();}
    auto result=out.str();
    if(!terminated && !result.empty() && result.back()=='\n') {
        result.pop_back();
        if(!result.empty() && result.back()=='\r')result.pop_back();
    }
    return result;
}
std::string preset_value(const std::string &text)
{
    std::istringstream stream(text);std::string line,section,result="balanced";
    while(std::getline(stream,line)) {
        line=lower(trim(line.substr(0,line.find_first_of(";#"))));
        if(line.compare(0,3,"\xEF\xBB\xBF")==0)line.erase(0,3);
        if(line.size()>2 && line.front()=='[')section=line;
        const auto equal=line.find('=');
        if(section=="[postprocess]" && equal!=std::string::npos && trim(line.substr(0,equal))=="preset")result=trim(line.substr(equal+1));
    }
    return result;
}
}

std::wstring recvx_host_room_label(unsigned stage,unsigned room,unsigned room_case,bool mark_editorial) {
    const int index=recvx_room_directory_find(stage,room,room_case);
    const auto *entry=index<0?nullptr:recvx_room_directory_entry(unsigned(index));
    if(entry) {
        auto name=atlas_text(entry->name_ja,entry->name_zh,entry->name_en);
        if(!name.empty())return name;
        const auto *route=recvx_room_route(unsigned(index));
        if(route && *route->extra_ja)
            return (mark_editorial?L"* ":L"")+atlas_text(route->extra_ja,route->extra_zh,route->extra_en);
        // The atlas has no map label for some chapters' extra rooms.
        name=chapter_label(entry->chapter);
        if(!name.empty())return name+L" · "+tr(L"Room",L"房间",L"部屋")+L" "+std::to_wstring(room);
    }
    return std::wstring(tr(L"Room",L"房间",L"部屋"))+L" "+std::to_wstring(stage)+L"-"+
        std::to_wstring(room)+L"-"+std::to_wstring(room_case);
}

const std::vector<std::string> &RecvxHostConsole::appearance_keys()
{
    static const auto keys=[] {
        std::vector<std::string> result;
        result.reserve(RECVX_PLAYER_APPEARANCE_COUNT);
        for(const auto &group:recvx_appearance_groups)
            for(const char *value:group.keys)if(value)result.emplace_back(value);
        return result;
    }();
    return keys;
}

const std::vector<std::string> &RecvxHostConsole::setting_keys()
{
    static const auto keys=[] {
        std::vector<std::string> result;
        for(const auto &entry:settings())result.push_back(entry.key);
        return result;
    }();
    return keys;
}

std::wstring RecvxHostConsole::decode(const std::string &text) {return wide(text);}
std::string RecvxHostConsole::encode(const std::wstring &text) {return narrow(text);}

std::wstring RecvxHostConsole::setting_help(const std::string &key)
{
    static const auto entries=settings();
    for(const auto &entry:entries)if(entry.key==key) {
        const auto *description=entry.tw && recvx_ui_language_traditional()?entry.tw:tr(entry.en,entry.zh,entry.ja);
        const auto *when=entry.live?tr(L"On save",L"保存后生效",L"保存後に反映"):
            tr(L"After restart",L"重启后生效",L"再起動後に反映");
        return std::wstring(when)+L" · "+description;
    }
    return {};
}

bool RecvxHostConsole::load_config(const std::filesystem::path &path,const std::vector<std::wstring> &args,
    RecvxKeyboardConfig &config,Edits &launch,std::string &error)
{
    std::string text="[keyboard]\n";
    if(!path.empty() && !read_file(path,text)) {error="Cannot read native INI configuration";return false;}
    RecvxKeyboardConfig base;
    if(!recvx_keyboard_load_text(text,path.c_str(),base,error))return false;
    Edits edits;
    const auto &keys=setting_keys();
    for(const auto &arg:args) {
        const auto assignment=narrow(arg);
        const auto pos=assignment.find('=');
        const auto key=lower(trim(assignment.substr(0,pos)));
        if(pos==std::string::npos || assignment.find_first_of("\r\n;#")!=std::string::npos ||
           assignment.find('\0')!=std::string::npos || std::find(keys.begin(),keys.end(),key)==keys.end() ||
           !edits.emplace(key,trim(assignment.substr(pos+1))).second) {
            error="Invalid, unknown or repeated --set key: "+key;
            return false;
        }
    }
    pair_enemy_display(base,edits);
    if(!pair_render_settings(base,edits)) {error="Invalid --set aspect or render size";return false;}
    if(!edits.empty() && !recvx_keyboard_load_text(document(text,edits),path.c_str(),base,error)) {
        error="Invalid --set combination: "+error;
        return false;
    }
    config=std::move(base);
    launch=std::move(edits);
    return true;
}

bool RecvxHostConsole::initialize(const std::filesystem::path &path,const RecvxKeyboardConfig &config,const Edits &launch)
{
    path_=path;staged_=config;render_edited_=false;
    changes_.clear();launch_=launch;
    accepted_appearance_=config.player_appearance;
    save_appearance_on_accept_=false;
    appearance_pending_=false;
    if(path.empty()) {original_="[keyboard]\n";return true;}
    return read_file(path,original_);
}

void RecvxHostConsole::changed_hotkey(const RecvxKeyboardConfig &config,const char *key)
{
    // Only an actual hotkey press is eligible for an explicit console save.
    changes_[key]=value(config,key);
    launch_.erase(key);
}

RecvxHostConsole::Edits RecvxHostConsole::projected(const Edits &pending,const Edits &replaced) const
{
    auto edits=pending;
    for(const auto &item:launch_)if(!replaced.count(item.first))edits.insert(item);
    return edits;
}

bool RecvxHostConsole::project_live(const std::string &text,const RecvxKeyboardConfig &config,
    const Edits &pending,const Edits &replaced,RecvxKeyboardConfig &next) const
{
    // Compare against the previous disk + console + launch projection. Reapply
    // only actual live differences, so changing a preset can update its children.
    RecvxKeyboardConfig prior;
    std::string error;
    if(!recvx_keyboard_load_text(document(original_,projected(changes_)),path_.c_str(),prior,error))return false;
    auto edits=projected(pending,replaced);
    for(const auto &entry:settings()) {
        const auto &key=entry.key;
        if(!entry.live || replaced.count(key) || key=="states.directory" ||
           (key.rfind("postprocess.",0)==0 && key!="postprocess.movie_focus") ||
           !recvx_control_value(config,key).empty())continue;
        const auto active=value(config,key);
        if(active!=value(prior,key))edits[key]=active;
    }
    for(unsigned p=0;p<4;++p)for(unsigned n=0;n<recvx_control_count;++n) {
        if(!config.custom_controls[p][n])continue;
        const auto key=recvx_control_key(p,n);
        if(!replaced.count(key) && (!prior.custom_controls[p][n] || prior.controls[p][n]!=config.controls[p][n]))
            edits[key]=recvx_control_text(p>=2,config.controls[p][n]);
    }
    if(!recvx_keyboard_load_text(document(text,edits),path_.c_str(),next,error))return false;
    if(!replaced.count("states.directory"))next.states.directory=config.states.directory;
    return true;
}

void RecvxHostConsole::append(int kind,const std::string &command,const std::string &key,const std::string &v)
{
    output_.push_back({command,key,v,kind});if(output_.size()>256)output_.pop_front();scroll_=0;
}
void RecvxHostConsole::toggle()
{
    open_=!open_;if(open_ && output_.empty())append(0);
}
void RecvxHostConsole::reject_story_cast(RecvxKeyboardConfig &config,const RecvxStoryCast &installed)
{
    // Reject the whole batch. Never turn an INI or launch override into a
    // pending write when the renderer cannot prepare it.
    for(unsigned i=0;i<installed.size();++i) {
        if(config.npc_appearance[i]==installed[i])continue;
        const auto *key=recvx_npc_keys[i];
        append(16,{},key,recvx_player_appearance_name(config.npc_appearance[i]));
        changes_.erase(key);
        launch_.erase(key);
    }
    staged_.npc_appearance=config.npc_appearance=installed;
}

void RecvxHostConsole::synchronize(const RecvxKeyboardConfig &config) {copy_live(config,staged_);}
RecvxHostConsole::SaveResult RecvxHostConsole::appearance_feedback(bool accepted,RecvxPlayerAppearance requested,const char *error)
{
    const bool persist=save_appearance_on_accept_;
    appearance_pending_=save_appearance_on_accept_=false;
    if(accepted) {
        accepted_appearance_=requested;
        auto result=SaveResult::Saved;
        if(persist) {
            const std::string name=recvx_player_appearance_name(requested);
            result=write_ini(document(original_,{{"gameplay.player_appearance",name}}));
            if(result!=SaveResult::Saved) {
                changes_["gameplay.player_appearance"]=name;
                append(result==SaveResult::External?11:10);
            } else changes_.erase("gameplay.player_appearance");
        }
        append(3,{},"gameplay.player_appearance",recvx_player_appearance_name(requested));
        return result;
    }
    accepted_appearance_=staged_.player_appearance;
    changes_["gameplay.player_appearance"]=recvx_player_appearance_name(accepted_appearance_);
    append(16,{},recvx_player_appearance_name(requested),error?error:"");
    return SaveResult::Invalid;
}
RecvxHostConsole::SaveResult RecvxHostConsole::write_ini(const std::string &text)
{
    if(path_.empty())return SaveResult::NoFile;
    std::string current;
    if(!read_file(path_,current) || current!=original_)return SaveResult::External;
    if (text.size() > MAXDWORD) return SaveResult::WriteFailed;
    // Serialize native writers through replacement. Windows releases this lock on process exit.
    struct WriteLock {
        HANDLE handle;
        ~WriteLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    } lock{CreateFileW((path_.wstring() + L".console.lock").c_str(), GENERIC_WRITE, 0,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr)};
    if (lock.handle == INVALID_HANDLE_VALUE) return SaveResult::WriteFailed;

    // A previous interrupted save may have left a temporary file. Never reuse or delete it.
    const auto prefix = path_.wstring() + L".console.tmp." + std::to_wstring(GetCurrentProcessId()) +
        L"." + std::to_wstring(GetTickCount64()) + L".";
    std::wstring temporary;
    HANDLE file = INVALID_HANDLE_VALUE;
    for (unsigned attempt = 0; attempt < 8u; ++attempt) {
        temporary = prefix + std::to_wstring(attempt);
        file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) break;
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return SaveResult::WriteFailed;
    }
    if (file == INVALID_HANDLE_VALUE) return SaveResult::WriteFailed;
    DWORD written = 0;
    const bool flushed = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
        written == text.size() && FlushFileBuffers(file);
    const bool wrote = CloseHandle(file) != FALSE && flushed;
    // Recheck external edits just before replacement. Never truncate the INI.
    const bool unchanged=read_file(path_,current) && current==original_;
    if(!wrote || !unchanged || !MoveFileExW(temporary.c_str(),path_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());return unchanged?SaveResult::WriteFailed:SaveResult::External;
    }
    original_=text;
    return SaveResult::Saved;
}

RecvxHostConsole::Option RecvxHostConsole::option(const RecvxKeyboardConfig &config,const std::string &key) const
{
    static const auto registry=settings();
    for(const auto &entry:registry)if(entry.key==key) {
        if(key=="postprocess.preset")return {preset_value(document(original_,projected(changes_))),entry.live};
        return {value(entry.live?config:staged_,key),entry.live};
    }
    return {{},false};
}

RecvxHostConsole::Edits RecvxHostConsole::grade_preview(const std::string &preset) const
{
    // Resolve explicit INI overrides in the same order as startup, once per preset change.
    auto draft=projected(changes_);
    draft["postprocess.preset"]=preset;
    RecvxKeyboardConfig preview;
    std::string error;
    if(!recvx_keyboard_load_text(document(original_,draft),path_.c_str(),preview,error))return {};
    Edits result;
    for(const auto &entry:settings())
        if(entry.key.rfind("postprocess.",0)==0 && entry.key!="postprocess.preset")
            result.emplace(entry.key,value(entry.key=="postprocess.movie_focus"?staged_:preview,entry.key));
    return result;
}

RecvxHostConsole::SaveResult RecvxHostConsole::save_options(RecvxKeyboardConfig &config,
    const Edits &requested,const Edits &expected)
{
    auto edits=requested;
    pair_enemy_display(config,edits);
    if(!pair_render_settings(config,edits))return SaveResult::Invalid;
    // Three views: disk, the console's pending restart choices, and this launch
    // (including hotkeys and CLI overrides). Never serialize the latter two.
    Edits pending=changes_;
    for(const auto &item:edits) {
        if(item.second.find_first_of("\r\n;#")!=std::string::npos || item.second.find('\0')!=std::string::npos)
            return SaveResult::Invalid;
        const auto prior=expected.find(item.first);
        const auto current=option(config,item.first);
        if(!requested.count(item.first) && prior==expected.end()) {
            pending.erase(item.first);
            continue;
        }
        if((current.value.empty() && !text_setting(item.first)) || prior==expected.end())return SaveResult::Invalid;
        if(current.value!=prior->second && current.value!=item.second)return SaveResult::Conflict;
        pending.erase(item.first);
    }
    // Keep a requested model live, but only persist it once the game owner
    // has installed the resources successfully (possibly after leaving Title).
    auto disk_edits=edits;
    const bool appearance=edits.count("gameplay.player_appearance")!=0;
    if(appearance)disk_edits.erase("gameplay.player_appearance");
    const auto text=document(original_,disk_edits);
    RecvxKeyboardConfig disk,next;
    std::string error;
    if(!recvx_keyboard_load_text(text,path_.c_str(),disk,error) ||
       !recvx_keyboard_load_text(document(text,pending),path_.c_str(),disk,error) ||
       !project_live(text,config,pending,edits,next))return SaveResult::Invalid;
    if(appearance && !recvx_player_appearance_parse(edits.at("gameplay.player_appearance").c_str(),
            &next.player_appearance))return SaveResult::Invalid;
    const auto saved=write_ini(text);
    if(saved!=SaveResult::Saved)return saved;
    for(const auto &item:edits)launch_.erase(item.first);
    changes_=std::move(pending);
    if(edits.count("graphics.internal_resolution"))render_edited_=false;
    if(appearance)appearance_pending_=save_appearance_on_accept_=true;
    staged_=std::move(next);
    copy_live(staged_,config);
    return SaveResult::Saved;
}

void RecvxHostConsole::execute(RecvxKeyboardConfig &config,const std::function<void()> &apply)
{
    if(input_.empty())return;
    if(history_.empty() || history_.back()!=input_)history_.push_back(input_);
    if(history_.size()>128)history_.erase(history_.begin());
    history_index_=history_.size();draft_.clear();
    const std::string command=narrow(input_);
    if(command.empty()) {append(8);input_.clear();cursor_=0;return;}
    append(1,command);input_.clear();cursor_=0;
    std::istringstream tokens(command);std::string verb,key,v,extra;tokens>>verb>>key;
    tokens>>std::ws;const bool quoted=tokens.peek()=='"';
    // Console paths are literal Windows paths; a backslash never escapes a character.
    tokens>>std::quoted(v,'"','\0');
    if(quoted && tokens.fail()) {append(8);return;}
    tokens>>extra;verb=lower(verb);key=lower(key);
    if(key!="states.directory" && !text_setting(key)) {
        if(std::any_of(command.begin(),command.end(),[](unsigned char c){return c>127;})) {append(8);return;}
        v=lower(v);
    }
    if(verb=="merc") {
        if(!v.empty() || !extra.empty()) {append(8);return;}
        char reply[320]{};
        recvx_monitor_merc_command(key.c_str(),reply,sizeof(reply));
        append(12,{}, {},reply);
        return;
    }
    if(verb=="state") {
        if(!extra.empty()) {append(8);return;}
        RecvxStateCommand request;
        bool valid=true;
        if(key=="save")request.kind=RecvxStateCommand::Kind::Save;
        else if(key=="load")request.kind=RecvxStateCommand::Kind::Load;
        else if(key=="slot")request.kind=RecvxStateCommand::Kind::Select;
        else if(key=="prev")request.kind=RecvxStateCommand::Kind::Previous;
        else if(key=="next")request.kind=RecvxStateCommand::Kind::Next;
        else if(key=="list")request.kind=RecvxStateCommand::Kind::List;
        else if(key=="info")request.kind=RecvxStateCommand::Kind::Info;
        else valid=false;
        const bool has_slot=request.kind==RecvxStateCommand::Kind::Save || request.kind==RecvxStateCommand::Kind::Load ||
            request.kind==RecvxStateCommand::Kind::Select || request.kind==RecvxStateCommand::Kind::Info;
        if(!v.empty()) {
            if(request.kind==RecvxStateCommand::Kind::Load && v=="latest")request.latest=true;
            else if(has_slot && v.size()==1 && v[0]>='0' && v[0]<='9')request.slot=int(v[0]-'0');
            else valid=false;
        }
        if(request.kind==RecvxStateCommand::Kind::Select && request.slot<0)valid=false;
        if(!valid) {append(8);return;}
        const auto reply=state_handler_?state_handler_(request):std::wstring(tr(L"State commands are unavailable in this view.",L"当前界面不能操作快照。",L"この画面では状態操作を利用できません。"));
        std::wistringstream lines(reply);std::wstring line;
        while(std::getline(lines,line))append(12,{}, {},narrow(line));
        return;
    }
    if(verb=="clear" && key.empty()) {output_.clear();scroll_=0;return;}
    if(verb=="goto") {
        // goto                 chapter list
        // goto N               rooms in chapter N (1-based), or an ASCII name search
        // goto N M             teleport to the M-th room of chapter N at POS 0
        // goto S R P           direct stage/room/position
        unsigned a=0,b=0,c=0;
        const bool has_a=number(key,a),has_b=number(v,b),has_c=number(extra,c);
        if(!extra.empty() && !has_c) {append(8);return;}
        if(has_a && has_b && has_c) {
            int index=-1;
            for(unsigned i=0;i<recvx_room_directory_count();++i) {
                const RecvxRoomDirectoryEntry *e=recvx_room_directory_entry(i);
                if(e && e->stage==a && e->room==b) {index=int(i);if(e->room_case==0)break;}
            }
            if(index<0 || a>9u || b>99u || !recvx_room_travel_visible(unsigned(index))) {append(8);return;}
            const RecvxRoomDirectoryEntry *e=recvx_room_directory_entry(unsigned(index));
            const int result=recvx_monitor_teleport_request(a,b,e->room_case,c);
            if(result!=0) {
                append(13,{}, {},narrow(teleport_refusal(result)));
                return;
            }
            append(12,{}, {},narrow(tr(L"Teleport queued: ",L"已排队传送：",L"テレポート予約：")+dir_label(unsigned(index))+L"  pos "+std::to_wstring(c)));
            return;
        }
        if(has_a && has_b) {
            unsigned first=0,count=0;
            if(a<1u || a>recvx_room_chapter_count() || !recvx_room_chapter_span(a-1u,&first,&count) || b<1u || b>count) {append(8);return;}
            const unsigned index=first+b-1u;
            if(!recvx_room_travel_visible(index)) {append(8);return;}
            const RecvxRoomDirectoryEntry *e=recvx_room_directory_entry(index);
            const int result=recvx_monitor_teleport_request(e->stage,e->room,e->room_case,0u);
            if(result!=0) {
                append(13,{}, {},narrow(teleport_refusal(result)));
                return;
            }
            append(12,{}, {},narrow(tr(L"Teleport queued: ",L"已排队传送：",L"テレポート予約：")+dir_label(index)+L"  pos 0"));
            return;
        }
        if(has_a) {
            unsigned first=0,count=0;
            if(a>=1u && a<=recvx_room_chapter_count() && recvx_room_chapter_span(a-1u,&first,&count)) {
                const auto label=chapter_label(a-1u);
                append(12,{}, {},narrow(std::wstring(L"[")+std::to_wstring(a)+L"] "+label+L"  ("+std::to_wstring(visible_rooms(first,count))+L")"));
                // Keep chapter-relative DVD indices stable for existing goto commands.
                for(unsigned i=0;i<count;++i)if(recvx_room_travel_visible(first+i))
                    append(12,{}, {},narrow(L"  "+std::to_wstring(i+1u)+L". "+dir_label(first+i)));
                append(12,{}, {},narrow(tr(L"goto <chapter> <room> teleports; goto without arguments lists chapters.",L"goto <章节> <房间> 传送到该房间；不带参数列出章节。",L"goto <章> <部屋> でテレポート。引数なしで章一覧。")));
                return;
            }
            append(8);return;
        }
        if(!key.empty()) {
            static unsigned matches[40];
            const int found=recvx_room_directory_search(key.c_str(),matches,40u);
            if(found<0) {append(12,{}, {},narrow(tr(L"Too many matches; narrow the text.",L"匹配过多，请缩小范围。",L"一致が多すぎます。語句を絞ってください。")));return;}
            if(!found) {append(12,{}, {},narrow(tr(L"No room matches that ASCII name or RM key.",L"没有匹配该英文名或 RM 编号的房间。",L"該当する部屋がありません。")));return;}
            append(12,{}, {},narrow(std::wstring(L"[search] ")+wide(key)+L"  ("+std::to_wstring(found)+L")"));
            for(int i=0;i<found;++i)append(12,{}, {},narrow(dir_label(matches[i])));
            return;
        }
        for(unsigned i=0;i<recvx_room_chapter_count();++i) {
            unsigned first=0,count=0;
            recvx_room_chapter_span(i,&first,&count);
            const auto label=chapter_label(i);
            append(12,{}, {},narrow(L"  "+std::to_wstring(i+1u)+L". "+label+L"  ("+std::to_wstring(visible_rooms(first,count))+L")"));
        }
        append(12,{}, {},narrow(tr(L"goto <chapter> lists its rooms; goto <chapter> <room> teleports at POS 0; goto <stage> <room> <pos> is direct; goto <text> searches English names and RM keys.",L"goto <章节> 列出房间；goto <章节> <房间> 传送到 POS 0；goto <场景> <房间> <入口> 直接指定；goto <词> 搜索英文名或 RM 编号。",L"goto <章> で部屋一覧、goto <章> <部屋> でPOS0へ、goto <ステージ> <部屋> <POS> で直接指定、goto <語句> で英語名または RM 番号を検索。")));
        return;
    }
    if(verb=="clear" && key.empty()) {output_.clear();scroll_=0;return;}
    if(verb=="exit" && key.empty()) {open_=false;return;}
    if(verb=="help" && v.empty()) {append(key.empty()?0:4,{},key);return;}
    const auto registry=settings();
    auto find=[&](const std::string &name) {return std::find_if(registry.begin(),registry.end(),[&](const Setting &s){return s.key==name;});};
    synchronize(config);
    auto effective=[&](const std::string &name) {return name=="postprocess.preset"?
        preset_value(document(original_,projected(changes_))):value(staged_,name);};
    const auto value_kind=[&](const std::string &name) {return appearance_pending_ && name=="gameplay.player_appearance"?14:2;};
    if(verb=="list" && v.empty()) {
        for(const auto &s:registry)if(s.key.compare(0,key.size(),key)==0)append(value_kind(s.key),{},s.key,effective(s.key));
        return;
    }
    if(verb=="get" && !key.empty() && v.empty()) {
        if(find(key)==registry.end()) {append(5,{},key);return;}
        append(value_kind(key),{},key,effective(key));return;
    }
    if(verb=="set" && !key.empty() && (!v.empty() || (quoted && text_setting(key))) && extra.empty()) {
        const auto setting=find(key);if(setting==registry.end()) {append(5,{},key);return;}
        if(v.find_first_of("\r\n;#")!=std::string::npos || v.find('\0')!=std::string::npos) {append(6,{},key);return;}
        Edits replaced={{key,v}};
        pair_enemy_display(config,replaced);
        if(!pair_render_settings(config,replaced)){append(6,{},key);return;}
        auto edits=changes_;
        for(const auto &item:replaced)edits[item.first]=item.second;
        RecvxKeyboardConfig candidate;std::string error;
        if(!recvx_keyboard_load_text(document(original_,edits),path_.c_str(),candidate,error) ||
           !project_live(original_,config,edits,replaced,candidate)) {append(6,{},key);return;}
        for(const auto &item:replaced)launch_.erase(item.first);
        changes_=std::move(edits);staged_=candidate;
        if(key=="display.aspect" || key=="graphics.internal_resolution")render_edited_=true;
        if(setting->live) {
            copy_live(candidate,config);apply();
            if(key=="gameplay.player_appearance") {
                save_appearance_on_accept_=false;
                appearance_pending_=candidate.player_appearance!=accepted_appearance_;
                append(appearance_pending_?14:3,{},key,value(candidate,key));
            } else append(3,{},key,effective(key));
        }
        else append(7,{},key,key=="postprocess.preset"?v:value(candidate,key));
        return;
    }
    if(verb=="save" && key.empty()) {
        if(path_.empty()) {append(10);return;}
        if(appearance_pending_) {append(15);return;}
        auto edits=changes_;
        // A forced fallback or --aspect override belongs to this launch.
        if(!render_edited_) {
            edits.erase("display.aspect");
            edits.erase("graphics.internal_resolution");
        }
        const auto text=document(original_,edits);RecvxKeyboardConfig candidate;std::string error;
        if(!recvx_keyboard_load_text(text,path_.c_str(),candidate,error)) {append(6);return;}
        const auto saved=write_ini(text);
        if(saved!=SaveResult::Saved) {append(saved==SaveResult::External?11:10);return;}
        changes_.clear();render_edited_=false;append(9);return;
    }
    append(8);
}
void RecvxHostConsole::character(wchar_t c,RecvxKeyboardConfig &config,const std::function<void()> &apply)
{
    if(!open_)return;
    if(c==L'\r') {execute(config,apply);return;}
    // Preserve Unicode and case in paths and font names.
    if(c>=32 && c!=127 && input_.size()<512) {input_.insert(cursor_,1,c);++cursor_;}
}
void RecvxHostConsole::key(unsigned key,RecvxKeyboardConfig &config,const std::function<void()> &apply)
{
    (void)config;(void)apply;if(!open_)return;
    if(key==VK_ESCAPE) {open_=false;return;}
    if(key==VK_LEFT && cursor_)--cursor_;
    if(key==VK_RIGHT && cursor_<input_.size())++cursor_;
    // HOME is consumed by the window as the console toggle.
    if(key==VK_END)cursor_=input_.size();
    if(key==VK_BACK && cursor_)input_.erase(--cursor_,1);
    if(key==VK_DELETE && cursor_<input_.size())input_.erase(cursor_,1);
    if(key==VK_UP && !history_.empty()) {
        if(history_index_==history_.size())draft_=input_;
        if(history_index_)--history_index_;
        input_=history_[history_index_];cursor_=input_.size();
    }
    if(key==VK_DOWN && history_index_<history_.size()) {
        ++history_index_;input_=history_index_==history_.size()?draft_:history_[history_index_];cursor_=input_.size();
    }
    if(key==VK_PRIOR)scroll_=(std::min)(scroll_+6,output_.size()*8u);
    if(key==VK_NEXT)scroll_=scroll_>6?scroll_-6:0;
    if(key==VK_TAB) {
        const auto start=input_.find_last_of(L' ');if(start==std::wstring::npos)return;
        const auto prefix=input_.substr(start+1);std::wstring match;unsigned count=0;
        for(const auto &s:settings())if(wide(s.key).compare(0,prefix.size(),prefix)==0) {match=wide(s.key);++count;}
        if(count==1) {input_=input_.substr(0,start+1)+match;cursor_=input_.size();}
    }
}
std::wstring RecvxHostConsole::describe(const Output &o) const
{
    const auto k=wide(o.key),v=wide(o.value);
    switch(o.kind) {
    case 0:return std::wstring(L"state: help state | goto: teleport | ")+tr(L"HOME / Esc: close | help [command|key] | list [prefix] | get KEY | set KEY VALUE | save | clear | exit | Up/Down: history | PgUp/PgDn: scroll | Tab: complete",
        L"HOME / Esc：关闭 | help [命令或设置项] | list [前缀] | get 键 | set 键 值 | save 保存 | clear 清屏 | exit 关闭 | 上下：历史 | PgUp/PgDn：翻滚 | Tab：补全",
        L"HOME / Esc：閉じる | help [コマンド|設定] | list [接頭辞] | get キー | set キー 値 | save 保存 | clear 消去 | exit 終了 | 上下：履歴 | PgUp/PgDn：スクロール | Tab：補完");
    case 1:return L"> "+wide(o.command);
    case 2:return k+L" = "+v;
    case 3:return k+L" = "+v+tr(L" (applied)",L"（已应用）",L"（適用済み）");
    case 4: {
        if(o.key=="ui.language" && recvx_ui_language_extended(recvx_ui_language())) {
            const wchar_t *description=L"";
            switch(recvx_ui_language()) {
            case RecvxUiLanguage::Korean: description=L"메뉴 및 자막 언어 (즉시 적용)";break;
            case RecvxUiLanguage::Italian: description=L"Lingua di menu e sottotitoli (immediata)";break;
            case RecvxUiLanguage::PortugueseBrazil: description=L"Idioma dos menus e legendas (imediato)";break;
            case RecvxUiLanguage::Polish: description=L"Język menu i napisów (od razu)";break;
            case RecvxUiLanguage::Turkish: description=L"Menü ve altyazı dili (anında)";break;
            case RecvxUiLanguage::Ukrainian: description=L"Мова меню й субтитрів (одразу)";break;
            case RecvxUiLanguage::SpanishLatinAmerica: description=L"Idioma de menús y subtítulos (inmediato)";break;
            case RecvxUiLanguage::PortuguesePortugal: description=L"Idioma dos menus e das legendas (imediato)";break;
            case RecvxUiLanguage::Czech: description=L"Jazyk nabídek a titulků (ihned)";break;
            case RecvxUiLanguage::Arabic: description=L"لغة القوائم والترجمة (فوري)";break;
            case RecvxUiLanguage::French: description=L"Langue de l’interface et des sous-titres (effet immédiat)";break;
            case RecvxUiLanguage::German: description=L"Sprache für Menüs und Untertitel (sofort wirksam)";break;
            case RecvxUiLanguage::Spanish: description=L"Idioma de los menús y subtítulos (cambio inmediato)";break;
            case RecvxUiLanguage::Russian: description=L"Язык меню и субтитров (применяется сразу)";break;
            default:break;
            }
            return k+L" — "+description+L"  auto, en, zh-CN, zh-TW, ja, fr, de, es, ru, ko, it, pt-BR, pl, tr, uk, es-419, pt-PT, cs, ar";
        }
        if(o.key=="merc")return std::wstring(tr(L"Practice",L"练习",L"練習"))+L" · "+
            tr(L"Claire",L"克莱尔",L"クレア")+L" · "+tr(L"Classic",L"经典",L"クラシック")+
            L" · goto 6 0 0 · merc start | status | use | extract | continue | stop";
        if(o.key=="goto")return tr(L"goto: list chapters, then goto <chapter> <room> to teleport at POS 0, goto <stage> <room> <pos> for an exact entry, goto <text> searches English names and RM keys. The same mode and entrance checks apply as in Room Travel. Travel starts practice mode.",L"goto：先列章节，goto <章节> <房间> 传送到 POS 0，goto <场景> <房间> <入口> 精确指定，goto <词> 搜索英文名或 RM 编号。模式和入口限制与房间穿越相同，穿越后本局按练习处理。",L"goto：章一覧、goto <章> <部屋> でPOS0へ、goto <ステージ> <部屋> <POS> で指定、goto <語句> で英語名または RM 番号を検索。部屋移動と同じモードと入口の制限が適用され、移動後は練習扱いになります。");
        if(o.key=="state")return tr(L"state save/load [0..9] | load latest | slot 0..9 | prev | next | list | info [0..9]. Manual slots 1–7. Room autosaves use 8, 9, 0. Close the console to save or load.",L"state save/load [0..9] | load latest | slot 0..9 | prev | next | list | info [0..9]。进房快照手动用 1–7 槽，自动用 8、9、0 槽。关闭控制台后执行存读请求。",L"state save/load [0..9] | load latest | slot 0..9 | prev | next | list | info [0..9]。入室時の状態は手動で１～７、自動で８、９、０に保存。読込・保存はコンソールを閉じた後に実行。");
        if(o.key=="get")return tr(L"get KEY: show the effective value, including pending restart edits.",L"get 键：读取当前有效值，包含待重启的修改。",L"get キー：再起動待ちの変更を含む有効値を表示。");
        if(o.key=="set")return tr(L"set KEY VALUE: validate the full INI; apply live settings or stage restart settings. Does not write disk.",L"set 键 值：按完整INI校验；即时应用或暂存待重启设置，不自动写盘。",L"set キー 値：INI全体を検証。即時適用または再起動待ちで保持。自動保存しません。");
        if(o.key=="save")return tr(L"save: atomically save validated edits to the active INI. Restart-only settings take effect next launch. External edits are protected.",L"save：校验后原子保存到本次使用的INI；重启项下次启动生效，保护外部编辑。",L"save：検証後、使用中のINIへ安全に保存。再起動項目は次回有効。外部の編集を保護。");
        if(o.key=="list")return tr(L"list [prefix]: list supported keys and their values. Example: list controller.",L"list [前缀]：列出支持的键及数值，例如 list controller.",L"list [接頭辞]：設定と値を一覧表示。例：list controller.");
        if(o.key=="clear")return tr(L"clear: clear console output.",L"clear：清空控制台输出。",L"clear：出力を消去。");
        if(o.key=="exit")return tr(L"exit: close console; game input resumes after keys are released.",L"exit：关闭控制台，释放按键后恢复游戏输入。",L"exit：コンソールを閉じ、キー解放後に操作を再開。");
        if(o.key=="help")return tr(L"help [command|KEY]: localized command or setting reference.",L"help [命令或键]：显示当前语言的命令或设置说明。",L"help [コマンド|キー]：現在の言語でヘルプを表示。");
        for(const auto &s:settings())if(s.key==o.key) {
            const auto description=s.tw && recvx_ui_language_traditional()?s.tw:tr(s.en,s.zh,s.ja);
            std::wstring info=k+L": "+description+tr(s.live?L" (live)":L" (save + restart)",s.live?L"（即时生效）":L"（保存并重启生效）",s.live?L"（即時適用）":L"（保存後に再起動）");
            if(o.key=="gameplay.player_appearance" || o.key.rfind("gameplay.npc_",0)==0) {
                info+=tr(L" Available choices: ",L" 可选角色和外观：",L" キャラクターと外見：");
                const auto &looks=appearance_keys();
                for(size_t i=0;i<looks.size();++i) {
                    if(i)info+=L", ";
                    info+=wide(looks[i]);
                }
            }
            for(const auto &p:recvx::post_parameters)if(o.key=="postprocess."+std::string(p.name))info+=L" ["+wide(numeric(p.minimum))+L", "+wide(numeric(p.maximum))+L"]";
            return info;
        }
        return tr(L"Unknown help topic: ",L"未知帮助主题：",L"不明なヘルプ項目：")+k;
    }
    case 5:return tr(L"Unknown setting: ",L"未知设置项：",L"不明な設定：")+k;
    case 6:return tr(L"Invalid value or incompatible INI settings. No edit applied. Use help KEY; temporal AA requires MSAA1, FSR1 requires temporal off.",L"数值无效或INI设置冲突，未应用；使用 help 键 查看范围。时域AA要求MSAA1，FSR1要求时域关闭。",L"無効な値、またはINI設定の競合。変更なし。help キーで確認。時間AAはMSAA1、FSR1は時間AA無効が必要。");
    case 7:return k+L" = "+v+tr(L" (pending; save + restart)",L"（待生效；请保存并重启）",L"（保留中。保存後に再起動）");
    case 8:return tr(L"Invalid command. Type help.",L"命令格式无效，输入 help 查看帮助。",L"無効なコマンド。help を入力してください。");
    case 9:return tr(L"Saved to the active INI. Restart-only edits apply next launch.",L"已保存到当前INI，重启项下次启动生效。",L"使用中のINIに保存しました。再起動項目は次回有効。");
    case 10:return tr(L"Cannot save INI (no active file or write failed). Edits remain in this session.",L"无法保存INI（无当前文件或写入失败），修改仍保留在本会话。",L"INIを保存できません（対象なし、または書込失敗）。変更はセッション内に保持。");
    case 12:return v;
    case 13:return v;
    case 14:return k+L" = "+v+tr(L" (queued)",L"（等待切换）",L"（切替待ち）");
    case 15:return tr(L"Return to normal play to finish switching, then save.",L"请回到可自由操作的状态，等待切换完成后再保存。",L"通常操作に戻り、切り替えが完了してから保存してください。");
    case 16: {
        std::wstring message=tr(L"Could not switch to ",L"无法切换到：",L"切り替えに失敗しました：");
        message+=k;
        if(!v.empty())message+=L" ("+v+L")";
        return message;
    }
    case 11:return tr(L"INI changed outside this console. Save refused; external edits preserved.",L"INI已被外部修改，拒绝覆盖，外部修改已保留。",L"INIが外部で変更されました。上書きせず保護しました。");
    default:return {};
    }
}
void RecvxHostConsole::publish(RecvxHostOverlay &overlay,unsigned width,unsigned height)
{
    if(!open_) {overlay.clear_prefix("console.");return;}
    const unsigned pixels=unsigned((std::max)(16l,(std::min)(120l,std::lround(double(height)/54.0))));
    const unsigned columns=(std::max)(8u,(width>64?width-64:32u)/pixels);
    std::vector<std::wstring> lines;
    for(const auto &o:output_) {const auto text=describe(o);for(size_t start=0;start<text.size();start+=columns)lines.push_back(text.substr(start,columns));}
    const size_t visible=(std::min)(size_t(14),(std::max)(size_t(2),size_t(height/(pixels*2u))/2u));
    scroll_=(std::min)(scroll_,lines.size());const size_t end=lines.size()-scroll_,begin=end>visible?end-visible:0;
    for(unsigned i=0;i<14;++i) {
        const auto id="console.output."+std::to_string(i);
        if(i<end-begin)overlay.put(id,lines[end-1-i],int(i),0,true);else overlay.hide(id);
    }
    const size_t budget=columns>4?columns-4:4;
    const size_t start=cursor_>budget?cursor_-budget:0;
    auto edit=input_.substr(start,budget+1);edit.insert(cursor_-start,1,L'|');
    overlay.put("console.input",L"> "+edit,-1,0,true);
}
