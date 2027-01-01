// Title and gameplay. ADV still advances the option task, background, sounds,
// and fades. Native settings drafts live only until this task retires.
class TitleOptions {
    using Edits=RecvxHostConsole::Edits;
    using Result=RecvxHostConsole::SaveResult;
    enum class SettingText { Media, Audio, Stereo, Mono, Vibration, Enabled, Disabled,
        Horizontal, Vertical, MoveX, MoveY, Mix, Rumble, Region, Restore, Again,
        Automatic, Japan, America, RegionHelp, SaveShortcut, LoadShortcut, SlotShortcutHelp,
        ControllerChoice, FollowDriver, Offline, ControllerHelp, Count };
    static const wchar_t *setting_text(SettingText key) {
        static constexpr const wchar_t *copy[][recvx_ui_columns]={
#include "settings_text.inc"
        };
        static_assert(std::size(copy)==unsigned(SettingText::Count));
        return copy[unsigned(key)][unsigned(recvx_ui_language())-1];
    }
    struct Label {
        const wchar_t *en,*cn,*tw,*jp;
        SettingText translated=SettingText::Count;
        const wchar_t *get() const {
            if(translated!=SettingText::Count)return setting_text(translated);
            switch(recvx_ui_language()) {
            case RecvxUiLanguage::Chinese:return cn;
            case RecvxUiLanguage::TraditionalChinese:return tw;
            case RecvxUiLanguage::Japanese:return jp;
            default:return recvx_ui_extended_label(en);
            }
        }
    };
    static constexpr Label localized(SettingText key) {return {nullptr,nullptr,nullptr,nullptr,key};}
    static const wchar_t *port_title() {
        using Lang=RecvxUiLanguage;
        switch(recvx_ui_language()) {
        case Lang::Chinese:return L"生化危机：代号维罗妮卡 PC增强版";
        case Lang::TraditionalChinese:return L"惡靈古堡：聖女密碼 PC增強版";
        case Lang::Japanese:return L"バイオハザード コード：ベロニカ 完全版 PC強化版";
        case Lang::Korean:return L"바이오하자드 코드: 베로니카 X PC 강화판";
        case Lang::French:return L"Resident Evil CODE: Veronica X · Édition PC améliorée";
        case Lang::German:return L"Resident Evil CODE: Veronica X · Erweiterte PC-Version";
        case Lang::Spanish:
        case Lang::SpanishLatinAmerica:return L"Resident Evil CODE: Veronica X · Edición PC mejorada";
        case Lang::Italian:return L"Resident Evil CODE: Veronica X · Edizione PC migliorata";
        case Lang::PortugueseBrazil:
        case Lang::PortuguesePortugal:return L"Resident Evil CODE: Veronica X · Edição PC melhorada";
        case Lang::Russian:return L"Resident Evil CODE: Veronica X · Улучшенная версия для ПК";
        case Lang::Polish:return L"Resident Evil CODE: Veronica X · Ulepszona wersja PC";
        case Lang::Turkish:return L"Resident Evil CODE: Veronica X · Geliştirilmiş PC sürümü";
        case Lang::Ukrainian:return L"Resident Evil CODE: Veronica X · Покращена версія для ПК";
        case Lang::Czech:return L"Resident Evil CODE: Veronica X · Vylepšená verze pro PC";
        case Lang::Arabic:return L"ريزدنت إيفل كود فيرونيكا إكس · نسخة الحاسوب المحسّنة";
        default:return L"Resident Evil CODE: Veronica X - Native+ (PC Port)";
        }
    }
    enum class Kind { Toggle, Subtitles, Advanced, Axis, Costume, Jacket, Cast, WiiClaire, WiiChris, WiiSteve, WiiSingle, Appearance, Position, Device, Number, GraphicsApi, ViewKey, Run, DefaultMove, Speed, Door, Health, EnemyHealth, EnemyHealthStyle, TimerLayout, TimerRoute, TimerCorner, TimerAlpha, HistoryLimit, Aspect, Language, Size, Rate, Shadow, Lighting, Filter, Aniso, Samples,
        Temporal, Upscale, Grade, Exposure, Percent, Gamma, Quality, SpatialQuality, Deadzone, Trigger, Driver, ControllerChoice, Region, Audio, Offset, Vibration, ClassicKeys, ShoulderKeys, PadKeys, ModernPad,
    };
    struct Row {const char *key;Label label;Kind kind=Kind::Toggle;};
    struct Page {Label name,help;std::vector<Row> rows;};
    static constexpr const char *duel_key="gameplay.dc_duel";
    static constexpr const char *cast_key="preset.wii_cast";
    static const std::vector<Page> &pages() {
        static const std::vector<Page> list=[] {
        std::vector<Page> result={
            {{L"Display",L"显示",L"顯示",L"画面"},
             {L"Frame limit affects display only. Game logic stays at 30 Hz.",L"帧率上限只影响显示，游戏逻辑仍为 30 Hz。",L"幀率上限只影響顯示，遊戲邏輯仍為 30 Hz。",L"描画上限を変えてもゲーム進行は 30 Hz です。"},{
                {"display.fullscreen",{L"Borderless",L"无边框全屏",L"無邊框全螢幕",L"全画面"}},
                {"display.aspect",{L"Aspect ratio",L"画面比例",L"畫面比例",L"画面比率"},Kind::Aspect},
                {"display.resolution",{L"Window size",L"窗口分辨率",L"視窗解析度",L"ウィンドウ"},Kind::Size},
                {"graphics.internal_resolution",{L"Render size",L"渲染分辨率",L"渲染解析度",L"内部解像度"},Kind::Size},
                {"display.offset_x",localized(SettingText::Horizontal),Kind::Offset},
                {"display.offset_y",localized(SettingText::Vertical),Kind::Offset},
                {"display.render_fps",{L"Frame limit",L"帧率上限",L"幀率上限",L"描画上限"},Kind::Rate},
                {"debug.fps_overlay",{L"Show FPS",L"显示帧率",L"顯示幀率",L"FPS 表示"}},
                {"overlay.fps_row",{L"FPS position",L"帧率显示行",L"幀率顯示列",L"FPS 表示行"},Kind::Position}
            }},
            {{L"Graphics",L"画质",L"畫質",L"画質"},
             {L"Temporal AA requires MSAA and FSR 1 off.",L"时域抗锯齿需关闭 MSAA 和 FSR 1。请确认显卡支持。",L"時域反鋸齒需關閉 MSAA 和 FSR 1。請確認顯示卡支援。",L"時間 AA を使用するには MSAA と FSR 1 をオフにしてください。"},{
                {"graphics.enhanced_lighting",{L"Enhanced lights",L"增强光照",L"增強光照",L"照明強化"}},
                {"graphics.lighting_quality",{L"Light quality",L"光照质量",L"光照品質",L"照明品質"},Kind::Lighting},
                {"graphics.reduced_fog",{L"Reduce fog",L"减淡雾气",L"減淡霧氣",L"霧の軽減"}},
                {"graphics.character_shadows",{L"Shadows",L"角色阴影",L"角色陰影",L"キャラクターの影"},Kind::Shadow},
                {"graphics.msaa_samples",{L"MSAA",L"MSAA 采样",L"MSAA 取樣",L"MSAA"},Kind::Samples},
                {"graphics.fxaa",{L"FXAA",L"FXAA",L"FXAA",L"FXAA"}},
                {"graphics.temporal_aa",{L"Temporal AA",L"时域抗锯齿",L"時域反鋸齒",L"時間 AA"},Kind::Temporal},
                {"graphics.upscaler",{L"Upscaling",L"空间放大",L"空間放大",L"拡大処理"},Kind::Upscale},
                {"graphics.fsr_quality",{L"FSR 1 quality",L"FSR 1 质量",L"FSR 1 品質",L"FSR 1 品質"},Kind::SpatialQuality},
                {"graphics.dlss_quality",{L"DLSS quality",L"DLSS 质量",L"DLSS 品質",L"DLSS 品質"},Kind::Quality},
                {"graphics.xess_quality",{L"XeSS quality",L"XeSS 质量",L"XeSS 品質",L"XeSS 品質"},Kind::Quality},
                {"textures.hd",{L"HD world textures",L"高清场景与角色",L"高畫質場景與角色",L"高解像度テクスチャ"}},
                {"textures.hd_ui",{L"HD UI and backgrounds",L"高清界面与背景",L"高畫質介面與背景",L"HD UI と背景"}},
                {"textures.filter",{L"Filtering",L"纹理过滤",L"材質過濾",L"フィルター"},Kind::Filter},
                {"textures.anisotropy",{L"Anisotropy",L"各向异性",L"非等向性",L"異方性"},Kind::Aniso},
                {"graphics.backend",{L"Graphics API",L"图形接口",L"圖形介面",L"描画 API"},Kind::GraphicsApi},
#ifndef RECVX_DISTRIBUTION
                {"debug.shadow_lighting",{L"Shadow debug",L"阴影调试",L"陰影偵錯",L"影のデバッグ"}}
#endif
            }},
            {{L"Image",L"画面风格",L"畫面風格",L"映像"},
             {L"Custom INI adjustments override the color preset.",L"配置文件中的自定义调色参数优先于预设。",L"設定檔中的自訂調色參數優先於預設。",L"設定ファイルの個別調整がプリセットより優先されます。"},{
                {"postprocess.preset",{L"Color preset",L"调色预设",L"調色預設",L"色調設定"},Kind::Grade},
                {"postprocess.enabled",{L"Scene grading",L"场景调色",L"場景調色",L"色調補正"}},
                {"postprocess.exposure",{L"Brightness",L"亮度",L"亮度",L"明るさ"},Kind::Exposure},
                {"postprocess.gamma",{L"Gamma",L"伽马",L"伽瑪",L"ガンマ"},Kind::Gamma},
                {"postprocess.saturation",{L"Saturation",L"饱和度",L"飽和度",L"彩度"},Kind::Percent},
                {"postprocess.contrast",{L"Contrast",L"对比度",L"對比度",L"コントラスト"},Kind::Percent},
                {"postprocess.sharpen",{L"Clarity",L"清晰度",L"清晰度",L"鮮明度"},Kind::Percent},
                {"postprocess.vibrance",{L"Vibrance",L"自然饱和度",L"自然飽和度",L"自然な彩度"},Kind::Percent},
                {"postprocess.temperature",{L"Temperature",L"色温",L"色溫",L"色温度"},Kind::Percent},
                {"postprocess.tint",{L"Tint",L"色调",L"色調",L"色合い"},Kind::Percent},
                {"postprocess.shadow_lift",{L"Shadow lift",L"暗部提亮",L"暗部提亮",L"暗部補正"},Kind::Percent},
                {"postprocess.highlight_compression",{L"Highlight roll-off",L"高光压缩",L"高光壓縮",L"ハイライト圧縮"},Kind::Percent},
                {"postprocess.black_point",{L"Black point",L"黑场",L"黑場",L"黒レベル"},Kind::Percent},
                {"postprocess.white_point",{L"White point",L"白场",L"白場",L"白レベル"},Kind::Percent},
                {"postprocess.shadows",{L"Shadows",L"阴影",L"陰影",L"シャドウ"},Kind::Percent},
                {"postprocess.midtones",{L"Midtones",L"中间调",L"中間調",L"中間調"},Kind::Percent},
                {"postprocess.highlights",{L"Highlights",L"高光",L"高光",L"ハイライト"},Kind::Percent},
                {"postprocess.red_gain",{L"Red gain",L"红色增益",L"紅色增益",L"赤ゲイン"},Kind::Percent},
                {"postprocess.green_gain",{L"Green gain",L"绿色增益",L"綠色增益",L"緑ゲイン"},Kind::Percent},
                {"postprocess.blue_gain",{L"Blue gain",L"蓝色增益",L"藍色增益",L"青ゲイン"},Kind::Percent},
                {"postprocess.lut_strength",{L"LUT strength",L"调色表强度",L"調色表強度",L"LUT 強度"},Kind::Percent},
                {"postprocess.sharpen_limit",{L"Sharpen limit",L"锐化上限",L"銳化上限",L"鮮明度の上限"},Kind::Percent},
                {"postprocess.bloom",{L"Bloom",L"泛光",L"泛光",L"ブルーム"},Kind::Percent},
                {"postprocess.bloom_threshold",{L"Bloom threshold",L"泛光阈值",L"泛光閾值",L"ブルーム閾値"},Kind::Percent},
                {"postprocess.bloom_radius",{L"Bloom radius",L"泛光半径",L"泛光半徑",L"ブルーム半径"},Kind::Number},
                {"postprocess.vignette",{L"Vignette",L"暗角",L"暗角",L"周辺減光"},Kind::Percent},
                {"postprocess.vignette_start",{L"Vignette start",L"暗角起点",L"暗角起點",L"減光開始位置"},Kind::Percent},
                {"postprocess.vignette_softness",{L"Vignette feather",L"暗角柔和度",L"暗角柔和度",L"減光のぼかし"},Kind::Percent},
                {"postprocess.grain",{L"Film grain",L"胶片颗粒",L"膠片顆粒",L"フィルム粒子"},Kind::Percent},
                {"postprocess.grain_size",{L"Grain size",L"颗粒大小",L"顆粒大小",L"粒子サイズ"},Kind::Number},
                {"postprocess.dither",{L"Dithering",L"色阶抖动",L"色階抖動",L"ディザリング"},Kind::Percent}
            }},
            {localized(SettingText::Media),
             {L"HD videos start with the next movie. Missing HD files use originals.",L"高清影片从下一段播放起生效，缺少高清资源时使用原版。",L"高畫質影片從下一段開始套用，缺少資源時使用原版。",L"次の動画から適用。HD 版がない場合はオリジナルを再生します。"},{
                {"ui.language",{L"Language",L"界面语言",L"介面語言",L"言語"},Kind::Language},
                {"audio.output",localized(SettingText::Audio),Kind::Audio},
                {"ui.subtitles",{L"Subtitles",L"对白字幕",L"對白字幕",L"字幕"},Kind::Subtitles},
                {"movies.hd",{L"HD movies",L"高清影片",L"高畫質影片",L"HD 動画"}},
                {"gameplay.speedrun_timer",{L"Speedrun timer",L"速攻计时",L"速攻計時",L"タイム計測"}},
                {"gameplay.speedrun_layout",{L"Timer layout",L"计时窗口",L"計時視窗",L"タイマー表示"},Kind::TimerLayout},
                {"gameplay.speedrun_route",{L"Split route",L"分段路线",L"分段路線",L"区間ルート"},Kind::TimerRoute},
                {"gameplay.speedrun_position",{L"Timer side",L"计时位置",L"計時位置",L"表示位置"},Kind::TimerCorner},
                {"gameplay.speedrun_opacity",{L"Timer opacity",L"计时不透明度",L"計時不透明度",L"不透明度"},Kind::TimerAlpha},
                {"gameplay.speedrun_link",{L"LiveSplit link",L"联动 LiveSplit",L"連動 LiveSplit",L"LiveSplit 連携"}},
                {"gameplay.skip_intro",{L"Skip intro",L"跳过标志和开场动画",L"略過標誌和開場動畫",L"起動ロゴ・動画を省略"}},
                {"postprocess.movies",{L"Grade movies",L"影片调色",L"影片調色",L"動画の色調"}},
                {"postprocess.movie_focus",{L"Movie focus",L"影片边缘柔光",L"影片邊緣柔光",L"動画周辺減光"}},
                {"postprocess.ui_brightness",{L"UI brightness",L"界面亮度",L"介面亮度",L"UI の明るさ"},Kind::Percent},
                {"controller.switch_hint",{L"Input hints",L"输入切换提示",L"輸入切換提示",L"入力切替通知"}},
                {"overlay.input_row",{L"Hint position",L"输入提示行",L"輸入提示列",L"入力通知の行"},Kind::Position}
            }},
            {{L"Game",L"游戏",L"遊戲",L"ゲーム"},
             {L"Game",L"游戏",L"遊戲",L"ゲーム"},{
                {"gameplay.shoulder_view",{L"Shoulder view",L"越肩视角",L"越肩視角",L"肩越し視点"}},
                {"gameplay.auto_shoulder_swap",{L"Auto shoulder swap",L"自动换肩",L"自動換肩",L"肩の自動切替"}},
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
                {"debug.aim_ray",{L"Aim debug rays",L"弹道调试射线",L"彈道偵錯射線",L"弾道デバッグ表示"}},
#endif
                {"gameplay.quick_weapons",{L"Quick weapons",L"快捷武器槽",L"快捷武器欄",L"武器の切替"}},
                {"gameplay.claire_costume",{L"Claire · Story outfit",L"克莱尔剧情服装",L"克蕾兒劇情服裝",L"クレアの本編衣装"},Kind::Costume},
                {"gameplay.auto_skip_doors",{L"Skip doors",L"跳过开门动画",L"略過開門動畫",L"ドア演出省略"},Kind::Door},
                {"gameplay.auto_skip_cutscenes",{L"Auto-skip scenes",L"自动跳过过场动画",L"自動略過過場動畫",L"イベント自動スキップ"}},
                {"graphics.head_gore",{L"Head gore",L"爆头表现",L"爆頭表現",L"頭部欠損"}},
                {"graphics.hunter_decapitation",{L"Hunter finish",L"猎杀者斩首",L"獵殺者斬首",L"ハンターの即死演出"}}
            }},
            {{L"Modern saves",L"现代存档",L"現代存檔",L"モダンセーブ"},
             {L"Manual slots 1–7. Room autosaves fill 8, 9, then 0.",L"手动存档用 1–7 槽，进房自动存档依次写入 8、9、0 槽。",L"手動存檔用 1–7 欄，進房自動存檔依序寫入 8、9、0 欄。",L"手動保存は 1–7、入室時の自動保存は 8・9・0 の順です。"},{
                {"gameplay.modern_saves",{L"Modern saves",L"现代存档",L"現代存檔",L"モダンセーブ"}},
                {"states.autosave",{L"Room autosave",L"进房自动快照",L"進房自動快照",L"入室時に自動保存"}},
                {"states.protect_auto",{L"Protect slots",L"保护自动槽位",L"保護自動欄位",L"上書き保護"}},
                {"states.overlay",{L"Save notice",L"自动快照提示",L"自動快照提示",L"保存通知"}},
                {"states.history_limit",{L"Keep autosaves",L"自动快照保留数",L"自動快照保留數",L"自動保存数"},Kind::HistoryLimit},
                {"states.history_key",{L"History key",L"存档历史快捷键",L"存檔歷史快捷鍵",L"保存履歴キー"},Kind::ViewKey},
                {"states.save_current",localized(SettingText::SaveShortcut),Kind::ViewKey},
                {"states.load_current",localized(SettingText::LoadShortcut),Kind::ViewKey},
                {"states.directory",{L"Snapshot folder",L"快照目录",L"快照目錄",L"保存フォルダー"},Kind::Advanced},
                {"states.load_0",{L"Snapshot shortcuts",L"快照快捷键",L"快照快捷鍵",L"保存と読込のキー"},Kind::Advanced},
            }},
            {{L"Controls",L"操作",L"操作",L"操作"},
             {L"Each layout has its own bindings and defaults.",L"每种键位可单独修改和恢复默认值。",L"每種按鍵配置可單獨修改及恢復預設值。",L"操作ごとにキーの変更と初期化ができます。"},{
                {"controller.region",localized(SettingText::Region),Kind::Region},
                {"controller.device",localized(SettingText::ControllerChoice),Kind::ControllerChoice},
                {"modern_keys.aim",{L"Modern keys / mouse",L"现代越肩 · 键鼠",L"現代越肩 · 鍵鼠",L"肩越し・キーボード"},Kind::ShoulderKeys},
                {"modern_pad.aim",{L"Modern controller",L"现代越肩 · 手柄",L"現代越肩 · 控制器",L"肩越し・パッド"},Kind::ModernPad},
                {"classic_keys.aim",{L"Classic keys / mouse",L"经典模式 · 键鼠",L"經典模式 · 鍵鼠",L"従来・キーボード"},Kind::ClassicKeys},
                {"classic_pad.aim",{L"Classic controller",L"经典模式 · 手柄",L"經典模式 · 控制器",L"従来・パッド"},Kind::PadKeys},
                {"hotkeys.hd_textures",{L"HD texture shortcut",L"高清贴图快捷键",L"高畫質貼圖快捷鍵",L"テクスチャ切替キー"},Kind::ViewKey},
                {"hotkeys.shoulder_view",{L"View shortcut",L"切换视角快捷键",L"切換視角快捷鍵",L"視点切替キー"},Kind::ViewKey},
                {"hotkeys.fps_overlay",{L"FPS shortcut",L"帧率显示快捷键",L"幀率顯示快捷鍵",L"FPS 表示キー"},Kind::ViewKey},
                {"hotkeys.door_skip",{L"Door shortcut",L"过门模式快捷键",L"過門模式快捷鍵",L"ドア省略キー"},Kind::ViewKey},
                {"hotkeys.handgun_headshots",{L"Handgun shortcut",L"手枪强化快捷键",L"手槍強化快捷鍵",L"ハンドガン強化キー"},Kind::ViewKey},
                {"hotkeys.head_gore",{L"Gore shortcut",L"爆头表现快捷键",L"爆頭表現快捷鍵",L"頭部演出キー"},Kind::ViewKey},
                {"keyboard.soft_reset",{L"Soft reset",L"软复位快捷键",L"軟重設快捷鍵",L"ソフトリセット"},Kind::ViewKey},
                {"gameplay.mouse_sensitivity",{L"Mouse speed",L"鼠标灵敏度",L"滑鼠靈敏度",L"マウス感度"},Kind::Speed},
                {"gameplay.mouse_invert_x",{L"Invert mouse X",L"鼠标视角横轴反转",L"滑鼠視角橫軸反轉",L"マウス視点の横軸反転"}},
                {"gameplay.mouse_invert_y",{L"Invert mouse Y",L"鼠标视角纵轴反转",L"滑鼠視角縱軸反轉",L"マウス視点の縦軸反転"}},
                {"gameplay.stick_move_invert_x",{L"Invert stick move X",L"摇杆移动横轴反转",L"搖桿移動橫軸反轉",L"スティック移動の横軸反転"}},
                {"gameplay.stick_move_invert_y",{L"Invert stick move Y",L"摇杆移动纵轴反转",L"搖桿移動縱軸反轉",L"スティック移動の縦軸反転"}},
                {"gameplay.stick_look_invert_x",{L"Invert stick look X",L"摇杆视角横轴反转",L"搖桿視角橫軸反轉",L"スティック視点の横軸反転"}},
                {"gameplay.stick_look_invert_y",{L"Invert stick look Y",L"摇杆视角纵轴反转",L"搖桿視角縱軸反轉",L"スティック視点の縦軸反転"}},
                {"gameplay.modern_default_run",{L"Modern default movement",L"现代默认移动",L"現代預設移動",L"モダンの通常移動"},Kind::DefaultMove},
                {"gameplay.modern_run_toggle",{L"Modern run",L"现代模式跑步",L"現代模式跑步",L"モダン走行"},Kind::Run},
                {"gameplay.classic_default_run",{L"Classic tank movement",L"经典坦克式默认移动",L"經典坦克式預設移動",L"従来のラジコン移動"},Kind::DefaultMove},
                {"gameplay.classic_run_toggle",{L"Classic tank run",L"经典坦克式跑步",L"經典坦克式跑步",L"従来のラジコン走行"},Kind::Run},
                {"gameplay.classic_3d_default_run",{L"Classic 3D movement",L"经典 3D 默认移动",L"經典 3D 預設移動",L"クラシック3Dの通常移動"},Kind::DefaultMove},
                {"gameplay.classic_3d_run_toggle",{L"Classic 3D run",L"经典 3D 跑步",L"經典 3D 跑步",L"クラシック3Dの走行"},Kind::Run},
                {"controller.vibration",localized(SettingText::Vibration),Kind::Vibration},
                {"gameplay.adaptive_triggers",{L"Adaptive triggers",L"自适应扳机",L"自適應扳機",L"アダプティブトリガー"}},
                {"controller.deadzone",{L"Stick dead zone",L"摇杆死区",L"搖桿死區",L"スティック遊び"},Kind::Deadzone},
                {"controller.trigger_threshold",{L"Trigger level",L"扳机阈值",L"扳機閾值",L"トリガー感度"},Kind::Trigger},
                {"controller.enabled",{L"Controller input",L"手柄输入",L"控制器輸入",L"パッド入力"}},
                {"keyboard.enabled",{L"Keyboard input",L"键盘输入",L"鍵盤輸入",L"キーボード入力"}},
                {"gameplay.terminal_keyboard",{L"Type passwords",L"键盘输入终端密码",L"鍵盤輸入終端密碼",L"端末の直接入力"}},
                {"controller.backend",{L"Pad driver",L"手柄驱动",L"控制器驅動",L"入力ドライバー"},Kind::Driver},
                {"controller.device_index",{L"Controller index",L"手柄序号",L"控制器編號",L"パッド番号"},Kind::Device},
                {"controller.left_x",{L"Left stick X",L"左摇杆横轴",L"左搖桿橫軸",L"左スティック横軸"},Kind::Axis},
                {"controller.left_y",{L"Left stick Y",L"左摇杆纵轴",L"左搖桿縱軸",L"左スティック縦軸"},Kind::Axis},
                {"controller.right_x",{L"Right stick X",L"右摇杆横轴",L"右搖桿橫軸",L"右スティック横軸"},Kind::Axis},
                {"controller.right_y",{L"Right stick Y",L"右摇杆纵轴",L"右搖桿縱軸",L"右スティック縦軸"},Kind::Axis}
            }},
            {{L"Assists",L"辅助功能",L"輔助功能",L"アシスト"},
             {L"Invincibility takes priority over HP protection.",L"无敌优先于生命保护，手枪强化优先于随机爆头。",L"無敵優先於生命保護，手槍強化優先於隨機爆頭。",L"無敵は HP 保護より優先されます。"},{
                {"gameplay.invincible",{L"Invincibility",L"无敌",L"無敵",L"無敵"}},
                {"gameplay.lock_hp",{L"HP protection",L"生命保护",L"生命保護",L"HP 保護"},Kind::Health},
                {"gameplay.enemy_health",{L"Enemy HP",L"敌人血量",L"敵人血量",L"敵のHP"},Kind::EnemyHealth},
                {"gameplay.enemy_health_style",{L"Enemy HP display",L"敌人血量样式",L"敵人血量樣式",L"敵のHP表示形式"},Kind::EnemyHealthStyle},
                {"gameplay.enemy_damage_numbers",{L"Damage numbers",L"伤害数字",L"傷害數字",L"ダメージ数値"}},
                {"gameplay.infinite_ammo",{L"Infinite ammo",L"无限弹药",L"無限彈藥",L"弾数無限"}},
                {"gameplay.infinite_healing",{L"Infinite healing items",L"无限恢复药品",L"無限恢復藥品",L"回復アイテム無限"}},
                {"gameplay.handgun_random_headshot",{L"Random crits",L"随机爆头",L"隨機爆頭",L"確率即死"}},
                {"handgun_kills.all",{L"Handgun boost",L"全局手枪强化",L"全域手槍強化",L"ハンドガン強化"}},
                {"handgun_kills.zombie",{L"Zombie",L"丧尸",L"喪屍",L"ゾンビ"}},
                {"handgun_kills.gulp_worm",{L"Gulp Worm",L"沙虫",L"沙蟲",L"砂虫"}},
                {"handgun_kills.black_widow",{L"Black Widow",L"黑寡妇",L"黑寡婦",L"ブラックウィドウ"}},
                {"handgun_kills.cerberus",{L"Cerberus",L"丧尸犬",L"喪屍犬",L"ケルベロス"}},
                {"handgun_kills.hunter",{L"Hunter",L"猎杀者",L"獵殺者",L"ハンター"}},
                {"handgun_kills.moth",{L"Moth",L"飞蛾",L"飛蛾",L"蛾"}},
                {"handgun_kills.bat",{L"Bat",L"蝙蝠",L"蝙蝠",L"コウモリ"}},
                {"handgun_kills.bandersnatch",{L"Bandersnatch",L"长臂怪",L"長臂怪",L"バンダースナッチ"}},
                {"handgun_kills.ant_a",{L"Ant A",L"蚂蚁 A",L"螞蟻 A",L"アリ A"}},
                {"handgun_kills.spotter",{L"Spotter",L"侦查机器人",L"偵察機器人",L"監視ロボット"}},
                {"handgun_kills.alexia_1",{L"Alexia I",L"阿莱克西亚 I",L"亞蕾克西亞 I",L"アレクシア I"}},
                {"handgun_kills.alexia_2",{L"Alexia II",L"阿莱克西亚 II",L"亞蕾克西亞 II",L"アレクシア II"}},
                {"handgun_kills.alexia_3",{L"Alexia III",L"阿莱克西亚 III",L"亞蕾克西亞 III",L"アレクシア III"}},
                {"handgun_kills.nosferatu",{L"Nosferatu",L"诺斯费拉图",L"諾斯費拉圖",L"ノスフェラトゥ"}},
                {"handgun_kills.monster_steve",{L"Mutant Steve",L"变异史蒂夫",L"變異史提夫",L"変異スティーブ"}},
                {"handgun_kills.alexia_tentacle",{L"Alexia tentacle",L"阿莱克西亚触手",L"亞蕾克西亞觸手",L"アレクシアの触手"}},
                {"handgun_kills.tyrant",{L"Tyrant",L"暴君",L"暴君",L"タイラント"}},
                {"handgun_kills.ant_b",{L"Ant B",L"蚂蚁 B",L"螞蟻 B",L"アリ B"}},
                {"handgun_kills.albinoid_infant",{L"Albinoid larva",L"白化蝾螈幼体",L"白化蠑螈幼體",L"アルビノイド幼体"}},
                {"handgun_kills.albinoid_adult",{L"Adult Albinoid",L"白化蝾螈成体",L"白化蠑螈成體",L"アルビノイド成体"}},
                {"handgun_kills.giant_black_widow",{L"Giant Widow",L"巨型黑寡妇",L"巨型黑寡婦",L"巨大クモ"}},
                {"handgun_kills.baby_black_widow",{L"Baby Widow",L"幼蛛",L"幼蛛",L"子グモ"}},
                {"handgun_kills.anatomist_zombie",{L"Anatomist",L"解剖师丧尸",L"解剖師喪屍",L"解剖医ゾンビ"}},
                {"handgun_kills.tentacle",{L"Tentacle",L"触手",L"觸手",L"触手"}},
                {"handgun_kills.alexia_baby",{L"Alexia spawn",L"阿莱克西亚幼体",L"亞蕾克西亞幼體",L"アレクシア幼体"}}
            }}
        };
        result.push_back({{L"Character look",L"角色外观",L"角色外觀",L"キャラクター外見"},
            {L"Player and NPC appearances. Wii models follow the selected look.",L"设置玩家和剧情角色的外观。Wii 模型按所选外观生效。",L"設定玩家和劇情角色的外觀。Wii 模型依所選外觀套用。",L"操作キャラクターと本編のNPCの外見を設定します。Wiiモデルは選択した外見に応じて適用されます。"},{
            {"gameplay.player_appearance",{L"Current player",L"当前玩家",L"目前玩家",L"操作キャラクター"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_STEVE],{L"Steve",L"史蒂夫",L"史提夫",L"スティーブ"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_CLAIRE],{L"Claire",L"克莱尔",L"克蕾兒",L"クレア"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_CHRIS],{L"Chris",L"克里斯",L"克里斯",L"クリス"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_ALFRED],{L"Alfred",L"阿尔弗雷德",L"阿爾弗雷德",L"アルフレッド"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_ALEXIA],{L"Alexia · Dress",L"阿莱克西亚 · 礼服",L"亞蕾克西亞 · 禮服",L"アレクシア・ドレス"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_ALEXIA_FIRST_FORM],{L"Alexia · First form",L"阿莱克西亚 · 第一形态",L"亞蕾克西亞 · 第一形態",L"アレクシア・第一形態"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_RODRIGO],{L"Rodrigo",L"罗德里戈",L"羅德里戈",L"ロドリゴ"},Kind::Appearance},
            {recvx_npc_keys[RECVX_NPC_WESKER],{L"Wesker",L"威斯克",L"威斯卡",L"ウェスカー"},Kind::Appearance},
            {recvx_jacket_keys[0],{L"Claire · Jacket",L"克莱尔 · 外套",L"克蕾兒 · 外套",L"クレア・防寒着"},Kind::Jacket},
            {recvx_jacket_keys[1],{L"Chris · Jacket",L"克里斯 · 外套",L"克里斯 · 外套",L"クリス・防寒着"},Kind::Jacket},
            {recvx_jacket_keys[2],{L"Steve · Jacket",L"史蒂夫 · 外套",L"史提夫 · 外套",L"スティーブ・防寒着"},Kind::Jacket},
            {cast_key,{L"Darkside · All",L"暗黑历代记 · 全员",L"黑暗編年史 · 全員",L"ダークサイド・全員"},Kind::Cast},
            {recvx_wii_keys[0],{L"Wii · Claire",L"Wii · 克莱尔",L"Wii · 克蕾兒",L"Wii · クレア"},Kind::WiiClaire},
            {recvx_wii_keys[1],{L"Wii · Chris",L"Wii · 克里斯",L"Wii · 克里斯",L"Wii · クリス"},Kind::WiiChris},
            {recvx_wii_keys[2],{L"Wii · Steve",L"Wii · 史蒂夫",L"Wii · 史提夫",L"Wii · スティーブ"},Kind::WiiSteve},
            {recvx_wii_keys[3],{L"Wii · Alfred",L"Wii · 阿尔弗雷德",L"Wii · 阿爾弗雷德",L"Wii · アルフレッド"},Kind::WiiSingle},
            {recvx_wii_keys[4],{L"Wii · Alexia · Dress",L"Wii · 阿莱克西亚 · 裙装",L"Wii · 亞蕾克西亞 · 裙裝",L"Wii · アレクシア・ドレス"},Kind::WiiSingle},
            {recvx_wii_keys[5],{L"Wii · Alexia · First form",L"Wii · 阿莱克西亚 · 第一形态",L"Wii · 亞蕾克西亞 · 第一形態",L"Wii · アレクシア・第一形態"},Kind::WiiSingle},
        }});
        result.push_back({{L"Extras",L"额外资源",L"額外資源",L"追加素材"},
            {L"DC extras use the original assets if files are missing.",L"未安装 DC 资源时，沿用原版演出、发型和照片。",L"未安裝 DC 素材時，沿用原版演出、髮型和照片。",L"DC素材がない場合は元の演出、髪型、写真を使用します。"},{
            {duel_key,{L"Original Wesker scene",L"初版威斯克剧情演出",L"初版威斯卡劇情演出",L"初期版ウェスカーの演出"}},
            {"gameplay.dc_steve",{L"Steve's original hair",L"初版史蒂夫发型",L"初版史提夫髮型",L"初期版スティーブの髪型"}},
            {"gameplay.dc_wesker",{L"Wesker Battle photos",L"初版威斯克战斗模式图片",L"初版威斯卡戰鬥模式圖片",L"初期版ウェスカーの画像"}},
        }});
        result.push_back({{L"Advanced",L"高级配置",L"進階設定",L"詳細設定"},
            {L"Choose a key, edit one value and confirm. Save in Options to apply.",
             L"选择配置键并输入值，确认后回到设置页统一保存。",L"選擇設定鍵並輸入值，確認後返回設定頁儲存。",
             L"項目を選び値を入力します。決定後にオプションで保存してください。"},{
            {"display.resolution",{L"Exact values",L"精确数值",L"精確數值",L"数値入力"},Kind::Advanced},
            {"hotkeys.fps_overlay",{L"Custom shortcuts",L"自定义快捷键",L"自訂快捷鍵",L"ショートカット"},Kind::Advanced},
            {"keyboard.up",{L"Legacy keys",L"旧版键鼠映射",L"舊版鍵鼠對應",L"旧キーボード設定"},Kind::Advanced},
            {"controller.up",{L"Legacy pad",L"旧版手柄映射",L"舊版控制器對應",L"旧パッド設定"},Kind::Advanced},
            {"ui.font_en",{L"Fonts",L"字体与字重",L"字型與字重",L"フォント設定"},Kind::Advanced},
            {"ui.text_catalog",{L"Text catalog",L"文本资源文件",L"文字資源檔案",L"テキストファイル"},Kind::Advanced},
            {"postprocess.lut_path",{L"Color LUT",L"调色 LUT 文件",L"調色 LUT 檔案",L"カラー LUT"},Kind::Advanced}
        }});
        return result;
        }();
        return list;
    }
    std::vector<std::string> choices(Kind kind) const {
        std::vector<std::string> v;
        switch(kind) {
        case Kind::ClassicKeys:case Kind::ShoulderKeys:case Kind::PadKeys:case Kind::ModernPad:return {};
        case Kind::Appearance:
            return RecvxHostConsole::appearance_keys();
        case Kind::Audio:return {"stereo","mono"};
        case Kind::Offset:
            for(int offset=-10;offset<=10;++offset)v.push_back(std::to_string(offset));
            return v;
        case Kind::Device:case Kind::Position:
            for(int i=kind==Kind::Device?0:-1;i<=(kind==Kind::Device?
                    (get("controller.backend")=="xinput"?3:15):31);++i)v.push_back(std::to_string(i));
            return v;
        case Kind::DefaultMove:
        case Kind::Run:
        case Kind::Vibration:case Kind::Toggle:return {"false","true"};
        case Kind::TimerLayout:return {std::begin(recvx_speedrun_layout_values),std::end(recvx_speedrun_layout_values)};
        case Kind::TimerRoute:return {std::begin(recvx_speedrun_route_values),std::end(recvx_speedrun_route_values)};
        case Kind::TimerCorner:return {std::begin(recvx_speedrun_position_values),std::end(recvx_speedrun_position_values)};
        case Kind::HistoryLimit:return {std::begin(recvx_history_limits),std::end(recvx_history_limits)};
        case Kind::TimerAlpha:return {std::begin(recvx_speedrun_opacity_values),std::end(recvx_speedrun_opacity_values)};
        case Kind::Health:return {"off","full","caution","one"};
        case Kind::EnemyHealth:return {std::begin(recvx_enemy_health_values),std::end(recvx_enemy_health_values)};
        case Kind::EnemyHealthStyle:return {std::begin(recvx_enemy_health_style_values),std::end(recvx_enemy_health_style_values)};
        case Kind::Door:return {"off","manual","auto"};
        case Kind::Language:
            for(unsigned n=0;n<=recvx_ui_columns;++n)v.emplace_back(recvx_ui_language_code(RecvxUiLanguage(n)));
            std::swap(v[3],v[4]);
            return v;
        case Kind::Aspect:return {"16:9","4:3"};
        case Kind::Size:return {"640x480","960x720","1440x1080","1920x1440","2880x2160",
            "854x480","1280x720","1920x1080","2560x1440","3840x2160"};
        case Kind::Rate:return {"0","30","60","72","90","120","144","165","180","240"};
        case Kind::Lighting:return {"low","medium","high","ultra"};
        case Kind::Shadow:return {"original","silhouette"};
        case Kind::Filter:return {"authored","nearest","linear"};
        case Kind::Aniso:return {"1","2","4","8","16"};
        case Kind::Samples:return samples_;
        case Kind::Temporal:
            // Vendor initialization can fail hard at the next launch.
            // Offer only a vendor path the current device already opened.
            v={"off","taa"};
            switch(state_.keyboard.graphics.temporal) {
            case recvx::TemporalAA::Dlss:v.emplace_back("dlss");break;
            case recvx::TemporalAA::Dlaa:v.emplace_back("dlaa");break;
            case recvx::TemporalAA::Xess:v.emplace_back("xess");break;
            default:break;
            }
            return v;
        case Kind::Upscale:return {"off","fsr1"};
        case Kind::Exposure:case Kind::Gamma:case Kind::Percent:case Kind::Number:return {};
        case Kind::Grade:return {"original","neutral","balanced","shadow_clarity"};
        case Kind::Quality:return {"quality","balanced","performance","ultra_performance"};
        case Kind::SpatialQuality:return {"quality","balanced","performance"};
        case Kind::GraphicsApi:return {"d3d11","d3d12","vulkan"};
        case Kind::Subtitles:case Kind::Jacket:return {"auto","true","false"};
        case Kind::Costume:return {"auto","default","alternate"};
        case Kind::Cast:case Kind::WiiClaire:case Kind::WiiChris:case Kind::WiiSteve:return {"0","1","2"};
        case Kind::WiiSingle:return {"0","1"};
        case Kind::Advanced:return {};
        case Kind::Axis:return {"none","x","y","z","rx","ry","rz","slider0","slider1",
                                "-x","-y","-z","-rx","-ry","-rz","-slider0","-slider1"};
        case Kind::ViewKey:return {"None","F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12"};
        case Kind::Region:return {"auto","jp","us"};
        case Kind::Driver:return {"auto","xinput","directinput"};
        case Kind::ControllerChoice:
            v.push_back("default");
            for(const auto &pad:pad_choices_)v.push_back(pad.key);
            return v;
        case Kind::Speed:
            for(unsigned n=25;n<=300;n+=5)v.push_back(std::to_string(n));
            return v;
        case Kind::Deadzone:case Kind::Trigger:
            for(unsigned n=kind==Kind::Deadzone?0u:1u;n<=(kind==Kind::Deadzone?50u:99u);++n)
                v.push_back(std::to_string(n));
            return v;
        }
        return {};
    }
    static bool adjustment(Kind kind) {
        return kind==Kind::Exposure || kind==Kind::Gamma || kind==Kind::Percent || kind==Kind::Number;
    }
    static double scalar(const std::string &v) {
        std::istringstream input(v);input.imbue(std::locale::classic());
        double number=0;input>>number;return number;
    }
    static std::wstring display(Kind kind,const std::string &v) {
        if(kind==Kind::Costume || kind==Kind::Jacket) {
            if(v=="auto")return Label{L"Story",L"跟随剧情",L"跟隨劇情",L"自動"}.get();
            if(kind==Kind::Jacket)return (v=="true"?Label{L"Put on",L"穿上",L"穿上",L"着る"}:
                Label{L"Take off",L"脱下",L"脫下",L"脱ぐ"}).get();
            if(v=="default")return Label{L"Standard",L"通常服装",L"通常服裝",L"通常"}.get();
            return Label{L"Alternate",L"替换服装",L"替換服裝",L"別衣装"}.get();
        }
        if(kind==Kind::Cast || kind==Kind::WiiSingle || kind==Kind::WiiClaire || kind==Kind::WiiChris || kind==Kind::WiiSteve) {
            if(v=="0")return Label{L"Off",L"关",L"關",L"オフ"}.get();
            if(kind==Kind::WiiSingle)return Label{L"On",L"开",L"開",L"オン"}.get();
            if(v=="custom")return Label{L"Custom",L"自定义",L"自訂",L"カスタム"}.get();
            const bool alt=v=="2";
            if(kind==Kind::WiiClaire)return alt?Label{L"White jacket",L"白夹克黑裤",L"白夾克黑褲",L"白ジャケット"}.get():Label{L"Red vest",L"红背心牛仔裤",L"紅背心牛仔褲",L"赤ベスト"}.get();
            if(kind==Kind::WiiChris)return alt?Label{L"Winter gear",L"长袖防寒装",L"長袖防寒裝",L"防寒着"}.get():Label{L"Tactical",L"短袖战术装",L"短袖戰術裝",L"半袖戦闘服"}.get();
            if(kind==Kind::WiiSteve)return alt?Label{L"Denim",L"牛仔装",L"牛仔裝",L"デニム"}.get():Label{L"Camo pants",L"短夹克迷彩裤",L"短夾克迷彩褲",L"迷彩パンツ"}.get();
            return alt?Label{L"Outfit B",L"第二套",L"第二套",L"衣装 B"}.get():Label{L"Outfit A",L"第一套",L"第一套",L"衣装 A"}.get();
        }
        if(adjustment(kind)) {
            std::wostringstream out;out.imbue(std::locale::classic());
            if(kind==Kind::Percent)out<<std::round(scalar(v)*1000)/10<<L"%";
            else if(kind==Kind::Exposure)out<<std::showpos<<std::fixed<<std::setprecision(2)<<scalar(v)<<L" EV";
            else out<<std::fixed<<std::setprecision(2)<<scalar(v);
            return out.str();
        }
        if(kind==Kind::ClassicKeys || kind==Kind::ShoulderKeys || kind==Kind::PadKeys || kind==Kind::ModernPad)
            return Label{L"Customize",L"自定义",L"自訂",L"変更"}.get();
        if(kind==Kind::Audio)return setting_text(v=="mono"?SettingText::Mono:SettingText::Stereo);
        if(kind==Kind::Vibration)return setting_text(v=="true"?SettingText::Enabled:SettingText::Disabled);
        if(kind==Kind::Offset)return (scalar(v)>0?L"+":L"")+std::wstring(v.begin(),v.end());
        if(kind==Kind::Region) {
            const auto *preset=setting_text(recvx_japanese_buttons(v)?SettingText::Japan:SettingText::America);
            return v=="auto"?std::wstring(setting_text(SettingText::Automatic))+L" · "+preset:preset;
        }
        if(kind==Kind::Appearance) {
            for(const auto &group:recvx_appearance_groups) {
                for(size_t i=0;i<std::size(group.keys) && group.keys[i];++i) {
                    if(v!=group.keys[i])continue;
                    const auto &name=group.label;
                    std::wstring text=Label{name.en,name.cn,name.tw,name.jp}.get();
                    if(group.numbered)text+=L" "+std::to_wstring(i+1);
                    return text;
                }
            }
            if(v.rfind("zombie-",0)==0)
                return std::wstring(Label{L"Zombie ",L"丧尸 ",L"喪屍 ",L"ゾンビ "}.get())+std::wstring(v.begin()+7,v.end());
        }
        if(kind==Kind::Language && v!="auto") {
            static constexpr const wchar_t *names[]={L"",L"English",L"简体中文",L"日本語",L"繁體中文",
                L"Français",L"Deutsch",L"Español (España)",L"Русский",L"한국어",L"Italiano",
                L"Português (Brasil)",L"Polski",L"Türkçe",L"Українська",L"Español (Latinoamérica)",
                L"Português (Portugal)",L"Čeština",L"العربية"};
            static_assert(std::size(names)==recvx_ui_columns+1);
            for(unsigned n=1;n<=recvx_ui_columns;++n)
                if(v==recvx_ui_language_code(RecvxUiLanguage(n)))return names[n];
        }
        if(kind==Kind::HistoryLimit && v=="unlimited")return Label{L"Unlimited",L"无限",L"無限",L"無制限"}.get();
        if(kind==Kind::TimerLayout) {
            if(v=="compact")return Label{L"Compact",L"精简",L"精簡",L"簡易"}.get();
            if(v=="full")return Label{L"Detailed",L"专业",L"專業",L"詳細"}.get();
            if(v=="window")return Label{L"Window",L"独立窗口",L"獨立視窗",L"別ウィンドウ"}.get();
            if(v=="both")return Label{L"Both",L"同时显示",L"同時顯示",L"両方"}.get();
        }
        if(kind==Kind::TimerRoute) {
            if(const auto *name=run_route_label(v))return name;
        }
        if(kind==Kind::TimerCorner) {
            if(v=="right")return Label{L"Top right",L"右上",L"右上",L"右上"}.get();
            if(v=="left")return Label{L"Top left",L"左上",L"左上",L"左上"}.get();
        }
        if(kind==Kind::TimerAlpha) {
            if(v=="90")return Label{L"90%",L"90%",L"90%",L"90%"}.get();
            if(v=="100")return Label{L"100%",L"100%",L"100%",L"100%"}.get();
            if(v=="75")return Label{L"75%",L"75%",L"75%",L"75%"}.get();
            if(v=="60")return Label{L"60%",L"60%",L"60%",L"60%"}.get();
            if(v=="45")return Label{L"45%",L"45%",L"45%",L"45%"}.get();
        }
        if(kind==Kind::EnemyHealth) {
            if(v=="always")return Label{L"Always show",L"持续显示",L"持續顯示",L"常に表示"}.get();
            if(v=="damaged")return Label{L"After damage",L"受伤显示",L"受傷顯示",L"ダメージ時"}.get();
            return Label{L"Off",L"关闭",L"關閉",L"オフ"}.get();
        }
        if(kind==Kind::EnemyHealthStyle) {
            if(v=="both")return Label{L"Bar and number",L"血条和数字",L"血條和數字",L"ゲージと数値"}.get();
            if(v=="bar")return Label{L"Bar only",L"仅血条",L"僅血條",L"ゲージのみ"}.get();
            return Label{L"Number only",L"仅数字",L"僅數字",L"数値のみ"}.get();
        }
        if(kind==Kind::Health) {
            if(v=="full")return Label{L"Always full",L"始终满血",L"始終滿血",L"常に全快"}.get();
            if(v=="caution")return Label{L"30 HP minimum",L"橙血保底",L"橙血保底",L"最低 HP 30"}.get();
            if(v=="one")return Label{L"1 HP minimum",L"1 血保底",L"1 血保底",L"最低 HP 1"}.get();
            return Label{L"Off",L"关闭",L"關閉",L"オフ"}.get();
        }
        if(kind==Kind::DefaultMove)return (v=="true"?Label{L"Run",L"跑步",L"跑步",L"走る"}:
            Label{L"Walk",L"走路",L"走路",L"歩く"}).get();
        if(kind==Kind::Run)return (v=="true"?Label{L"Toggle",L"切换",L"切換",L"切替"}:
            Label{L"Hold",L"长按",L"長按",L"長押し"}).get();
        if(kind==Kind::Door && v=="manual")return Label{L"Manual skip",L"手动跳过",L"手動略過",L"手動スキップ"}.get();
        if(kind==Kind::Door && v=="auto")return Label{L"Auto skip",L"自动跳过",L"自動略過",L"自動スキップ"}.get();
        if(v=="false" || v=="off" || (kind==Kind::Samples && v=="1"))
            return Label{L"Off",L"关",L"關",L"オフ"}.get();
        if(v=="true")return Label{L"On",L"开",L"開",L"オン"}.get();
        if(v=="0" && kind==Kind::Rate)return Label{L"Unlimited",L"不限",L"不限",L"無制限"}.get();
        if(v=="auto")return Label{L"Auto",L"自动",L"自動",L"自動"}.get();
        if(v=="authored" || v=="original")return Label{L"Original",L"原版",L"原版",L"オリジナル"}.get();
        if(v=="low")return Label{L"Low",L"低",L"低",L"低"}.get();
        if(v=="medium")return Label{L"Medium",L"中",L"中",L"中"}.get();
        if(v=="high")return Label{L"High",L"高",L"高",L"高"}.get();
        if(v=="ultra")return Label{L"Ultra",L"极高",L"極高",L"最高"}.get();
        if(v=="silhouette")return Label{L"Silhouette",L"轮廓阴影",L"輪廓陰影",L"シルエット"}.get();
        if(v=="nearest")return Label{L"Nearest",L"最近邻",L"最近鄰",L"最近傍"}.get();
        if(v=="linear")return Label{L"Linear",L"线性",L"線性",L"線形"}.get();
        if(v=="neutral")return Label{L"Neutral",L"中性",L"中性",L"ニュートラル"}.get();
        if(v=="balanced")return Label{L"Balanced",L"均衡",L"平衡",L"バランス"}.get();
        if(v=="shadow_clarity")return Label{L"Shadow detail",L"暗部增强",L"暗部增強",L"暗部補正"}.get();
        if(v=="quality")return Label{L"Quality",L"画质优先",L"畫質優先",L"画質優先"}.get();
        if(v=="performance")return Label{L"Performance",L"性能优先",L"效能優先",L"性能優先"}.get();
        if(v=="ultra_performance")return Label{L"Ultra perf.",L"极致性能",L"極致效能",L"最高性能"}.get();
        if(v=="d3d11")return L"Direct3D 11";
        if(v=="d3d12")return L"Direct3D 12";
        if(v=="vulkan")return L"Vulkan";
        if(kind==Kind::ViewKey && v=="None")return Label{L"Off",L"关",L"關",L"オフ"}.get();
        if(kind==Kind::Position && v=="-1")return Label{L"Top row",L"首行",L"首行",L"先頭行"}.get();
        if(v=="xinput")return L"XInput";
        if(v=="directinput")return L"DirectInput";
        if(v=="xess")return L"XeSS";
        if(v=="fsr1")return L"FSR 1";
        if(v=="taa")return L"TAA";
        if(v=="dlss")return L"DLSS";
        if(v=="dlaa")return L"DLAA";
        std::wstring result(v.begin(),v.end());
        if(kind==Kind::Speed || kind==Kind::Deadzone || kind==Kind::Trigger)result+=L"%";
        if(kind==Kind::Samples || kind==Kind::Aniso)result+=L"x";
        return result;
    }

    static bool individual_handgun(std::string_view key) {
        return key.rfind("handgun_kills.",0)==0 && key!="handgun_kills.all";
    }
    static std::wstring option_name(const Row &item) {
        if(!individual_handgun(item.key))return item.label.get();
        static constexpr Label prefix{L"Handgun boost - ",L"手枪强化 - ",L"手槍強化 - ",L"ハンドガン強化 - "};
        return std::wstring(prefix.get())+item.label.get();
    }
    static const Label &missing_asset() {
        static const Label missing{L"Not imported",L"未导入",L"未匯入",L"未導入"};
        return missing;
    }
    struct ResourceOptions {
        const Label *import_hint=nullptr;
        bool primary=true,alternate=true;
        bool disabled() const {return !primary && !alternate;}
        bool missing(std::string_view value) const {
            return disabled() || (value=="1" && !primary) || (value=="2" && !alternate);
        }
    };
    static ResourceOptions resources(const Row &item) {
        static const Label disc1{L"Import the original US Dreamcast release, Disc 1 (T1204N).",
            L"请导入 DC 美版初版原盘第 1 盘（T1204N）。",L"請匯入 DC 美版初版原盤第 1 片（T1204N）。",
            L"北米版ドリームキャスト初版のディスク1（T1204N）を取り込んでください。"};
        static const Label disc2{L"Import the original US Dreamcast release, Disc 2 (T1204N).",
            L"请导入 DC 美版初版原盘第 2 盘（T1204N）。",L"請匯入 DC 美版初版原盤第 2 片（T1204N）。",
            L"北米版ドリームキャスト初版のディスク2（T1204N）を取り込んでください。"};
        static const Label wii{L"Import the US Wii disc of The Darkside Chronicles (SBDE08 Rev 0).",
            L"请导入 Wii《暗黑历代记》美版原盘（SBDE08 Rev 0）。",L"請匯入 Wii《黑暗編年史》美版原盤（SBDE08 Rev 0）。",
            L"Wii『ダークサイド・クロニクルズ』北米版のディスク（SBDE08 Rev 0）を取り込んでください。"};
        const std::string_view key=item.key;
        if(key==duel_key)
            return recvx_dc_duel_available()?ResourceOptions{}:ResourceOptions{&disc2,false,false};
        if(key=="gameplay.dc_steve" || key=="gameplay.dc_wesker")
            return recvx_dc_available()?ResourceOptions{}:ResourceOptions{&disc1,false,false};
        const bool all=item.kind==Kind::Cast;
        if(!all && key.rfind("gameplay.wii_",0)!=0)return {};
        // A preset is selectable only when all six of its target files exist.
        // Single-outfit roles use the same file for both presets.
        ResourceOptions result;
        for(unsigned i=0;i<recvx_wii_count;++i) {
            if(!all && key!=recvx_wii_keys[i])continue;
            const auto role=static_cast<darkside::Role>(i);
            const bool first=darkside::imported(role,1u);
            const bool second=role<darkside::Alfred?darkside::imported(role,2u):first;
            result.primary=result.primary && first;
            result.alternate=result.alternate && second;
        }
        if(!result.primary || !result.alternate)result.import_hint=&wii;
        return result;
    }
    const Label *help(const std::string &key) const {
        if(key.rfind("controller.left_",0)==0 || key.rfind("controller.right_",0)==0) {
            static const Label axis{L"Minus reverses the axis. Custom action bindings take priority.",
                L"负号表示反向。自定义动作绑定优先。",L"負號表示反向。自訂動作綁定優先。",
                L"マイナスは軸を反転。個別のボタン設定を優先します。"};
            return &axis;
        }
        if(key=="states.save_current" || key=="states.load_current") {
            static constexpr Label snapshot_help=localized(SettingText::SlotShortcutHelp);
            return &snapshot_help;
        }
        if((key.rfind("hotkeys.",0)==0 && key!="hotkeys.shoulder_view") || key=="keyboard.soft_reset") {
            static const Label shortcut{L"Choose an unused key. Advanced settings accept more keys.",
                L"请选择未占用的按键。其他按键可在高级配置中输入。",L"請選擇未佔用的按鍵。其他按鍵可在進階設定輸入。",
                L"空いているキーを選択。その他のキーは詳細設定から入力できます。"};
            return &shortcut;
        }
        if(key.rfind("gameplay.jacket_",0)==0) {
            static const Label jacket{L"Story uses saved outfits. Wii models take priority.",
                L"跟随剧情时使用存档中的服装。Wii 模型优先。",
                L"跟隨劇情時使用存檔中的服裝。Wii 模型優先。",
                L"自動ではセーブ時の衣装を使います。Wiiモデルを優先します。"};
            return &jacket;
        }
        if(key.rfind("gameplay.wii_",0)==0) {
            static const Label model{L"Wii model takes priority over DC hair. Missing files keep the current look.",
                L"全身模型优先于 DC 发型。未安装对应模型时沿用现有外观。",
                L"全身模型優先於 DC 髮型。未安裝對應模型時沿用現有外觀。",
                L"DC の髪型より優先します。未導入なら元の外見を維持します。"};
            return &model;
        }
        if(key=="gameplay.lock_hp") {
            static const Label full{L"Stay at full HP. Cures and prevents poison. Blocks instant death.",
                L"始终保持满血，清除并免疫中毒，防止即死。",L"始終保持滿血，清除並免疫中毒，防止即死。",
                L"HP は常に最大。毒を解除し、毒と即死を防ぎます。"};
            static const Label caution{L"Damage and poison stop at 30 HP. Healing works. Blocks instant death.",
                L"受伤和中毒最多扣至 30 点生命值（橙色警戒），可正常治疗，防止即死。",
                L"受傷和中毒最多扣至 30 點生命值（橙色警戒），可正常治療，防止即死。",
                L"ダメージや毒で HP 30（橙）まで減少。回復可能。即死を防ぎます。"};
            static const Label one{L"Damage and poison stop at 1 HP. Healing works. Blocks instant death.",
                L"受伤和中毒最多扣至 1 点生命值，可正常治疗，防止即死。",
                L"受傷和中毒最多扣至 1 點生命值，可正常治療，防止即死。",
                L"ダメージや毒で HP 1 まで減少。回復可能。即死を防ぎます。"};
            const auto mode=get(key);
            if(mode=="full")return &full;
            if(mode=="caution")return &caution;
            if(mode=="one")return &one;
        }
        // Explain the selected control here.
        if(individual_handgun(key)) {
            static const Label enemy{L"Individual handgun boosts apply when global boost is off.",
                L"此项单独控制该敌人的手枪强化，关闭全局强化后生效。",L"此項單獨控制該敵人的手槍強化，關閉全域強化後生效。",
                L"全体強化がオフのとき、この敵に対してハンドガンを強化します。"};
            return &enemy;
        }
        static const std::map<std::string,Label> notes={
            {"graphics.backend",{L"Restart required. Check drivers and runtime support before switching.",
                L"重启生效。切换前请确认驱动和运行库支持，缺少依赖可能无法启动。",
                L"重新啟動後生效。請先確認驅動程式與執行環境支援，以免無法啟動。",
                L"要再起動。対応ドライバーとランタイムを確認してください。"}},
            {"hotkeys.shoulder_view",{L"Switch views in story mode. Choose an unused key.",
                L"切换剧情模式视角。请选择未被占用的按键。",L"切換劇情模式視角。請選擇未被佔用的按鍵。",
                L"本編の視点切替。未使用のキーを選んでください。"}},
            {"gameplay.player_appearance",{L"Applies when control returns. Saved after a successful switch.",
                L"恢复操作后切换，模型加载成功后写入配置。",L"恢復操作後切換，模型載入成功後寫入設定。",
                L"操作可能になると切り替わり、成功時に保存されます。"}},
            {"postprocess.movie_focus",{L"Feather movie grading at the edges. Requires movie grading.",
                L"柔化影片中心与边缘的明暗过渡，需开启影片调色。",L"柔化影片中心與邊緣的明暗過渡，需開啟影片調色。",
                L"動画の周辺をなめらかに減光。動画の色調補正が必要です。"}},
            {"display.aspect",{L"Applies with render size on save. HD art required for 16:9.",L"保存后立即调整渲染分辨率。16:9 需要高清素材。",L"儲存後立即調整渲染解析度。16:9 需要高畫質素材。",L"保存時に描画解像度も変更。16:9 には HD 素材が必要です。"}},
            {"display.fullscreen",{L"Borderless mode uses the desktop size.",L"无边框全屏使用桌面分辨率。",L"無邊框全螢幕使用桌面解析度。",L"全画面ではデスクトップのサイズを使用します。"}},
            {"display.resolution",{L"Window size only. Fullscreen uses the desktop size.",L"仅调整窗口尺寸。全屏时使用桌面分辨率。",L"僅調整視窗大小。全螢幕時使用桌面解析度。",L"ウィンドウ時のみ適用。全画面ではデスクトップに合わせます。"}},
            {"graphics.internal_resolution",{L"Scene resolution. A different aspect ratio adds black bars.",L"调整场景分辨率。比例与窗口不同时保留黑边。",L"調整場景解析度。比例與視窗不同時保留黑邊。",L"描画解像度を変更。縦横比が異なる場合は黒帯が入ります。"}},
            {"graphics.enhanced_lighting",{L"Add light from nearby fixtures in both views. The flashlight is independent.",L"两种视角都增加附近灯具的照明。手电筒独立控制。",L"兩種視角都增加附近燈具的照明。手電筒獨立控制。",L"両視点で周辺の照明を強化します。懐中電灯は別に制御します。"}},
            {"graphics.lighting_quality",{L"Use up to 3, 4, 6 or 8 local lights. Lower this if the frame rate drops.",L"同时计算最多 3、4、6 或 8 盏局部光源。帧率偏低时可调低。",L"同時計算最多 3、4、6 或 8 盞局部光源。幀率偏低時可調低。",L"局所光源を最大 3、4、6、8 個に制限します。動作が重い場合は下げてください。"}},
            {"graphics.reduced_fog",{L"Reduce fog per camera. Over-the-shoulder view uses the room average. Off restores original fog.",L"按镜头减淡雾气，越肩视角使用房间平均值。关闭后恢复原版雾气。",L"按鏡頭減淡霧氣，越肩視角使用房間平均值。關閉後恢復原版霧氣。",L"カメラごとに霧を薄くします。肩越し視点では部屋ごとに濃さを一定にします。オフで元の霧に戻ります。"}},
            {"graphics.character_shadows",{L"Choose classic shadows or soft character silhouettes.",L"选择原版阴影或按角色轮廓生成的柔和阴影。",L"選擇原版陰影或依角色輪廓產生的柔和陰影。",L"従来の影とキャラクターの輪郭に沿った影を切り替えます。"}},
            {"graphics.fsr_quality",{L"Only used with FSR 1. Performance lowers input resolution.",L"仅在开启 FSR 1 时生效。性能优先会降低输入分辨率。",L"僅在開啟 FSR 1 時生效。效能優先會降低輸入解析度。",L"FSR 1 使用時のみ有効。性能優先では入力解像度が下がります。"}},
            {"graphics.dlss_quality",{L"Only used when DLSS is enabled at launch.",L"仅在启动时启用 DLSS 后生效，不会自动启用 DLSS。",L"僅在啟動時啟用 DLSS 後生效，不會自動啟用 DLSS。",L"起動時に DLSS が有効な場合のみ反映されます。"}},
            {"graphics.xess_quality",{L"Only used when XeSS is enabled at launch.",L"仅在启动时启用 XeSS 后生效，不会自动启用 XeSS。",L"僅在啟動時啟用 XeSS 後生效，不會自動啟用 XeSS。",L"起動時に XeSS が有効な場合のみ反映されます。"}},
            {"textures.hd",{L"Use the optional HD pack. Missing textures use originals.",L"使用独立高清贴图包。未安装或缺图时沿用原图。",L"使用獨立高畫質貼圖包。未安裝或缺圖時沿用原圖。",L"追加パックを使用。ない画像は原版で表示します。"}},
            {"textures.hd_ui",{L"Title, results and inventory. Off uses 4:3 after restart.",L"标题、结算和道具栏。关闭后重启使用 4:3。",L"標題、結算和道具欄。關閉後重新啟動使用 4:3。",L"タイトル・リザルト・持ち物。オフで再起動後は 4:3。"}},
            {"textures.filter",{L"Original follows the filtering specified by each texture.",L"原版模式按每张纹理的原始设置过滤。",L"原版模式依各材質原始設定過濾。",L"オリジナルでは各テクスチャの設定に従います。"}},
            {"textures.anisotropy",{L"Improves oblique surfaces. 1x disables this filter.",L"提高斜视表面的清晰度。1x 关闭各向异性过滤。",L"提高斜視表面的清晰度。1x 關閉非等向性過濾。",L"斜めから見た面を鮮明にします。1x で無効になります。"}},
            {"postprocess.enabled",{L"Bypass grading without losing adjustments.",L"关闭调色可对照原始画面，保留手动参数。",L"關閉調色可對照原始畫面，保留手動參數。",L"補正を切っても調整値は保持されます。"}},
            {"postprocess.exposure",{L"Adjust exposure. 0 EV is neutral.",L"调节整体曝光，0 EV 为原始亮度。",L"調整整體曝光，0 EV 為原始亮度。",L"露出を調整します。0 EV で補正なし。"}},
            {"postprocess.gamma",{L"Above 1 brightens midtones and keeps black.",L"高于 1 时提亮中间调，保留纯黑。",L"高於 1 時提亮中間調，保留純黑。",L"1 より上で黒を保ちつつ中間調を明るくします。"}},
            {"postprocess.saturation",{L"0% is grayscale. 100% keeps original saturation.",L"0% 为黑白，100% 保持原始饱和度。",L"0% 為黑白，100% 保持原始飽和度。",L"0% で白黒、100% で元の彩度になります。"}},
            {"postprocess.contrast",{L"Above 100% increases light and dark separation.",L"高于 100% 时，明暗反差更强。",L"高於 100% 時，明暗反差更強。",L"100% より上で明暗の差が大きくなります。"}},
            {"postprocess.sharpen",{L"Negative softens. Positive sharpens unless FSR 1 is on.",L"负值柔化，正值锐化。开启 FSR 1 时不额外锐化。",L"負值柔化，正值銳化。開啟 FSR 1 時不額外銳化。",L"負でぼかし、正で鮮明化。FSR 1 使用時は追加の鮮明化なし。"}},
            {"postprocess.movies",{L"Also grade movies when scene grading is on.",L"开启场景调色后，影片也使用相同参数。",L"開啟場景調色後，影片也使用相同參數。",L"色調補正が有効なとき、動画にも適用します。"}},
            {"graphics.head_gore",{L"Changes the effect of headshots, not their damage.",L"调整命中头部后的表现，伤害不变。",L"調整命中頭部後的表現，傷害不變。",L"頭部命中時の表現を変更します。ダメージは変わりません。"}},
            {"graphics.hunter_decapitation",{L"Decapitation effect on a fatal Hunter attack.",L"猎杀者致命攻击时的斩首表现。",L"獵殺者致命攻擊時的斬首表現。",L"ハンターの即死攻撃による頭部欠損の表示を切り替えます。"}},
            {"ui.language",{L"Auto follows Windows. Language changes after saving.",L"自动跟随 Windows 界面语言。保存后切换。",L"自動跟隨 Windows 介面語言。儲存後切換。",L"自動では Windows の表示言語に従います。保存後に切り替えます。"}},
            {"ui.subtitles",{L"Auto hides subtitles in English and shows them in other languages.",L"自动模式下，英文关闭字幕，其他语言开启字幕。",L"自動模式下，英文關閉字幕，其他語言開啟字幕。",L"自動では英語のときだけ字幕を非表示にします。"}},
            {"controller.switch_hint",{L"Show a notice when the active input device changes.",L"切换键盘或手柄时显示提示。",L"切換鍵盤或控制器時顯示提示。",L"入力機器の切り替え時に通知を表示します。"}},
            {"gameplay.mouse_sensitivity",{L"Adjust free look and aim speed.",L"调整转动镜头和瞄准时的鼠标速度。",L"調整轉動鏡頭和瞄準時的滑鼠速度。",L"視点と照準の速度を調整します。"}},
            {"gameplay.mouse_invert_x",{L"Invert mouse look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的鼠标方向。",L"反轉越肩觀察、舉槍和開鏡時的滑鼠方向。",L"肩越しの視点移動と照準、スコープでマウス操作を反転します。"}},
            {"gameplay.mouse_invert_y",{L"Invert mouse look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的鼠标方向。",L"反轉越肩觀察、舉槍和開鏡時的滑鼠方向。",L"肩越しの視点移動と照準、スコープでマウス操作を反転します。"}},
            {"gameplay.stick_move_invert_x",{L"Invert stick movement in classic 3D and shoulder view only.",L"仅反转经典 3D 和越肩模式下的摇杆移动。",L"僅反轉經典 3D 和越肩模式下的搖桿移動。",L"クラシックの3D移動と肩越し移動でのみスティック操作を反転します。"}},
            {"gameplay.stick_move_invert_y",{L"Invert stick movement in classic 3D and shoulder view only.",L"仅反转经典 3D 和越肩模式下的摇杆移动。",L"僅反轉經典 3D 和越肩模式下的搖桿移動。",L"クラシックの3D移動と肩越し移動でのみスティック操作を反転します。"}},
            {"gameplay.stick_look_invert_x",{L"Invert stick look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的摇杆方向。",L"反轉越肩觀察、舉槍和開鏡時的搖桿方向。",L"肩越しの視点移動と照準、スコープでスティック操作を反転します。"}},
            {"gameplay.stick_look_invert_y",{L"Invert stick look and aim in shoulder view, including scopes.",L"反转越肩观察、举枪和开镜时的摇杆方向。",L"反轉越肩觀察、舉槍和開鏡時的搖桿方向。",L"肩越しの視点移動と照準、スコープでスティック操作を反転します。"}},
            {"gameplay.modern_default_run",{L"Default movement in modern view. Run switches speeds.",L"现代视角下的默认移动方式。用跑步键切换走跑。",L"現代視角下的預設移動方式。用跑步鍵切換走跑。",L"モダン視点の通常移動。走行ボタンで歩きと走りを切り替えます。"}},
            {"gameplay.classic_default_run",{L"Default movement in classic view. Run switches speeds.",L"经典视角下的默认移动方式。用跑步键切换走跑。",L"經典視角下的預設移動方式。用跑步鍵切換走跑。",L"従来視点の通常移動。走行ボタンで歩きと走りを切り替えます。"}},
            {"gameplay.infinite_healing",{L"Keep healing items after use. Mixing still consumes ingredients.",L"使用恢复药品时不消耗，合成仍消耗材料。",L"使用恢復藥品時不消耗，合成仍消耗材料。",L"回復アイテムは使用しても減りません。調合時は材料を消費します。"}},
            {"gameplay.modern_run_toggle",{L"Hold Run or press it to toggle. Swap shoulder is separate.",L"长按或点按跑步键。瞄准时的换肩键可单独设置。",L"長按或點按跑步鍵。瞄準時的換肩鍵可單獨設定。",L"走行の長押しと切替。肩切替は個別に設定できます。"}},
            {"gameplay.classic_run_toggle",{L"Hold Run or press it to toggle. Quick turn is separate.",L"长按或点按跑步键。后退时的快速转身键可单独设置。",L"長按或點按跑步鍵。後退時的快速轉身鍵可單獨設定。",L"走行の長押しと切替。クイックターンは個別に設定できます。"}},
            {"gameplay.classic_3d_default_run",{L"Classic 3D movement. Choose walk or run for the left stick and keypad.",L"设置经典视角下左摇杆和小键盘 3D 移动的默认速度。",L"設定經典視角下左搖桿和數字鍵盤 3D 移動的預設速度。",L"左スティックとテンキーでの3D移動時に歩くか走るかを選びます。"}},
            {"gameplay.classic_3d_run_toggle",{L"Classic 3D run. Tap Run to switch speeds or hold it for a temporary change.",L"经典 3D 移动时，点按跑步键切换走跑，或仅在按住时改变速度。",L"經典 3D 移動時，點按跑步鍵切換走跑，或僅在按住時改變速度。",L"3D移動中に走行ボタンで切り替えるか、押している間だけ変更します。"}},
            {"gameplay.modern_saves",{L"Defaults at room entry · RCtrl + 0–9 to load, RAlt + 1–7 to save.",L"进房快照默认按右 Ctrl 加 0–9 读取，右 Alt 加 1–7 保存。",L"進房快照預設按右 Ctrl 加 0–9 讀取，右 Alt 加 1–7 儲存。",L"入室時の状態を右 Ctrl＋0–9 で読込、右 Alt＋1–7 で保存。"}},
            {"gameplay.terminal_keyboard",{L"Type A–Z or 0–9. Backspace deletes, Enter submits, Esc exits.",L"可输入字母和数字。退格删除，回车提交，Esc 退出电脑。",L"可輸入字母和數字。退格刪除，Enter 送出，Esc 退出電腦。",L"英数字を入力。Backspace で削除、Enter で決定、Esc で終了。"}},
            {"gameplay.auto_skip_cutscenes",{L"Skip movies and cutscenes. Other scripted scenes fast-forward until input is needed.",L"自动跳过影片和剧情。无法跳过时快进，遇到交互恢复。",L"自動略過影片和劇情。無法略過時快轉，遇到互動恢復。",L"動画とイベントを省略。省略できない場面は操作が必要になるまで早送りします。"}},
            {"gameplay.quick_weapons",{L"Modern controls. Tap 1–4 or D-pad to equip, empty to unequip. Hold to edit. Left stick moves.",L"现代模式短按 1–4 或十字键切换，选空槽可卸装。长按编辑，左摇杆移动。",L"現代模式短按 1–4 或方向鍵切換，選空欄可卸裝。長按編輯，左搖桿移動。",L"肩越しで 1–4・十字キーで切替。空き枠で装備解除。長押しで編集、左スティックで移動。"}},
            {"gameplay.speedrun_timer",{L"Show IGT, RTA, practice LRT and splits. Timing continues when hidden.",L"显示游戏时间、实时时间、练习计时和分段。隐藏后继续计时。",L"顯示遊戲時間、實際時間、練習計時與分段。隱藏後繼續計時。",L"ゲーム時間、実時間、練習用 LRT と区間を表示。非表示でも計測します。"}},
            {"gameplay.speedrun_layout",{L"Choose the in-game panel, separate window or both.",L"选择游戏内面板、独立窗口或同时显示。",L"選擇遊戲內面板、獨立視窗或同時顯示。",L"ゲーム内、別ウィンドウ、または両方に表示します。"}},
            {"gameplay.speedrun_route",{L"Applies next run. Battle uses its own route. Custom reads personal/route.txt.",L"下一局生效。战斗模式单独分段。自定义读取 personal/route.txt。",L"下一局生效。戰鬥模式單獨分段。自訂讀取 personal/route.txt。",L"次のプレイから反映。バトルは専用、自作は personal/route.txt。"}},
            {"gameplay.speedrun_position",{L"Position of the in-game timer.",L"设置游戏内计时面板的位置。",L"設定遊戲內計時面板的位置。",L"ゲーム内のタイマー位置を選びます。"}},
            {"gameplay.speedrun_opacity",{L"Opacity of the in-game panel.",L"调节游戏内面板的不透明度。",L"調節遊戲內面板的不透明度。",L"ゲーム内の表示濃度を選びます。"}},
            {"gameplay.speedrun_link",{L"Start matching local LiveSplit splits next run. Turn off to disconnect.",L"下局启动本机同路线 LiveSplit，关闭立即断开。",L"下局啟動本機同路線 LiveSplit，關閉立即斷開。",L"次回から同じルートの LiveSplit と連携。オフで切断。"}},
            {"gameplay.dc_steve",{L"Hair, status portrait and Battle pictures on next load.",L"下次载入时替换发型、道具栏头像、选人照和结算图。",L"下次載入時替換髮型、道具欄頭像、選人照和結算圖。",L"次の読み込みから髪型・顔写真・選択画面とリザルト画像を変更します。"}},
            {duel_key,{L"Original duel and battle intro on next entry.",L"下次入场使用初版对决和战斗衔接。",L"下次入場使用初版對決和戰鬥銜接。",L"次の入場から初期版の対決と戦闘導入に変更します。"}},
            {"gameplay.claire_costume",{L"Story only, applied on costume selection.",L"只影响剧情模式，下次决定服装时生效。",L"只影響劇情模式，下次決定服裝時生效。",L"本編のみ。次の衣装判定から反映します。"}},
            {cast_key,{L"Set all six. Outfit B changes the three leads.",L"统一设置六项。第二套仅改变三位主角，其余三项同时开启。",L"統一設定六項。第二套僅改變三位主角，其餘三項同時開啟。",L"全員に適用。衣装 B は主役３人が別衣装、残りもオン。"}},
            {"gameplay.dc_wesker",{L"Use the original Battle photos and submarine ending picture.",L"下次进入战斗模式时使用初版证件照和潜艇结算图。",L"下次進入戰鬥模式時使用初版證件照和潛艇結算圖。",L"バトルゲームの写真と潜水艦のリザルト画像を初期版に変更します。"}},
            {"gameplay.skip_intro",{L"Go straight to the title screen on next launch.",L"下次启动时直接进入标题画面。",L"下次啟動時直接進入標題畫面。",L"次の起動時にタイトル画面を直接表示します。"}},
            {"gameplay.shoulder_view",{L"Free movement and aiming.",L"启用越肩移动和瞄准。",L"啟用越肩移動和瞄準。",L"肩越し視点で移動と照準。"}},
            {"gameplay.auto_shoulder_swap",{L"Switch shoulders if your view is blocked while aiming. Turn off for manual switching only.",L"瞄准时视野受阻会自动换肩。关闭后仅手动换肩，仍会贴墙收近。",L"瞄準時視野受阻會自動換肩。關閉後僅手動換肩，仍會貼牆拉近。",L"照準中に視界が遮られると自動で肩を切り替えます。オフでも手動で切り替えられます。"}},
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
            {"debug.aim_ray",{L"Show shot rays and hit markers in shoulder view.",L"越肩瞄准时显示射击路径和命中标记。",L"越肩瞄準時顯示射擊路徑和命中標記。",L"肩越し照準時に弾道と命中位置を表示します。"}},
#endif
            {"controller.deadzone",{L"Movement inside the dead zone is ignored and cannot switch devices.",L"死区内的摇杆移动不会触发操作或切换输入设备。",L"死區內的搖桿移動不會觸發操作或切換輸入裝置。",L"遊びの範囲内では操作も入力機器の切り替えも行いません。"}},
            {"controller.trigger_threshold",{L"Lower values register a lighter trigger press.",L"数值越低，轻按扳机就能触发。",L"數值越低，輕按扳機就能觸發。",L"値を下げると軽く引くだけで反応します。"}},
            {"controller.region",localized(SettingText::RegionHelp)},
            {"controller.device",localized(SettingText::ControllerHelp)},
            {"controller.backend",{L"Auto detects available devices. Keep keyboard access.",L"自动检测可用设备。更换驱动前请确保键盘可用。",L"自動偵測可用裝置。更換驅動前請確保鍵盤可用。",L"自動で入力機器を検出。変更時はキーボードを用意してください。"}},
            {"gameplay.adaptive_triggers",{L"Modern controls adjust trigger resistance by weapon on DualSense.",L"现代模式下，DualSense 扳机阻力随武器变化。",L"現代模式下，DualSense 扳機阻力隨武器變化。",L"モダン操作では武器に応じて DualSense のトリガーの重さが変わります。"}},
            {"controller.vibration",localized(SettingText::Rumble)},
            {"audio.output",localized(SettingText::Mix)},
            {"display.offset_x",localized(SettingText::MoveX)},
            {"display.offset_y",localized(SettingText::MoveY)},
            {"gameplay.auto_skip_doors",{L"Play doors and stairs in full, skip on input, or skip automatically.",L"开门和楼梯动画可完整播放、按键跳过或自动跳过。",L"開門及樓梯動畫可完整播放、按鍵略過或自動略過。",L"ドアと階段の演出をすべて見るか、手動または自動でスキップします。"}},
            {"states.history_limit",{L"Autosaves to keep, excluding favorites. 3/10/30/100/unlimited",L"保留最近的自动快照，含快捷槽。收藏不计入上限。",L"保留最近的自動快照，含快捷欄。收藏不計入上限。",L"お気に入りを除く自動保存数。3/10/30/100/unlimited"}},
            {"states.history_key",{L"Open save history in game. None disables.",L"游戏中打开存档历史，选择「关」可禁用。",L"遊戲中開啟存檔歷史，選擇「關」可停用。",L"ゲーム中に保存履歴を開く。オフで無効。"}},
            {"states.autosave",{L"Room autosaves fill 8, 9, then 0. After that, 0 holds the newest.",L"进房时依次写入 8、9、0 槽。写满后，最新自动快照始终在 0 槽。",L"進房時依序寫入 8、9、0 欄。寫滿後，最新自動快照一律在 0 欄。",L"入室時に８、９、０の順に自動保存。以降は０が最新です。"}},
            {"states.protect_auto",{L"Prevent manual saves in slots 8, 9 and 0.",L"开启后，不能手动覆盖自动存档槽 8、9、0。",L"開啟後，不能手動覆寫自動存檔欄位 8、9、0。",L"スロット 8・9・0 への手動保存を禁止します。"}},
            {"states.overlay",{L"Show the room autosave notice and preview.",L"进房自动保存成功时，显示左上角提示和底部预览。",L"進房自動儲存成功時，顯示左上角提示和底部預覽。",L"入室時の自動保存通知とプレビューを表示します。"}},
            {"gameplay.lock_hp",{L"Normal damage, poison and instant death rules apply.",L"受伤、中毒和即死按原版规则处理。",L"受傷、中毒和即死按原版規則處理。",L"ダメージ、毒、即死は通常どおりです。"}},
            {"gameplay.enemy_health",{L"Show enemy HP continuously or for 3 seconds after damage.",L"持续显示敌人血量，或在敌人受伤后显示 3 秒。",L"持續顯示敵人血量，或在敵人受傷後顯示 3 秒。",L"敵のHPを常に表示するか、ダメージを受けてから3秒間表示します。"}},
            {"gameplay.enemy_health_style",{L"Show a bar, remaining HP or both above each enemy.",L"在敌人头顶显示血条、剩余生命值或两者。",L"在敵人頭頂顯示血條、剩餘生命值或兩者。",L"敵の頭上にゲージ、残りHP、または両方を表示します。"}},
            {"gameplay.enemy_damage_numbers",{L"Enabling enemy HP also turns on damage numbers. You can toggle them separately.",L"开启敌人血量时一并开启伤害数字，之后可单独开关。",L"開啟敵人血量時同時開啟傷害數字，之後可單獨開關。",L"敵のHPを表示するとダメージ数値もオンになります。個別に変更できます。"}},
            {"handgun_kills.all",{L"Off uses individual enemy rules. Bosses have separate limits.",L"关闭后仍按各敌人的独立设置生效。部分首领需多次命中。",L"關閉後仍依各敵人的獨立設定生效。部分頭目需多次命中。",L"オフ時は敵ごとの設定を使用。ボスごとに必要命中数は異なります。"}},
            {"gameplay.handgun_random_headshot",{L"Applies to zombies and dogs. Handgun boost takes priority.",L"仅对丧尸和犬类生效。手枪强化优先。",L"僅對喪屍和犬類生效。手槍強化優先。",L"ゾンビと犬が対象。ハンドガン強化が優先されます。"}}
        };
        const auto it=notes.find(key);
        return it==notes.end()?nullptr:&it->second;
    }
    unsigned ok_mask_=0,back_mask_=0;
    HWND window_;
    WindowState &state_;
    recvx::QuadRenderer &renderer_;
    bool in_game_=false;
public:
    enum class Session { Resume, Typewriter, History, Save, Inventory, Travel, Title, Quit };
private:
    struct SessionRow {Session action;Label label;};
    Session requested_=Session::Resume;
    int requested_slot_=RECVX_ROOM_STATE_MANUAL_FIRST;
    bool armed_=false;
    bool session_page() const {return in_game_ && page_==last_page();}
    std::vector<SessionRow> session_rows() const {
        static const SessionRow entries[]={
            {Session::Resume,{L"Continue",L"继续游戏",L"繼續遊戲",L"ゲームを続ける"}},
            {Session::Typewriter,{L"Load typewriter save",L"读取打字机存档",L"讀取打字機存檔",L"タイプライターの記録を読む"}},
            {Session::History,{L"Load modern save",L"读取现代存档",L"讀取現代存檔",L"モダンセーブを読む"}},
            {Session::Save,{L"Save room entry",L"保存现代存档",L"儲存現代存檔",L"モダンセーブに保存"}},
            {Session::Title,{L"Return to title",L"回到标题界面",L"回到標題畫面",L"タイトルへ戻る"}},
            {Session::Quit,{L"Quit game",L"退出游戏",L"退出遊戲",L"ゲームを終了"}}
        };
        std::vector<SessionRow> rows{entries[0]};
        if(!state_.extra_session && sys->gm_mode!=3 && !state_.playing_title_demo) {
            rows.push_back(entries[1]);
            if(get("gameplay.modern_saves")=="true") {
                rows.push_back(entries[2]);rows.push_back(entries[3]);
            }
        }
        rows.push_back(entries[4]);rows.push_back(entries[5]);
        return rows;
    }
    static bool uses_slot(Session action) {return action==Session::Save || action==Session::History;}
    int session_input(bool up,bool down,bool left,bool right,bool confirm) {
        const auto rows=session_rows();
        if(row_>=rows.size())row_=0;
        const auto action=rows[row_].action;
        if(up || down)row_=cycle(row_,rows.size(),down);
        else if((left || right) && uses_slot(action)) {
            state_.state_slot=(state_.state_slot+(right?1u:9u))%RECVX_ROOM_STATE_SLOTS;
            armed_=false;
            return RECVX_OPTIONS_PAGE;
        }
        else if(confirm) {
            if(action==Session::History)return history_open();
            if(uses_slot(action) && state_.keyboard.modern_saves)state_.state_strip.show(state_.state_slot);
            if(action==Session::Save && recvx_room_state_is_auto(state_.state_slot) && get("states.protect_auto")=="true") {
                message_=Label{L"Protected slot",L"自动存档槽已保护",L"自動存檔欄位已保護",L"保護されたスロット"}.get();
                return RECVX_OPTIONS_BACK;
            }
            if(action!=Session::Resume && !armed_) {
                armed_=true;
                return RECVX_OPTIONS_ACCEPT;
            }
            armed_=false;
            requested_=action;
            requested_slot_=int(state_.state_slot);
            const int reply=finish();
            return reply==RECVX_OPTIONS_LEAVE?RECVX_OPTIONS_SAVED:reply;
        } else return RECVX_OPTIONS_STAY;
        armed_=false;
        return RECVX_OPTIONS_MOVE;
    }
    RecvxUiTextTexture text_;
    Edits edits_,expected_,grade_preview_;
    std::vector<RecvxPadChoice> pad_choices_;
    std::wstring pad_choice(const std::string &key) const {
        if(key.size()<6 || key=="default") {
            const auto count=pad_choices_.size();
            return std::wstring(setting_text(SettingText::FollowDriver))+L" ("+std::to_wstring(count)+L")";
        }
        const auto found=std::find_if(pad_choices_.begin(),pad_choices_.end(),
            [&](const auto &entry){return entry.key==key;});
        std::wstring name=found==pad_choices_.end()?std::wstring(setting_text(SettingText::Offline)):found->name;
        if(name.empty())name=key.front()=='w'?L"Windows":L"DirectInput";
        if(name.size()>19) {
            name.resize(18);
            if(IS_HIGH_SURROGATE(name.back()))name.pop_back();
            name+=L"…";
        }
        return (key.front()=='w'?L"W ":L"DI ")+std::wstring(key.begin()+2,key.begin()+6)+L" · "+name;
    }
    std::vector<std::string> samples_{"1"};
    size_t page_=0,row_=0,first_row_=0,choice_=0;
    enum class Focus { Pages, Rows, Prompt };
    Focus focus_=Focus::Pages,before_prompt_=Focus::Pages;
    bool visible_=false;
    const wchar_t *message_=nullptr;
    static size_t cycle(size_t index,size_t count,bool forward) {
        return (index+(forward?1:count-1))%count;
    }
    RecvxHostConsole::Option current(const std::string &key) const {
        if(key==cast_key) {
            const auto first=get(recvx_wii_keys[0]);
            for(unsigned i=1;i<recvx_wii_count;++i)
                if(get(recvx_wii_keys[i])!=(i>=3 && first=="2"?"1":first))return {"custom",true};
            return {first,true};
        }
        return state_.console.option(state_.keyboard,key);
    }
    std::string baseline(const std::string &key) const {
        if(edits_.count("postprocess.preset")) {
            const auto it=grade_preview_.find(key);
            if(it!=grade_preview_.end())return it->second;
        }
        return current(key).value;
    }
    std::string get(const std::string &key) const {
        const auto it=edits_.find(key);
        return it==edits_.end()?baseline(key):it->second;
    }
    const std::vector<Row> &visible_rows() const {
        const auto &rows=pages()[page_].rows;
        if(rows.empty() || std::string_view(rows.front().key)!="gameplay.modern_saves")return rows;
        // Keep shortcuts editable even when room snapshots are disabled.
        static const std::vector<Row> basic{rows.front()};
        return state_.extra_session || (in_game_ && sys->gm_mode==3)?basic:rows;
    }
    static constexpr size_t row_count=8;
    static constexpr int row_top=89,row_step=32,row_height=30;
    static constexpr int arrow_left=388,arrow_right=578,arrow_width=24;
    // Settings share the message face and weight. Keep the original pixel
    // sizes, hit boxes and fitting rules independent of the navigation labels.
    static void option_text(std::vector<RecvxUiLine> &lines,std::wstring text,int x,int y,
                            int width,int height,unsigned pixels,uint32_t color,bool center=false) {
        recvx::menu::label(lines,std::move(text),x,y,width,height,pixels,color,center,RecvxMenuRole::Body);
    }
    static void option_field(std::vector<RecvxUiLine> &lines,std::wstring name,int width,int y,int height,bool active) {
        option_text(lines,std::move(name),205,y,width,height,15,active?recvx::menu::gold:recvx::menu::ink);
    }
    template<class Box,class Text>
    static bool option_arrows(Box &box,Text &label,int left,int y,int height,bool active) {
        using recvx::menu::gold;
        for(int x:{left,arrow_right}) {
            if(!box(x,y+2,arrow_width,height-4,active?0xff745731u:0xff29383du) ||
               !box(x+3,y+height-3,arrow_width-6,1,active?gold:0xff806c4fu))return false;
            label(x==left?L"<":L">",x,y,arrow_width,height,17,active?gold:recvx::menu::muted,true);
        }
        return true;
    }
    bool dragging_=false;
    enum class List { None, Tabs, Settings, Bindings, Manual, Contents, Saves, Music,
    };
    List list_drag_=List::None;
    int list_grab_=0;
    static bool submenu(Kind kind) {
        return kind==Kind::Advanced || kind==Kind::ClassicKeys || kind==Kind::ShoulderKeys ||
               kind==Kind::PadKeys || kind==Kind::ModernPad;
    }
    void frame_row(size_t count) {
        if(row_>=count)row_=0;
        if(row_<first_row_)first_row_=row_;
        if(row_>=first_row_+row_count)first_row_=row_+1-row_count;
        first_row_=(std::min)(first_row_,count>row_count?count-row_count:0u);
    }
    void stop_drag() {
        if((dragging_ || music_drag_ || list_drag_!=List::None) && GetCapture()==window_) {
            ReleaseCapture();
            POINT point{};
            if(list_drag_!=List::Saves && !state_.suspended && GetForegroundWindow()==window_ &&
               GetCursorPos(&point) && ScreenToClient(window_,&point))
                state_.menu_mouse.anchor(int(point.x),int(point.y));
        }
        music_drag_=false;
        list_drag_=List::None;
        dragging_=false;
    }
    // Capture only the track. Keep the selected row fixed when dragging
    // vertically or beyond either end of the slider.
    int drag_input() {
        if(GetCapture()!=window_ || state_.suspended ||
           state_.console.open() || GetForegroundWindow()!=window_) {
            stop_drag();
            return RECVX_OPTIONS_STAY;
        }
        POINT cursor{};
        float u=0,v=0;
        pointer_x_=-1;
        if(GetCursorPos(&cursor) && ScreenToClient(window_,&cursor) && state_.width && state_.height) {
            const int x=std::clamp(int(cursor.x),0,int(state_.width)-1);
            // Use the fitted viewport on its centre line, even outside the panel.
            if(renderer_.menu_point(state_.width,state_.height,x,int(state_.height/2),u,v))
                pointer_x_=int(std::floor(u));
            else pointer_x_=x<int(state_.width/2)?0:639;
        }
        const bool released=!state_.key_down[VK_LBUTTON];
        if(music_drag_) {
            if(!music_open() || music_track_!=gallery_.playing || pointer_x_<0)stop_drag();
            else {
                music_seek_=std::clamp(pointer_x_-music_left,0,music_width);
                if(released) {
                    gallery_.scrub(unsigned(music_seek_),music_width);
                    stop_drag();
                }
            }
            return RECVX_OPTIONS_STAY;
        }
        const int result=pointer_x_<0?RECVX_OPTIONS_STAY:change_adjustment(visible_rows()[row_],true,true);
        if(released)stop_drag();
        return result;
    }
    static constexpr int tab_top=89,tab_step=32,tab_track=181;
    static constexpr size_t visible_tabs=9;
    size_t first_tab_=0;
    int tab_hover_=-1;
    bool tabs_locked() const {
        // The manual keeps its chapter selection outside the settings rows.
        return focus_==Focus::Rows || (focus_==Focus::Pages && page_==manual_page() && guide_hover_>=0);
    }
    void enter_page() {
        if(page_==manual_page()) {
            if(guide_hover_<0)guide_hover_=guide_first_;
        } else {
            if(music_open()) {music_tools_=false;music_transport_=-1;}
            focus_=Focus::Rows;
        }
    }
    void frame_tabs(bool reveal=true) {
        const size_t count=tab_count();
        const size_t last=count>visible_tabs?count-visible_tabs:0;
        first_tab_=(std::min)(first_tab_,last);
        if(!reveal)return;
        if(page_<first_tab_)first_tab_=page_;
        if(page_>=first_tab_+visible_tabs)first_tab_=page_+1-visible_tabs;
    }
    void scroll_tabs(size_t first,int delta) {
        first_tab_=first;
        if(tabs_locked())return;
        const size_t next=size_t(std::clamp(int(page_)+delta,0,int(last_page())));
        if(page_!=next)row_=first_row_=0;
        page_=next;
        focus_=Focus::Pages;
        guide_hover_=-1;
        armed_=false;
        message_=nullptr;
    }
    size_t manual_page() const {return pages().size();}
    // 标签可见性先于目的地初始化。标题和佣兵模式不显示穿越页。
    bool travel_page_available() const {return in_game_ && !recvx_monitor_merc_session();}
    // Keep the icon out of prose shaping and numeric font selection.
    static void favorite_icon(std::vector<RecvxUiLine> &lines,bool filled,int x,int y,
                              int width,int height,unsigned pixels,uint32_t color) {
        recvx::menu::label(lines,filled?L"★":L"☆",x,y,width,height,pixels,color,true,RecvxMenuRole::Button);
        lines.back().face=L"Source Han Sans CN";
    }
#include "options_music.inc"
    size_t bag_page() const {return music_page()+1;}
    bool is_bag_page() const {return travel_page_available() && page_==bag_page();}
    size_t travel_page() const {return bag_page()+1;}
    size_t last_page() const {return travel_page_available()?travel_page()+1:music_page()+1;}
    size_t tab_count() const {return last_page()+1;}
#include "options_travel.inc"
#include "options_inventory.inc"
    static constexpr size_t guide_offsets[]={4,19,32,47,62,73,92,111,124,135,144,157,168,177,188,199};
    static constexpr unsigned guide_art[]={0,1,2,3,4,4,5,5,5,5,5,4,1,0,7};
    static constexpr size_t chapters=std::size(guide_offsets)-1;
    static_assert(std::size(guide_art)==chapters);
    static constexpr size_t guide_controls=guide_offsets[chapters];
    static const wchar_t *manual_text(size_t row) {
        static constexpr const wchar_t *copy[][recvx_ui_columns]={
#include "manual_text.inc"
        };
        static_assert(std::size(copy)==guide_controls+recvx_control_count);
        return copy[row][unsigned(recvx_ui_language())-1];
    }
    static const wchar_t *action_name(RecvxControl action) {
        return manual_text(guide_controls+unsigned(action));
    }
#include "options_keys.inc"
#include "options_manual.inc"
    recvx::menu::ListScroll list_bar(List list) const {
        switch(list) {
        case List::Tabs:return {tab_track,tab_top,int(visible_tabs)*tab_step-2,
            int(tab_count()),int(visible_tabs),int(first_tab_)};
        case List::Music:return {601,music_top,music_step*int(MusicGallery::rows)-1,
            int(gallery_.count()),int(MusicGallery::rows),int(gallery_.first)};
        case List::Contents:return {606,guide_top,guide_step*guide_visible-2,
            int(chapters),guide_visible,guide_first_};
        case List::Manual:return {426,body_top,track_height,guide_rows_,visible_lines,guide_scroll_};
        case List::Bindings:return {606,106,int(visible_keys)*25,int(rows_.size()),int(visible_keys),int(scroll_)};
        case List::Settings:return {606,row_top,row_step*int(row_count)-2,
            int(visible_rows().size()),int(row_count),int(first_row_)};
        case List::Saves:
            if(const auto *save=recvx_monitor_typewriter_menu();
               save && save->released && save->phase==RECVX_TYPEWRITER_SELECT)
                return recvx::menu::save_scroll(int(save->top),RECVX_TYPEWRITER_SLOTS,RECVX_TYPEWRITER_ROWS);
            break;
        default:break;
        }
        return {};
    }
    bool list_input(List list) {
        using recvx::menu::ListScroll;
        if(list_drag_!=List::None && list_drag_!=list)stop_drag();
        if(list==List::None)return false;
        const ListScroll bar=list_bar(list);
        int y=pointer_y_;
        if(list_drag_!=List::None) {
            if(!bar.limit() || GetCapture()!=window_ || state_.suspended || state_.console.open() ||
               GetForegroundWindow()!=window_ || !state_.width || !state_.height) {
                stop_drag();
                return true;
            }
            POINT pos{};
            if(!GetCursorPos(&pos) || !ScreenToClient(window_,&pos)) {
                stop_drag();
                return true;
            }
            float u=0,v=0;
            const int h=int(state_.height);
            y=renderer_.menu_point(state_.width,state_.height,int(state_.width/2),
                std::clamp(int(pos.y),0,h-1),u,v)?int(std::floor(v)):(pos.y<h/2?0:479);
        } else {
            if(click_!=1 || !bar.hit(pointer_x_,y) || GetCapture())return false;
            list_grab_=bar.grab(y);
            if(state_.key_down[VK_LBUTTON]) {
                SetCapture(window_);
                if(GetCapture()==window_)list_drag_=list;
            }
        }
        // Thumb projection rounds to whole pixels. Inverting an unchanged
        // position can otherwise move the selection on press or release.
        const int index=(y-list_grab_==bar.start())?bar.first:bar.position(y,list_grab_);
        const size_t first=size_t(index);
        switch(list) {
        case List::Tabs:
            scroll_tabs(first,index-int(first_tab_));
            break;
        case List::Music:
            focus_=Focus::Rows;
            music_tools_=false;
            music_transport_=-1;
            gallery_.scroll(first);
            break;
        case List::Contents:
            enter_page();
            scroll_contents(index);
            break;
        case List::Manual:guide_scroll_=index;break;
        case List::Bindings:
            scroll_=first;
            binding_=std::clamp(binding_,first,first+visible_keys-1);
            resetting_=false;
            break;
        case List::Settings:
            focus_=Focus::Rows;
            first_row_=first;
            row_=std::clamp(row_,first,first+row_count-1);
            break;
        case List::Saves:recvx_monitor_save_scroll(unsigned(index));break;
        default:break;
        }
        if(!state_.key_down[VK_LBUTTON])stop_drag();
        return true;
    }
    static constexpr int scale_left=422,scale_width=146;
    static const recvx::PostParameter *parameter(const Row &item) {
        if(!adjustment(item.kind))return nullptr;
        const auto name=std::string_view(item.key).substr(std::string_view("postprocess.").size());
        for(const auto &param:recvx::post_parameters)if(name==param.name)return &param;
        return nullptr;
    }
    int change_adjustment(const Row &item,bool forward,bool drag=false) {
        const auto *param=parameter(item);
        const auto old=get(item.key);
        if(!param || old.empty())return RECVX_OPTIONS_BACK;
        const double step=item.kind==Kind::Exposure?5.0:item.kind==Kind::Number?10.0:
            param->maximum<=0.3f?0.5:1.0;
        const double pos=scalar(old)*100/step;
        double units=forward?std::floor(pos+1e-6)+1:std::ceil(pos-1e-6)-1;
        if(drag) {
            const double fraction=std::clamp(double(pointer_x_-scale_left)/scale_width,0.0,1.0);
            units=std::round((param->minimum+fraction*(param->maximum-param->minimum))*100/step);
        }
        const double number=std::clamp(units*step/100.0,double(param->minimum),double(param->maximum));
        const auto base=baseline(item.key);
        // Keep an off-grid INI value reachable when stepping back across it.
        const double initial=scalar(base);
        const bool crossed=!drag && (scalar(old)-initial)*(number-initial)<0;
        std::ostringstream out;out.imbue(std::locale::classic());out<<number;
        if(std::abs(scalar(old)-number)<1e-7)return RECVX_OPTIONS_STAY;
        if(crossed || std::abs(initial-number)<1e-7) {
            edits_.erase(item.key);expected_.erase(item.key);
        } else {
            expected_.emplace(item.key,current(item.key).value);
            edits_[item.key]=out.str();
        }
        return RECVX_OPTIONS_MOVE;
    }
    void consume_options_edges() {
        if(!in_game_) {
            clear_console_input(state_);
            return;
        }
        // Preserve the physical levels and the original gameplay snapshot,
        // including across an in-game Apply.
        state_.menu_mouse={};
        state_.wheel_remainder=state_.controls.wheel=0;
        consume_game_key_edges(state_);
    }
#include "options_advanced.inc"
#include "options_history.inc"
    int change(const Row &item,bool forward) {
        const auto access=resources(item);
        if(access.disabled())return RECVX_OPTIONS_STAY;
        if(item.kind==Kind::Advanced)return edit_advanced(item);
        if((state_.extra_session && item.key && std::string(item.key)=="gameplay.shoulder_view") ||
           ((state_.extra_session || (in_game_ && sys->gm_mode==3)) && std::string_view(item.key)=="gameplay.modern_saves")) {
            message_=Label{L"Setting unavailable",L"当前设置不可用",L"目前設定不可用",L"設定できません"}.get();
            return RECVX_OPTIONS_BACK;
        }
        if(item.kind==Kind::ClassicKeys || item.kind==Kind::ShoulderKeys || item.kind==Kind::PadKeys || item.kind==Kind::ModernPad) {
            pad_keys_=item.kind==Kind::PadKeys || item.kind==Kind::ModernPad;
            resetting_=diagram_=toggle_hover_=false;diagram_detail_=diagram_count_=0;
            binding_slot_=scroll_=0;
            keys_open_=true;
            shoulder_keys_=item.kind==Kind::ShoulderKeys || item.kind==Kind::ModernPad;
            prepare_keys();
            binding_=0;capture(false);
            return RECVX_OPTIONS_ACCEPT;
        }
        if(adjustment(item.kind))return change_adjustment(item,forward,track_click_);
        auto v=choices(item.kind);
        if(std::string_view(item.key)=="graphics.internal_resolution" && !state_.keyboard.wide_available)
            v.resize(5u);
        const auto old=get(item.key);
        const auto base=baseline(item.key);
        // Keep custom window sizes, FPS caps and legacy scales reachable
        // when cycling back. Returning to the base drops the draft edit.
        if(item.kind!=Kind::Cast && item.kind!=Kind::ControllerChoice && !base.empty() &&
           std::find(v.begin(),v.end(),base)==v.end())v.push_back(base);
        // Filter after restoring custom defaults so a stale INI cannot
        // reintroduce an absent outfit, including through the all-cast preset.
        if(access.import_hint) {
            v.erase(std::remove_if(v.begin(),v.end(),[&](const std::string &value) {
                return access.missing(value);
            }),v.end());
        }
        if(v.empty() || old.empty()) {
            message_=Label{L"Setting unavailable",L"当前设置不可用",L"目前設定不可用",L"設定できません"}.get();
            return RECVX_OPTIONS_BACK;
        }
        const auto it=std::find(v.begin(),v.end(),old);
        const auto &next=v[it==v.end()?(forward?0:v.size()-1):cycle(size_t(it-v.begin()),v.size(),forward)];
        if(item.kind==Kind::EnemyHealth && old=="off" && next!="off")
            draft("gameplay.enemy_damage_numbers","true");
        if(item.kind==Kind::ControllerChoice && old=="default" && v.size()==1) {
            message_=setting_text(SettingText::Offline);
            return RECVX_OPTIONS_STAY;
        }
        if(item.kind==Kind::Cast) {
            for(unsigned i=0;i<recvx_wii_count;++i)
                draft(recvx_wii_keys[i],i>=3 && next=="2"?"1":next);
            return RECVX_OPTIONS_MOVE;
        }
        if(item.kind==Kind::Offset && ((forward && old=="10") || (!forward && old=="-10")))
            return RECVX_OPTIONS_STAY;
        if(next=="false" && ((std::string_view(item.key)=="keyboard.enabled" && get("controller.enabled")=="false") ||
           (std::string_view(item.key)=="controller.enabled" && get("keyboard.enabled")=="false"))) {
            message_=Label{L"Keep a keyboard or controller enabled.",L"请保留键盘或手柄输入。",L"請保留鍵盤或控制器輸入。",L"入力機器を一つ以上有効にしてください。"}.get();
            return RECVX_OPTIONS_BACK;
        }
        if(item.kind==Kind::Driver && next=="xinput" && scalar(get("controller.device_index"))>3) {
            message_=Label{L"Choose controller 0–3 for XInput.",L"请先将手柄序号设为 0–3。",L"請先將控制器編號設為 0–3。",L"XInput は 0～3 を選択してください。"}.get();
            return RECVX_OPTIONS_BACK;
        }
        if((item.kind==Kind::Driver || item.kind==Kind::Device || item.kind==Kind::ControllerChoice) &&
           get("keyboard.enabled")=="false") {
            message_=Label{L"Enable keyboard input before changing the pad driver.",L"请先启用键盘，再更改手柄设备。",L"請先啟用鍵盤，再變更控制器裝置。",L"入力ドライバーを変更する前にキーボードを有効にしてください。"}.get();
            return RECVX_OPTIONS_BACK;
        }
        if((item.kind==Kind::Temporal && next!="off" &&
            (get("graphics.msaa_samples")!="1" || get("graphics.upscaler")!="off")) ||
           (((item.kind==Kind::Samples && next!="1") || (item.kind==Kind::Upscale && next!="off")) &&
             get("graphics.temporal_aa")!="off")) {
            message_=Label{L"Turn off the other AA or upscaler first.",L"请先关闭冲突的抗锯齿或放大选项。",L"請先關閉衝突的反鋸齒或放大選項。",L"競合する AA または拡大処理を先にオフにしてください。"}.get();
            return RECVX_OPTIONS_BACK;
        }
        if(item.kind==Kind::Aspect || std::string_view(item.key)=="graphics.internal_resolution")
            return draft_render_size(item.kind==Kind::Aspect,next);
        if(item.kind==Kind::Grade && next!=base) {
            auto preview=state_.console.grade_preview(next);
            if(preview.empty())return RECVX_OPTIONS_BACK;
            grade_preview_=std::move(preview);
        }
        if(next==base) {
            edits_.erase(item.key);expected_.erase(item.key);
        } else {
            expected_.emplace(item.key,current(item.key).value);
            edits_[item.key]=next;
        }
        return RECVX_OPTIONS_MOVE;
    }
    bool language_pending(const Row &item) const {
        return item.kind==Kind::Language && edits_.count(item.key)!=0;
    }
    int finish() {
        if(!edits_.empty()) {
            before_prompt_=focus_;
            focus_=Focus::Prompt;choice_=0;
            return RECVX_OPTIONS_ACCEPT;
        }
        focus_=Focus::Pages;
        return RECVX_OPTIONS_LEAVE;
    }
    int save_rejected(const char *reason) const {
        const auto lang=edits_.find("ui.language");
        fprintf(stderr,"Title options save rejected: target=%s language=%s reason=%s keys=%zu\n",
                in_game_?"game":"title",lang==edits_.end()?"unchanged":lang->second.c_str(),reason,edits_.size());
        // 保留草稿和错误提示，避免将保存失败播成用户主动取消。
        return RECVX_OPTIONS_STAY;
    }
    // Explain duplicate function keys only after the INI parser rejects a
    // draft. Swapping two assignments while editing remains possible.
    bool explain_shortcut_conflict() {
        const auto keys=choices(Kind::ViewKey);
        std::map<std::string,const Row *> owners;
        for(const auto &page:pages())for(const auto &item:page.rows) {
            if(item.kind!=Kind::ViewKey)continue;
            const auto key=get(item.key);
            if(key=="None" || std::find(keys.begin(),keys.end(),key)==keys.end())continue;
            const auto owner=owners.emplace(key,&item);
            if(owner.second)continue;
            binding_warning_=std::wstring(key.begin(),key.end())+
                Label{L" conflict · ",L"冲突 · ",L"衝突 · ",L"の重複 · "}.get()+
                option_name(*owner.first->second)+L" / "+option_name(item);
            message_=binding_warning_.c_str();
            return true;
        }
        return false;
    }
    int commit() {
        if(binding_collision())return save_rejected("bindings");
        auto settings=edits_,expected=expected_;
        // Preserve an explicit opt-out even when it equals the disk default.
        if(settings.count("gameplay.enemy_health") && !settings.count("gameplay.enemy_damage_numbers")) {
            const auto damage=current("gameplay.enemy_damage_numbers").value;
            settings.emplace("gameplay.enemy_damage_numbers",damage);
            expected.emplace("gameplay.enemy_damage_numbers",damage);
        }
        if(settings.count("keyboard.enabled") && get("keyboard.enabled")=="false" &&
           (!state_.keyboard.controller.enabled || !state_.controls.pad_connected ||
            get("controller.enabled")!="true" || settings.count("controller.backend") ||
            settings.count("controller.device_index") || settings.count("controller.device"))) {
            message_=Label{L"Connect a controller before disabling the keyboard.",
                L"关闭键盘前请先启用并连接手柄，并保留当前手柄设备。",
                L"關閉鍵盤前請先啟用並連接控制器，並保留目前的控制器裝置。",
                L"キーボードを切る前に、現在のパッドを有効にして接続してください。"}.get();
            return save_rejected("input-device");
        }
        const auto status=settings.empty()?Result::Saved:state_.console.save_options(state_.keyboard,settings,expected);
        if(status==Result::Saved) {
            consume_options_edges();
            if(!settings.empty())apply_console_settings(window_,state_);
            fprintf(stderr,"Title options saved: keys=%zu target=%s\n",edits_.size(),in_game_?"game":"title");
            edits_.clear();expected_.clear();
            focus_=Focus::Pages;
            return RECVX_OPTIONS_SAVED;
        }
        switch(status) {
        case Result::External:message_=Label{L"INI changed outside the game. Save cancelled.",L"配置文件已被外部修改，未覆盖。",L"設定檔已被外部修改，未覆寫。",L"設定ファイルが変更されたため保存できません。"}.get();break;
        case Result::Conflict:message_=Label{L"Setting changed. Discard and edit again.",L"设置已变动，请放弃草稿后重新调整。",L"設定已變動，請放棄草稿後重新調整。",L"設定が変更されました。破棄してやり直してください。"}.get();break;
        case Result::Invalid:
            if(explain_shortcut_conflict())return save_rejected("shortcut-conflict");
            message_=Label{L"Check settings and pending console changes.",L"请检查选项组合及控制台暂存值。",L"請檢查選項組合及主控台暫存值。",L"設定の組み合わせと保留中の変更を確認してください。"}.get();break;
        case Result::NoFile:message_=Label{L"No active INI. Launch with --config.",L"未加载配置文件，请用 --config 启动。",L"未載入設定檔，請用 --config 啟動。",L"--config で設定ファイルを指定してください。"}.get();break;
        default:message_=Label{L"Cannot write INI. Check access and retry.",L"写入失败，请检查写入权限后重试。",L"寫入失敗，請檢查寫入權限後重試。",L"保存できません。書き込み権限を確認してください。"}.get();break;
        }
        return save_rejected(status==Result::External?"external":status==Result::Conflict?"conflict":
                             status==Result::Invalid?"invalid":status==Result::NoFile?"no-file":"write");
    }
    int input(int action) {
        visible_=true;
        if(action!=RECVX_OPTIONS_IDLE || moved_ || click_ || wheel_ || state_.history.opening)tab_hover_=-1;
        if(state_.state_strip.menu_slot>=0 && state_.state_strip.menu_slot!=int(state_.state_slot)) {
            armed_=false;
            message_=nullptr;
        }
        if(travel_page_available() && !travel_generation_)travel_sync_current();
        if(action==RECVX_OPTIONS_PREVIEW) {stop_drag();return RECVX_OPTIONS_STAY;}
        if(in_game_ && state_.history.opening) {
            state_.history.opening=false;
            return history_open(true);
        }
        if(in_game_ && state_.history.active)return history_input(action);
        if(dragging_ || music_drag_) {
            if(action==RECVX_OPTIONS_IDLE && !click_)return drag_input();
            stop_drag();
        }
        track_click_=false;
        if(focus_!=Focus::Prompt)frame_tabs(!tabs_locked());
        const bool tabs=!reading_ && !keys_open_ && focus_!=Focus::Prompt &&
            (list_drag_==List::Tabs || (list_drag_==List::None && list_bar(List::Tabs).hit(pointer_x_,pointer_y_)));
        if(action!=RECVX_OPTIONS_IDLE || click_==2)stop_drag();
        else if(tabs && list_input(List::Tabs))return RECVX_OPTIONS_STAY;
        else if(list_input(reading_?List::Manual:keys_open_?
                (diagram_ || state_.binding_capture?List::None:List::Bindings):
                focus_==Focus::Prompt?List::None:
                page_==manual_page()?List::Contents:
                music_open()?List::Music:page_<pages().size()?List::Settings:List::None))return RECVX_OPTIONS_STAY;
        if(reading_)return read_input(action);
        if(keys_open_)return key_input(action);
        if(music_open() && action==RECVX_OPTIONS_IDLE && pointer_x_>=197 && pointer_x_<605 &&
           pointer_y_>=83 && pointer_y_<393 && (click_==1 || wheel_))return music_input(action);
        if(is_bag_page() && focus_!=Focus::Prompt) {
            bag_sync();
            if(action==RECVX_OPTIONS_IDLE && pointer_x_>=197 && pointer_x_<605 &&
               pointer_y_>=86 && pointer_y_<392 && (wheel_ || click_==1))
                return bag_pointer();
        }
        // 只在保存弹窗使用本次按下的方向，防止调整语言时按住的方向连发到“放弃”或“继续编辑”。
        // 鼠标滚轮和点击由后面的 pointer_input 单独处理。
        if(focus_==Focus::Prompt) {
            const auto *pad=recvx_pad_state(0);
            const unsigned direction=action==RECVX_OPTIONS_UP?0x1000u:action==RECVX_OPTIONS_DOWN?0x4000u:
                                     action==RECVX_OPTIONS_LEFT?0x8000u:action==RECVX_OPTIONS_RIGHT?0x2000u:0u;
            if(direction && pad && !(pad->press&direction))action=RECVX_OPTIONS_IDLE;
        }
        const auto oldPage=page_,oldRow=row_;
        const auto oldFocus=focus_;
        const auto oldChoice=choice_;
        const int lastGuide=guide_hover_;
        action=pointer_input(action);
        if(oldPage!=page_ || oldRow!=row_ || oldFocus!=focus_ ||
           (action!=RECVX_OPTIONS_IDLE && action!=RECVX_OPTIONS_CONFIRM)) {
            armed_=false;
            message_=nullptr;
        }
        // The chapter list owns movement until Left or Back returns to the tabs.
        if(page_==manual_page() && focus_==Focus::Pages && guide_hover_>=0) {
            if(action==RECVX_OPTIONS_LEFT || action==RECVX_OPTIONS_CANCEL) {
                guide_hover_=-1;
                return RECVX_OPTIONS_BACK;
            }
            if(action==RECVX_OPTIONS_UP || action==RECVX_OPTIONS_DOWN) {
                guide_hover_=int(cycle(size_t(guide_hover_),chapters,action==RECVX_OPTIONS_DOWN));
                frame_contents();
                return RECVX_OPTIONS_MOVE;
            }
            if(action==RECVX_OPTIONS_RIGHT)action=RECVX_OPTIONS_CONFIRM;
        }
        if(action==RECVX_OPTIONS_IDLE && guide_hover_>=0 && lastGuide!=guide_hover_)return RECVX_OPTIONS_MOVE;
        if(action==RECVX_OPTIONS_IDLE && (oldPage!=page_ || oldRow!=row_ || oldFocus!=focus_ || oldChoice!=choice_))
            return RECVX_OPTIONS_MOVE;
        if(action==RECVX_OPTIONS_IDLE)return RECVX_OPTIONS_STAY;
        message_=nullptr;
        const bool confirm=action==RECVX_OPTIONS_CONFIRM,back=action==RECVX_OPTIONS_CANCEL;
        const bool down=action==RECVX_OPTIONS_DOWN,up=action==RECVX_OPTIONS_UP;
        const bool left=action==RECVX_OPTIONS_LEFT,right=action==RECVX_OPTIONS_RIGHT;
        if(focus_==Focus::Prompt) {
            if(back || confirm) {
                const auto lang=edits_.find("ui.language");
                if(lang!=edits_.end())
                    fprintf(stderr,"Title options language prompt: target=%s from=%s to=%s action=%s choice=%zu region=%s ok=%x back=%x\n",
                            in_game_?"game":"title",recvx_ui_language_code(recvx_ui_language()),lang->second.c_str(),
                            back?"back":"confirm",choice_,state_.keyboard.pad_region.c_str(),ok_mask_,back_mask_);
            }
            if(back || (confirm && choice_==2)) {
                requested_=Session::Resume;focus_=before_prompt_;
                return RECVX_OPTIONS_BACK;
            }
            if(confirm) {
                if(!choice_)return commit();
                edits_.clear();expected_.clear();
                if(uses_slot(requested_) && !state_.keyboard.modern_saves)requested_=Session::Resume;
                return finish();
            }
            if(!up && !down && !left && !right)return RECVX_OPTIONS_STAY;
            choice_=cycle(choice_,3,down || right);
        } else if(music_open() && focus_==Focus::Rows) {
            return music_input(action);
        } else if(action==RECVX_OPTIONS_PREV || action==RECVX_OPTIONS_NEXT) {
            const bool forward=action==RECVX_OPTIONS_NEXT;
            const bool pinned=tabs_locked();
            page_=page_<last_page()?cycle(page_,last_page(),forward):(forward?0:last_page()-1);
            row_=first_row_=0;
            guide_hover_=-1;
            focus_=Focus::Pages;
            if(pinned)enter_page();
            frame_tabs();
        } else if(focus_==Focus::Pages) {
            if(back)return finish();
            if(right && page_==manual_page()) {
                enter_page();
                return RECVX_OPTIONS_MOVE;
            }
            if(right && (is_bag_page() || music_open())) {
                if(music_open()) {
                    gallery_.init();
                    music_tools_=true;
                    music_tool_=gallery_.count()?1u:0u;
                    music_transport_=-1;
                }
                focus_=Focus::Rows;
                return RECVX_OPTIONS_ACCEPT;
            }
            if(up || down) {page_=cycle(page_,tab_count(),down);row_=first_row_=0;}
            else if(confirm || (right && is_travel_page())) {
                if(!in_game_ && page_==last_page())return finish();
                if(page_==manual_page() && guide_hover_>=0)open_chapter(size_t(guide_hover_));
                else enter_page();
                return RECVX_OPTIONS_ACCEPT;
            } else return RECVX_OPTIONS_STAY;
        } else {
            if(back) {focus_=Focus::Pages;return RECVX_OPTIONS_BACK;}
            if(is_bag_page())return bag_input(up,down,left,right,confirm);
            if(is_travel_page())return travel_input(up,down,left,right,confirm);
            if(session_page())return session_input(up,down,left,right,confirm);
            const auto &rows=visible_rows();
            frame_row(rows.size());
            if(up || down) {
                row_=cycle(row_,rows.size(),down);
                frame_row(rows.size());
            } else if(confirm && language_pending(rows[row_])) {
                return finish();
            } else if(submenu(rows[row_].kind)) {
                return confirm?change(rows[row_],true):RECVX_OPTIONS_STAY;
            } else if(left || right) {
                return change(rows[row_],right);
            } else return RECVX_OPTIONS_STAY;
        }
        return RECVX_OPTIONS_MOVE;
    }
public:
    TitleOptions(HWND window,WindowState &state,recvx::QuadRenderer &renderer,MusicGallery &gallery,bool in_game=false)
        :window_(window),state_(state),renderer_(renderer),in_game_(in_game),gallery_(gallery) {
        state_.menu_mouse={};state_.wheel_remainder=0;
        if(in_game_)state_.options_panel=this;
        for(unsigned n:{2u,4u,8u})if(renderer.supports_scene_msaa(n))samples_.push_back(std::to_string(n));
    }
    ~TitleOptions() {
        gallery_.leave();
        stop_drag();capture(false);
        if(state_.options_panel==this) {
            if(state_.history.active)history_close();
            state_.options_panel=nullptr;
            release_shoulder_mouse(state_);
        }
        if(!release(renderer_))recvx_title_required("Options panel texture retirement");
    }
    void music_focus(bool gameplay) {
        if((dragging_ || music_drag_ || list_drag_!=List::None) &&
           MusicGallery::blocked(window_,state_,gameplay))stop_drag();
        gallery_.service(window_,state_,gameplay);
    }
    void tick() {
        visible_=false;
        const bool was_active=recvx_monitor_options_active()!=0;
        const bool map_open=in_game_ && !was_active && recvx_monitor_map_frame();
        const bool inventory=in_game_ && !was_active && !map_open && recvx_monitor_inventory_ui_active();
        const bool inspecting=inventory && recvx_monitor_inventory_controls()==RECVX_INVENTORY_INSPECT;
        const bool modal=in_game_ && !was_active && !map_open && !inventory && recvx_monitor_pointer_modal();
        const float side=inventory?inventory_side(renderer_):0.0f;
        // Approximate eight logical pixels in the fitted menu. A captured
        // slider reads the cursor directly and owns the whole gesture.
        const int slop=(std::max)(6,(std::min)(int(state_.width)/80,int(state_.height)/60));
        const bool anchored=state_.menu_mouse.anchored;
        auto edge=state_.menu_mouse.take(was_active || modal || (inventory && !inspecting),
                                         was_active?slop:0);
        if(was_active && anchored && (edge.wheel || edge.moved) &&
           (edge.x!=edge.anchor_x || edge.y!=edge.anchor_y))
            state_.wheel_remainder=0;
        if(was_active && (dragging_ || music_drag_ || list_drag_!=List::None)) {
            edge.wheel=state_.wheel_remainder=0;
            if(!edge.click)edge.moved=false;
        }
        const auto pointer=take_menu_pointer(window_,state_,renderer_,edge,side);
        const bool pointer_invalid=(edge.moved && !pointer.moved) || GetForegroundWindow()!=window_;
        if(pointer_invalid) {
            toggle_hover_=false;
            tab_hover_=-1;
        }
        const float x=pointer.x,y=pointer.y;
        moved_=pointer.moved;
        click_=pointer.click;
        wheel_=pointer.wheel;
        if((was_active || keys_open_) && (click_ || state_.captured_key) && state_.keyboard.enabled)
            recvx_input_menu_keyboard();
        pointer_x_=int(std::floor(x));pointer_y_=int(std::floor(y));
        if(was_active) {
            release_shoulder_mouse(state_);
            if(moved_ || click_ || wheel_ || dragging_ || music_drag_ || list_drag_!=List::None)
                recvx_monitor_options_activity();
        } else if(map_open) {
            release_shoulder_mouse(state_);
            recvx_monitor_map_mouse(x,y,click_,state_.controls.map_steps);
            state_.controls.map_steps=0;
        } else if(inventory) {
            release_shoulder_mouse(state_);
            if(state_.inspection_anchor_lost) {
                recvx_monitor_inventory_mouse_view(-1.0f,-1.0f,1,0,0.0f);
                state_.inspection_anchor_lost=false;
            }
            if(moved_ && inspecting) {
                TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT),TME_LEAVE,window_,0};
                TrackMouseEvent(&tracking);
            }
            recvx_monitor_inventory_mouse_view(x,y,moved_ || wheel_ || pointer_invalid,click_,side);
            recvx_monitor_inventory_wheel(wheel_);
        } else if(in_game_) {
            if(modal)release_shoulder_mouse(state_);
            else state_.wheel_remainder=0;
            if(!list_input(List::Saves))recvx_monitor_menu_mouse(x,y,moved_,click_,wheel_);
        }
        recvx_monitor_options_page([](void *context,int action,unsigned ok,unsigned cancel) {
            auto &menu=*static_cast<TitleOptions *>(context);
            menu.ok_mask_=ok;menu.back_mask_=cancel|0x100u;
            return menu.input(action);
        },this);
        recvx_system_continue();
        if(in_game_) {
            recvx_monitor_menu_mouse(-1,-1,0,0,0);
            recvx_monitor_map_mouse(-1,-1,0,0);
            recvx_monitor_inventory_mouse(-1,-1,0,0);
        }
        recvx_monitor_options_page(nullptr,nullptr);
        if(!visible_)tab_hover_=-1;
        if(!visible_ || !music_open() || (in_game_ && !recvx_monitor_options_active()))gallery_.leave();
        if(!visible_ && (list_drag_!=List::Saves || !recvx_monitor_typewriter_menu()))stop_drag();
        if(in_game_) {
            int preview=-1;
            bool saving=false;
            if(!state_.history.active && state_.keyboard.modern_saves && visible_ && session_page() && focus_==Focus::Rows && recvx_monitor_options_active()) {
                const auto rows=session_rows();
                if(row_<rows.size() && uses_slot(rows[row_].action)) {
                    preview=int(state_.state_slot);
                    saving=rows[row_].action==Session::Save;
                }
            }
            state_.state_strip.menu(preview,saving);
        }
        if(in_game_ && was_active && !recvx_monitor_options_active()) {
            release_shoulder_mouse(state_);
            if(state_.history.active)history_close();
            state_.history.opening=false;
            if(!release(renderer_))recvx_title_required("Game Options panel texture retirement");
            if(focus_==Focus::Prompt)requested_=Session::Resume;
            if(requested_!=Session::Travel)travel_generation_=0;
            if(requested_!=Session::Inventory)bag_={};
            armed_=false;
            capture(false);reading_=keys_open_=visible_=false;message_=nullptr;
            edits_.clear();expected_.clear();focus_=Focus::Pages;
            page_=first_tab_=row_=first_row_=choice_=0;guide_hover_=-1;guide_first_=0;
        }
    }
    void queue_inventory() {bag_wait_=60;}
    void service_inventory(bool allowed) {
        if(!bag_wait_)return;
        state_.quick.hide();
        const int result=allowed?recvx_monitor_bag_apply(&bag_.live,bag_.words.data()):0;
        if(result==2 && --bag_wait_)return;
        bag_wait_=0;
        bag_={};
        if(result<0) {
            recvx_title_required("inventory.editor.original-equip");
            return;
        }
        if(result==1) {
            state_.quick.selected_empty=0;
            state_.quick.initialized=false;
            RecvxQuickBag live{};
            if(recvx_monitor_quick_bag(&live))state_.quick.refresh(live);
            state_.run.mark(RecvxRunTravel);
        }
        state_.overlay.put("inventory.edit",result==1?
            Label{L"Inventory updated · Practice",L"道具栏已更新 · 练习模式",L"道具欄已更新 · 練習模式",L"所持品を更新・練習モード"}.get():
            Label{L"Inventory unchanged. Return to normal control.",L"未写入道具栏，请恢复正常操控后重试",L"未寫入道具欄，請恢復正常操控後重試",L"更新できません。操作可能な時に再試行してください"}.get(),1,3.0);
    }
    int submit_travel(bool allowed) {
        const auto *entry=recvx_room_directory_entry(travel_index_);
        const uint64_t generation=travel_generation_;
        travel_generation_=0;
        if(!allowed || !entry || !generation || generation!=recvx_monitor_room_generation())return -1;
        return recvx_monitor_teleport_request(entry->stage,entry->room,entry->room_case,travel_pos_);
    }
    Session take_session(int &selected_slot) {
        if(recvx_monitor_options_active() || focus_==Focus::Prompt)return Session::Resume;
        selected_slot=requested_slot_;
        const auto result=requested_;
        requested_=Session::Resume;
        return result;
    }
    bool visible() const {return visible_;}
    static constexpr unsigned slot=recvx::QuadRenderer::title_options_slot;
    bool release(recvx::QuadRenderer &renderer) {
        if(!release_plate(renderer) || !release_travel(renderer) || !release_bag(renderer))return false;
        if(!text_.key.empty() && !renderer.release_texture(slot))return false;
        text_={};
        return true;
    }
    bool draw(recvx::QuadRenderer &renderer,unsigned white) {
        if(!renderer.select_texture(white))return false;
        auto box=[&](int x,int y,int w,int h,uint32_t color) {
            return recvx::menu::box(renderer,x,y,w,h,color);
        };
        using recvx::menu::gold;
        using recvx::menu::ink;
        using recvx::menu::muted;
        using recvx::menu::teal;
        const bool prompt=focus_==Focus::Prompt;
        std::vector<RecvxUiLine> lines;
        auto label=[&](std::wstring s,int x,int y,int w,int h,unsigned px,uint32_t color,bool center=false,bool heading=false) {
            const unsigned size=px>=18 || (!heading && px==16) ? px-2 : px-1;
            recvx::menu::label(lines,std::move(s),x,y,w,h,size,color,center,
                heading?(size>=18?RecvxMenuRole::Title:RecvxMenuRole::Label):RecvxMenuRole::Button);
        };
        if(reading_)return draw_manual(white,box,label,lines);
        if(!release_plate(renderer))return false;
        recvx::menu::frame(lines);
        if(!box(0,0,640,480,0x9604070au) || !box(24,24,592,432,0xee10191fu) ||
           !box(35,78,570,1,0xff756248u))return false;
        if(in_game_ && state_.history.active)
            return history_draw(white,box,label,lines) && recvx_ui_text_draw(renderer,slot,text_,lines);
        if(!box(35,394,570,1,0xff756248u))return false;
        label(Label{L"Options",L"增强设置",L"增強設定",L"オプション"}.get(),40,32,125,38,24,gold,false,true);
        label(port_title(),165,edits_.empty()?36:26,435,27,14,muted,false,true);
        lines.back().right_aligned=true;
        if(!edits_.empty()) {
            label(std::wstring(Label{L"Unsaved  ",L"未保存  ",L"未儲存  ",L"未保存  "}.get())+
                std::to_wstring(edits_.size()),410,51,190,25,14,teal,false,true);
            lines.back().right_aligned=true;
        }

        if(keys_open_)return key_draw(box,label,lines) && recvx_ui_text_draw(renderer,slot,text_,lines);
        const Label leave=in_game_?Label{L"Session",L"游戏管理",L"遊戲管理",L"ゲーム管理"}:Label{L"Return",L"返回标题",L"返回標題",L"タイトルへ"};
        const Label restart{L"Restart required",L"保存后重启生效",L"儲存後重啟生效",L"再起動後に反映"};
        const Label onSave{L"Apply on save",L"保存后生效",L"儲存後生效",L"保存後に反映"};
        const Label *hint=nullptr;
        bool locked=false;
        if(prompt) {
            label(Label{L"Save these changes?",L"保存本次修改？",L"儲存本次變更？",L"変更を保存しますか？"}.get(),
                48,94,544,40,21,ink,true,true);
            bool reboot=false;
            for(const auto &edit:edits_)if(!current(edit.first).live)reboot=true;
            label((reboot?restart:onSave).get(),48,138,544,30,16,teal,true);
            const Label buttons[]={
                {L"Save and continue",L"保存并继续",L"儲存並繼續",L"保存して進む"},
                {L"Discard changes",L"放弃修改",L"放棄變更",L"変更を破棄"},
                {L"Keep editing",L"继续编辑",L"繼續編輯",L"編集に戻る"}};
            for(size_t i=0;i<3;++i) {
                const int y=188+int(i)*48;
                if(i==choice_ && !box(152,y,336,40,0xff345052u))return false;
                label(buttons[i].get(),152,y,336,40,18,i==choice_?gold:ink,true);
            }
            if(!state_.console.has_ini() && !edits_.empty() && !message_)
                message_=Label{L"No active INI. Launch with --config.",L"未加载配置文件，请用 --config 启动。",L"未載入設定檔，請用 --config 啟動。",L"--config で設定ファイルを指定してください。"}.get();
        } else {
            const bool pinned=tabs_locked();
            frame_tabs(!pinned);
            if(!list_bar(List::Tabs).draw(box,0xffd5b27cu))return false;
            constexpr int tab_height=tab_step-2;
            const auto tab_end=(std::min)(tab_count(),first_tab_+visible_tabs);
            for(size_t i=first_tab_;i<tab_end;++i) {
                const auto name=i<pages().size()?pages()[i].name.get():
                    i==music_page()?music_name():i==manual_page()?manual_text(0):travel_page_available() && i==bag_page()?
                        Label{L"Edit inventory",L"道具栏编辑",L"道具欄編輯",L"所持品の編集"}.get():
                    travel_page_available() && i==travel_page()?
                        Label{L"Room travel",L"房间穿越",L"房間穿越",L"部屋移動"}.get():leave.get();
                const int y=tab_top+int(i-first_tab_)*tab_step;
                const bool active=i==page_;
                if(active) {
                    if(!box(34,y,142,tab_height,pinned?0xff233439u:0xff345052u) ||
                       !box(34,y,3,tab_height,gold))return false;
                } else if(pinned && tab_hover_==int(i) && !box(34,y,142,tab_height,0xff1c2b31u))return false;
                label(name,40,y,133,tab_height,16,active?gold:muted,false,true);
            }
            if(page_==manual_page()) {
                label(manual_text(0),205,89,390,36,22,gold,true,true);
                if(!list_bar(List::Contents).draw(box,0xffd5b27cu))return false;
                for(int index=guide_first_;index<guide_first_+guide_visible && index<int(chapters);++index) {
                    const int y=guide_top+(index-guide_first_)*guide_step;
                    const bool selected=index==guide_hover_;
                    if(selected && !box(206,y,388,26,0xff345052u))return false;
                    recvx::menu::label(lines,guide_number(size_t(index)+1)+L"    "+manual_text(guide_offsets[index]),
                          215,y,375,26,14,selected?gold:ink,false,RecvxMenuRole::Label);
                }
                recvx_ui_badge(lines,recvx_ui_prompt(ok_mask_),399,352,46,30);
            } else if(music_open()) {
                if(!music_draw(box,label,lines))return false;
            } else if(session_page()) {
                const auto rows=session_rows();
                for(size_t n=0;n<rows.size();++n) {
                    const auto action=rows[n].action;
                    const bool selected=focus_==Focus::Rows && row_==n;
                    const int y=97+int(n)*41;
                    if(selected && !box(197,y,407,36,0xff345052u))return false;
                    option_text(lines,rows[n].label.get(),212,y,245,36,14,selected?gold:ink);
                    if(uses_slot(action)) {
                        option_text(lines,std::to_wstring(state_.state_slot),488,y,76,36,14,selected?gold:muted,true);
                        for(int x:{461,567}) {
                            if(!box(x,y+5,arrow_width,26,selected?0xff745731u:0xff29383du))return false;
                            label(x==461?L"<":L">",x,y,arrow_width,36,17,selected?gold:muted,true);
                        }
                    }
                }
                const bool preview=state_.state_strip.menu_slot>=0;
                if(preview && !state_.state_strip.draw(renderer,400,388,154,1,
                        get("states.protect_auto")=="true",true))return false;
                if(preview && !renderer.select_texture(white))return false;
                if(armed_ && !preview)label(Label{L"Confirm again to proceed",L"再次确认以执行此操作",L"再次確認以執行此操作",L"もう一度決定すると実行します"}.get(),200,350,399,30,15,gold,true);
                if(focus_==Focus::Rows && row_<rows.size() && uses_slot(rows[row_].action)) {
                    static const Label slots{L"Left / right selects a slot. Manual 1–7, auto 8, 9, 0.",L"左右选择槽位。手动存档 1–7，自动存档 8、9、0。",L"左右選擇欄位。手動存檔 1–7，自動存檔 8、9、0。",L"左右で選択。手動保存は 1–7、自動保存は 8・9・0。"};
                    static const Label again{L"Confirm again to proceed",L"再次确认以执行此操作",L"再次確認以執行此操作",L"もう一度決定すると実行します"};
                    static const Label history_hint{L"Confirm to browse saves. Left/right previews quick slots.",L"确认打开存档历史，左右预览快捷槽。",L"確認開啟存檔歷史，左右預覽快捷欄。",L"決定で履歴を開く。左右でスロットをプレビュー。"};
                    hint=rows[row_].action==Session::History?&history_hint:armed_?&again:&slots;
                }
            } else if(is_bag_page()) {
                if(!bag_.live.generation)bag_sync();
                if(!bag_draw(white,box,label,hint))return false;
            } else if(is_travel_page()) {
                if(!travel_draw(white,box,label,lines,hint))return false;
            } else if(page_==last_page()) {
                label(leave.get(),198,160,404,42,22,gold,true,true);
                label(Label{L"Back to the title menu",L"返回开始菜单",L"返回開始選單",L"タイトル画面に戻る"}.get(),
                    198,210,404,36,16,ink,true);
            } else {
                const auto &page=pages()[page_];
                const auto &items=visible_rows();
                frame_row(items.size());
                if(std::any_of(items.begin(),items.end(),[](const Row &entry){
                    return entry.kind==Kind::ControllerChoice;
                })) {
                    pad_choices_=recvx_controller_devices();
                    if(!pad_choices_.empty() && message_==setting_text(SettingText::Offline))message_=nullptr;
                }
                if(focus_==Focus::Rows && items[row_].kind!=Kind::Advanced)hint=help(items[row_].key);
                if(!hint)hint=&page.help;
                const int height=row_height;
                const auto end=(std::min)(items.size(),first_row_+row_count);
                if(!list_bar(List::Settings).draw(box,0xffd5b27cu))return false;
                for(size_t i=first_row_;i<end;++i) {
                    const auto &item=items[i];
                    const bool active=focus_==Focus::Rows && row_==i;
                    const char *group=item.kind==Kind::ClassicKeys?"classic_keys.":
                        item.kind==Kind::ShoulderKeys?"modern_keys.":item.kind==Kind::ModernPad?"modern_pad.":
                        item.kind==Kind::PadKeys?"classic_pad.":nullptr;
                    const bool edited=item.kind==Kind::Advanced ? advanced_changed(item) :
                        item.kind==Kind::Cast ? std::any_of(edits_.begin(),edits_.end(),[](const auto &entry) {
                            return entry.first.rfind("gameplay.wii_",0)==0;
                        }) : group ?
                        std::any_of(edits_.begin(),edits_.end(),[group](const auto &entry) {
                            return entry.first.rfind(group,0)==0;
                        }) : edits_.count(item.key)!=0;
                    const int y=row_top+int(i-first_row_)*row_step;
                    const auto access=resources(item);
                    if(active && !box(197,y,407,height,access.disabled()?0xff27363du:0xff345052u))return false;
                    if(access.disabled()) {
                        constexpr uint32_t gray=0xff889499u;
                        if(active) {
                            locked=true;
                            hint=access.import_hint;
                            if(!box(197,y+4,3,height-8,gold))return false;
                        }
                        option_text(lines,option_name(item),205,y,181,height,15,gray);
                        option_text(lines,missing_asset().get(),413,y,164,height,14,gray,true);
                        continue;
                    }
                    if(edited && !box(197,y+5,3,height-10,teal))return false;
                    auto caption=option_name(item);
                    if(std::string_view(item.key)=="textures.hd") {
                        const auto shortcut=get("hotkeys.hd_textures");
                        if(!shortcut.empty() && shortcut!="None")
                            caption+=L" · "+std::wstring(shortcut.begin(),shortcut.end());
                    }
                    option_field(lines,caption,181,y,height,active);
                    if(item.kind==Kind::Advanced) {
                        option_text(lines,edited?Label{L"Edited",L"已修改",L"已修改",L"変更済み"}.get():
                            Label{L"Edit…",L"编辑…",L"編輯…",L"編集…"}.get(),413,y,164,height,14,edited?teal:muted,true);
                        label(L">",arrow_right,y,arrow_width,height,17,active?gold:muted,true);
                        continue;
                    }
                    const auto selected=get(item.key);
                    const auto *param=parameter(item);
                    if(param) {
                        const double fraction=(scalar(selected)-param->minimum)/(param->maximum-param->minimum);
                        const int mark=int(std::round(std::clamp(fraction,0.0,1.0)*scale_width));
                        if(!box(scale_left,y+height-4,scale_width,2,0xff526268u) ||
                           (mark && !box(scale_left,y+height-4,mark,2,active?gold:teal)) ||
                           !box(scale_left+mark-2,y+height-6,4,6,active?gold:ink))return false;
                    }
                    const bool missing=access.missing(selected);
                    if(active && access.import_hint)hint=access.import_hint;
                    option_text(lines,missing?std::wstring(missing_asset().get()):
                                item.kind==Kind::ControllerChoice?pad_choice(selected):display(item.kind,selected),
                                413,y,164,param?height-6:height,item.kind==Kind::Language?13u:14u,
                                edited?teal:active?gold:muted,true);
                    if(item.kind==Kind::Language && selected!="auto") {
                        RecvxUiLanguage preview;
                        if(recvx_ui_language_parse(selected,preview))lines.back().language=preview;
                    }
                    if(!group) {
                        if(!option_arrows(box,label,arrow_left,y,height,active))return false;
                    } else label(L">",arrow_right,y,arrow_width,height,17,active?gold:muted,true);
                }
                label(std::to_wstring(row_+1)+L" / "+std::to_wstring(items.size()),521,351,81,31,14,muted,true);
                if(locked) {
                    label(Label{L"Setting unavailable",L"当前设置不可用",L"目前設定不可用",L"設定できません"}.get(),
                          202,351,311,31,15,muted,true);
                } else if(focus_==Focus::Rows) {
                    {
                        const bool live=current(items[row_].key).live &&
                            std::string_view(items[row_].key)!="gameplay.skip_intro";
                        const Label nextRoom{L"Next room entry",L"下次进房生效",L"下次進房生效",L"次の入場から"};
                        const bool duel=std::string_view(items[row_].key)==duel_key;
                        const Label nextRun{L"Next run",L"下一局生效",L"下一局生效",L"次回から反映"};
                        const bool delayed=items[row_].kind==Kind::TimerRoute ||
                            (std::string_view(items[row_].key)=="gameplay.speedrun_link" && get(items[row_].key)=="true");
                        const auto &row=items[row_];
                        const bool driver=row.kind==Kind::Driver || row.kind==Kind::Device;
                        if(driver && get("controller.device")!="default")
                            label(setting_text(SettingText::ControllerChoice)+std::wstring(L" · ")+
                                  pad_choice(get("controller.device")),202,351,311,31,14,gold,true);
                        else label((duel?nextRoom:delayed?nextRun:live?onSave:restart).get(),202,351,311,31,15,
                                   live && !delayed?teal:gold,true);
                    }
                } else {
                    label(Label{L"Press OK to edit",L"按确认键进入本页",L"按確認鍵進入本頁",L"決定で項目を選択"}.get(),
                        202,351,311,31,15,muted,true);
                }
            }
        }
        const bool show_message=message_ && !locked;
        if(show_message || hint) {
            label(show_message?message_:hint->get(),32,397,576,28,14,show_message?gold:ink,true);
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Body);
            if(!show_message)recvx_ui_prose_face(lines.back());
        }
        const Label select{L"OK",L"确认",L"確認",L"決定"};
        const Label cancel{L"Back",L"返回",L"返回",L"戻る"};
        const Label move{L"Select",L"选择",L"選擇",L"選択"};
        const Label edit{L"Adjust",L"调整",L"調整",L"変更"};
        const bool editing=focus_==Focus::Rows;
        constexpr bool browsing=false;
        const bool customize=editing && (browsing || (page_<pages().size() && submenu(visible_rows()[row_].kind)));
        auto icon=[&](unsigned mask,int x){recvx_ui_badge(lines,recvx_ui_prompt(mask),x,425,34,25);};
        const bool adjusting=editing && !customize && !locked;
        icon(adjusting?0x8000u:0x1000u,62);
        icon(adjusting?0x2000u:0x4000u,96);
        label(browsing?recvx_ui_text(RecvxUiText::MenuSelect):(adjusting?edit:move).get(),
              116,424,84,27,14,muted);
        if(!editing || music_open() || session_page() || is_bag_page() || is_travel_page() || customize ||
           (page_<pages().size() && language_pending(visible_rows()[row_]))) {
            icon(ok_mask_,248);
            label(browsing?recvx_ui_text(RecvxUiText::MenuConfirm):select.get(),267,424,72,27,14,ink);
        }
        icon(back_mask_,378);
        label(browsing?recvx_ui_text(RecvxUiText::MenuBack):cancel.get(),397,424,72,27,14,ink);
        if(!prompt) {
            icon(4u,494);icon(8u,532);
            const Label tab{L"Page",L"翻页",L"翻頁",L"切替"};
            label(tab.get(),
                  548,424,60,27,14,muted);
        }
        return recvx_ui_text_draw(renderer,slot,text_,lines);
    }
};
