'use strict';

const playerGuides = {
  "zh-CN": {
    "heading": "从美版 PS2 到 Windows 原生版",
    "intro": "从固定镜头到越肩瞄准，从打字机到进房快照，以下按实际玩法介绍 v1.0.53 的变化。快捷键沿用默认设置，改键后以游戏内提示为准。部分条目涉及敌人和剧情演出。",
    "sections": [
      {
        "title": "画面与声音",
        "items": [
          [
            "分辨率与画幅",
            "窗口尺寸和场景渲染分辨率可以分开调，支持无边框全屏。预设从 480p 到 4K，也可手动输入尺寸。可保留 4:3，或同时安装 ui 和 textures 包开启 16:9。部分固定镜头为宽屏重新取景。缺少所需素材时回到 4:3。显示帧率可不限或限制在 30–240 FPS，游戏逻辑仍按每秒 30 次推进。"
          ],
          [
            "光照、雾气与角色阴影",
            "固定镜头按每个机位减淡雾气，越肩视角取房间平均值。关闭减雾即可恢复原版浓度。增强光照让灯具照亮附近场景，四档最多同时计算 3、4、6 或 8 盏局部光源。角色可用柔和的轮廓阴影，也可切回原版阴影。手电筒单独控制。"
          ],
          [
            "画质与调色",
            "默认使用 Direct3D 11。支持纹理过滤、各向异性过滤、MSAA、FXAA、TAA 和 FSR 1。DLSS、DLAA、XeSS 依赖相应硬件、驱动和运行库。使用时域抗锯齿时关闭 MSAA。可调曝光、暗部、对比度、饱和度、锐化和界面亮度，也能切回原始色彩。"
          ],
          [
            "高清影片与菜单",
            "movies 包提供 1080p、约 59.94 帧的高清 CG，按影片比例显示，沿用原声同步。没有对应的高清文件时播放原盘影片。ui 包更新菜单、道具图和界面贴图。audio 包可换成日版标题语音。声音可选立体声或单声道。"
          ],
          [
            "高清场景与角色",
            "独立于高清界面和宽屏背景，安装另留至少 6 GiB。按 F11 临时切换原版与高清贴图。"
          ],
          [
            "音乐鉴赏",
            "在「音乐鉴赏」里收藏曲目，拖动进度条，或按左右键跳转 10 秒。支持列表循环、后台播放，部分曲目有同步歌词。"
          ]
        ]
      },
      {
        "title": "视角与操作",
        "items": [
          [
            "经典与现代",
            "剧情模式按 F10 切换。经典模式下，左摇杆和数字小键盘 8、5、4、6 可按画面方向移动，十字键和 WASD 仍按角色朝向操作。现代模式用 WASD 或左摇杆移动，鼠标或右摇杆转动镜头。按住右键瞄准，左键射击，手柄用 LT/RT 或 L2/R2。瞄准时按 Shift 换肩避开墙角遮挡，MR-7 可开镜变焦。"
          ],
          [
            "快捷武器与探索",
            "现代模式下轻按 1–4 或十字键切换武器，长按编辑槽位，选空槽可卸下武器。按 R 换弹，T 切换手电筒。电脑终端可直接输入字母和数字，用退格键删除、回车提交、Esc 退出。"
          ],
          [
            "手柄与自定义按键",
            "经典和现代模式各自保存键鼠、手柄布局，每个动作最多可绑定三个输入。可调鼠标灵敏度、摇杆死区、扳机阈值以及按住或点按跑步。支持手柄震动与按键图标。PS5 DualSense 在现代模式下按武器改变瞄准和射击的扳机阻力，可与震动分开关闭。需让系统识别到支持该功能的手柄。 越肩镜头在墙角会收拢，窄道举枪时可自动换肩。可指定手柄，分别反转鼠标和摇杆的横纵轴。"
          ],
          [
            "语言与字幕",
            "安装器、启动器与游戏支持 18 种语言，可跟随 Windows 显示语言。游戏语言可单独指定。安装 text 包获取译文和字幕。字幕设为自动时，英文默认不显示，其他语言在有对应台词时显示，也可手动开关。"
          ]
        ]
      },
      {
        "title": "存档与流程",
        "items": [
          [
            "打字机与进房快照",
            "打字机仍消耗色带。剧情模式可另开现代存档，快照不消耗色带。读档会回到刚进入房间的时刻。即使战斗后才按保存，本房间的战斗和拾取也要重来。"
          ],
          [
            "手动槽与自动槽",
            "右 Alt 加主键盘 1–7 保存，右 Ctrl 加 0–9 读取。用减号和加号换槽，F7 保存、F8 读取当前槽。自动快照依次写入 8、9、0，写满后 0 始终是最新记录。自动槽默认禁止手动覆盖。"
          ],
          [
            "门、楼梯与剧情",
            "开门和楼梯动画可完整播放、手动跳过或自动跳过，默认手动，按空格键跳过。F4 切换过门模式。另可跳过开场或自动跳过剧情。没有直接跳过选项的脚本会快进，到需要操作时交还控制。"
          ],
          [
            "现代存档与历史",
            "角色可操作时按 F2，或暂停后选「游戏管理 → 读取现代存档」。输入房间名、编号或备注搜索，再对照缩略图、游戏时长和本地保存时间。可筛选同一会话或同一版本。想重走某扇门，请先收藏出发房间的记录。"
          ]
        ]
      },
      {
        "title": "挑战与战斗",
        "items": [
          [
            "困难模式",
            "从新游戏选择困难难度。以普通模式为基础，丧尸的初始体力约为原来的 1.7 倍，部分敌人的接触伤害提高约 20%。不同敌人和首领分别调整。中毒、剧情即死与特殊终结条件保留各自规则。"
          ],
          [
            "战斗模式与佣兵模式",
            "战斗模式可选第一人称，或用第三人称经典、现代视角清场挑战，三种玩法分别计时。在 v1.0.53 中选择佣兵模式时只播放提示音，无法进入。"
          ],
          [
            "枪械与随机爆头",
            "对丧尸和丧尸犬，每发命中的子弹都会单独判定。关闭手枪强化后，克莱尔手枪的概率为 5%，改装后为 10%，克里斯的手枪为 7%，强化后为 15%，M-100P 为 8%。手枪强化优先于随机判定，可用 F5 切换总开关，也可按敌人单独设置。部分首领仍需要多次命中。"
          ],
          [
            "命中与断肢表现",
            "爆头后可见头部缺损和颈部断面。酸性弹致死有单独的头部和腿部效果。丧尸断腿后，残肢会留在地面，爬行时可留下拖痕。F6 切换这些视觉效果，不改变伤害。猎杀者致命攻击的斩首表现可单独关闭。"
          ],
          [
            "血量和伤害数字",
            "在「辅助功能」中可常显敌人血量，或只在受伤后显示约 3 秒。血量和伤害数字默认关闭，开启血量会同时开启数字，之后可分别设置。"
          ]
        ]
      },
      {
        "title": "速攻与练习",
        "items": [
          [
            "内置 LiveSplit 速攻计时",
            "基于 livesplit-core，同时查看游戏时间、实际用时、练习计时和自动分段。可选精简或完整面板、独立采集窗口，也能同时显示。隐藏面板不会暂停计时。按章节、首领或房间分段，另有小刀、火箭筒和 S 级等路线。自定义路线读取 personal/route.txt，下一局生效。"
          ],
          [
            "无敌、生命保护与无限弹药",
            "无敌优先于生命保护。生命保护保留受击动作，满血档防止中毒，30 HP 和 1 HP 档仍可中毒和治疗，体力不会因普通伤害低于所选下限。三档都有即死保护。无限弹药可独立开启。"
          ],
          [
            "道具栏编辑",
            "角色可正常操作时，按类别查找武器、弹药、药品或关键物品，替换道具、调整数量，再确认应用。退出设置会放弃未应用的修改。双格道具需要两个空位。添加剧情物品不会自动触发事件或扩大背包。"
          ],
          [
            "房间穿越",
            "按区域、房间、场景版本和原始入口选择目的地，可预览相邻房间。穿越保留角色和当前剧情进度，跨章节可能改变事件触发情况。应用道具修改或穿越后，本局按练习处理，不计成绩与奖励。自动存档仍按原设置运行，建议先另存一份。"
          ]
        ]
      },
      {
        "title": "角色与原盘特典",
        "items": [
          [
            "替换玩家与剧情角色",
            "可分别替换玩家和剧情角色外观。克莱尔、赛车服克莱尔、克里斯、史蒂夫和威斯克可带对应动作及声音，其他玩家模型沿用剧情角色的动作和声音。更换外观保留道具与剧情，部分角色可单独切换外套。"
          ],
          [
            "Wii 版九套外观",
            "导入美版《暗黑历代记》SBDE08 Rev 0 的 RVZ。克莱尔、克里斯和史蒂夫各有两套，另有阿尔弗雷德、礼服阿莱克西亚和第一形态阿莱克西亚。启动器的选择只用于本次启动，长期偏好请在游戏中保存。"
          ],
          [
            "Dreamcast 美版初版",
            "第一盘提供史蒂夫的初版发型和相关头像、威斯克的战斗模式照片与结算图。另装 dc-hd 可使用高清照片。第二盘可还原威斯克与阿莱克西亚的初版对决及进入战斗的衔接。每盘的 CUE 和三轨 BIN 应放在同一目录。缺少相应资源时沿用 PS2 版。"
          ]
        ]
      }
    ],
    "bindings": [
      [
        "自定义操作",
        "经典模式操作",
        "现代模式操作"
      ],
      [
        "瞄准",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "瞄准 + 射击或挥刀",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "换弹",
        "R",
        "R"
      ],
      [
        "互动／调查",
        "J / Space / C",
        "F / Space"
      ],
      [
        "跑步",
        "V",
        "Shift"
      ],
      [
        "瞄准 + 换肩",
        "—",
        "Shift"
      ],
      [
        "瞄准 + 射击模式",
        "B",
        "B"
      ],
      [
        "瞄准 + 开关 MR-7 狙击镜",
        "—",
        "MMB / V"
      ],
      [
        "瞄准 + 切换目标",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "手电筒",
        "—",
        "T"
      ],
      [
        "道具栏",
        "Z / O",
        "Tab / O"
      ],
      [
        "地图",
        "Tab / I",
        "M"
      ],
      [
        "设置／暂停菜单",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "跳过剧情",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "跳过开门或楼梯",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "打开“操作”，先选经典或现代模式，再选键鼠或手柄。每个动作有三个按键栏，可以给同一个动作安排不同的按键。选中一栏，确认后按下新键。想清空这一栏，再录入一次相同的键即可。改好后记得保存。",
    "label": "玩家指南"
  },
  "zh-TW": {
    "heading": "從美版 PS2 到 Windows 原生版",
    "intro": "從固定鏡頭、越肩瞄準到打字機存檔與進房快照，以下依玩法介紹 v1.0.53 的特色。文中的快捷鍵皆為預設值，若已改過按鍵，請以遊戲內的提示為準。部分內容涉及敵人與劇情演出。",
    "sections": [
      {
        "title": "畫面與音效",
        "items": [
          [
            "解析度與畫面比例",
            "視窗大小與場景算圖解析度可分別設定，支援無邊框全螢幕。可選用 480p 到 4K 的預設值，或自行輸入尺寸。除了原本的 4:3，同時安裝 ui 和 textures 包即可使用 16:9。部分固定鏡頭已配合寬螢幕重新取景。素材不足時會改用 4:3。畫面更新率可不限，或設在 30–240 FPS 之間，遊戲邏輯仍每秒更新 30 次。"
          ],
          [
            "光影與霧氣",
            "固定鏡頭會依機位調淡霧氣，越肩視角則採用房間平均值。關閉此功能即可恢復原版霧氣。開啟增強照明後，燈具會照亮周圍環境，四種品質設定可同時計算最多 3、4、6 或 8 個局部光源。角色可選柔和的輪廓陰影或原版陰影。手電筒獨立控制。"
          ],
          [
            "畫質與色調",
            "預設使用 Direct3D 11，支援材質過濾、非等向性過濾、MSAA、FXAA、TAA 與 FSR 1。DLSS、DLAA、XeSS 需搭配相容的硬體、驅動程式與執行階段元件。使用時間性反鋸齒時請關閉 MSAA。可調整曝光、暗部、對比、飽和度、銳利度與介面亮度，也能恢復原始色調。"
          ],
          [
            "高畫質影片與選單",
            "movies 包提供 1080p、約 59.94 FPS 的高畫質 CG，保留影片比例並與原版音軌同步。缺少對應檔案時會播放原版影片。ui 包更新選單、道具圖示和介面貼圖，audio 包可換用日版標題語音。可選立體聲或單聲道。"
          ],
          [
            "高清場景與角色",
            "與高清介面及寬螢幕背景分開安裝，請另留至少 6 GiB。按 F11 暫時切換原版與高清貼圖。"
          ],
          [
            "音樂鑑賞",
            "在「音樂鑑賞」中收藏曲目、拖曳進度列，或按左右鍵跳轉 10 秒。支援清單循環及背景播放，部分曲目附同步歌詞。"
          ]
        ]
      },
      {
        "title": "視角與操作",
        "items": [
          [
            "經典與現代模式",
            "劇情模式中按 F10 切換。經典模式下，可用左搖桿或數字鍵盤的 8、5、4、6 依畫面方向移動。方向鍵和 WASD 仍以角色面向為準。現代模式用 WASD 或左搖桿移動，滑鼠或右搖桿轉動鏡頭。按住滑鼠右鍵瞄準、左鍵射擊，控制器則用 LT/RT 或 L2/R2。瞄準時可換肩避開牆角遮擋，MR-7 可開啟瞄準鏡調整倍率。"
          ],
          [
            "快速切換武器與探索",
            "現代模式中輕按 1–4 或方向鍵切換武器，長按編輯欄位，選空欄即可卸下武器。按 R 裝填彈藥，T 開關手電筒。在電腦終端機可直接輸入英文字母和數字，按 Backspace 刪除、Enter 送出、Esc 離開。"
          ],
          [
            "控制器與按鍵配置",
            "經典與現代模式可分別儲存鍵鼠和控制器的配置，每個動作最多可設三組按鍵。可調整滑鼠靈敏度、搖桿死區、扳機觸發門檻，並選擇按住或點按奔跑。支援控制器震動與按鍵圖示。系統辨識到 PS5 DualSense 後，現代模式的自適應扳機會依武器改變瞄準和射擊時的阻力，可與震動分開關閉。 越肩鏡頭在牆角會拉近，在狹窄通道瞄準時可自動換肩。可指定控制器，並分別反轉滑鼠與搖桿的水平及垂直軸。"
          ],
          [
            "語言與字幕",
            "安裝程式、啟動器和遊戲支援 18 種語言，可跟隨 Windows 顯示語言。遊戲語言也能獨立設定。安裝 text 包可取得譯文與字幕。自動模式下，英文預設不顯示字幕，其他語言有對應台詞時便會顯示。也可手動開關。"
          ]
        ]
      },
      {
        "title": "存檔與遊戲流程",
        "items": [
          [
            "打字機與進房快照",
            "使用打字機仍需消耗色帶。劇情模式可另開現代存檔，快照不消耗色帶。讀取快照會回到剛進房的那一刻，即使在戰鬥後才儲存，房內的戰鬥與拾取也要重來。"
          ],
          [
            "手動與自動存檔欄位",
            "按右 Alt 加主鍵盤 1–7 儲存，右 Ctrl 加 0–9 讀取。用減號和加號切換欄位，F7 儲存、F8 讀取目前欄位。自動快照依序寫入 8、9、0，寫滿後最新紀錄一律放在 0。預設不允許手動覆寫自動欄位。"
          ],
          [
            "開門、樓梯與劇情",
            "開門及上下樓梯的動畫可完整播放、手動略過或自動略過，預設為手動。按 F4 切換模式。另可略過開場或自動略過劇情。無法直接略過的演出會快轉，到需要操作時交還控制權。"
          ],
          [
            "現代存檔與歷史",
            "可以操控角色時按 F2，或暫停後選「遊戲管理 → 讀取現代存檔」。依房間名稱、編號或備註搜尋，再比對縮圖、遊戲時長和本機儲存時間。可篩選同一工作階段或版本。想再次穿過某扇門，請先收藏出發房間的記錄。"
          ]
        ]
      },
      {
        "title": "挑戰與戰鬥",
        "items": [
          [
            "困難模式",
            "開始新遊戲時可選困難。以普通難度為基準，殭屍的初始體力約為 1.7 倍，部分敵人的接觸傷害提高約 20%。各種敵人和頭目分別調整。中毒、劇情即死與特殊擊倒條件仍依原有規則處理。"
          ],
          [
            "戰鬥模式與傭兵模式",
            "戰鬥模式可用第一人稱、經典第三人稱或現代第三人稱挑戰清場，三種玩法分別計時。在 v1.0.53 選取傭兵模式後只會播放提示音，無法進入。"
          ],
          [
            "槍械與隨機爆頭",
            "對殭屍和殭屍犬，每發命中的子彈都會判定一次。關閉手槍強化後，克蕾兒的手槍有 5% 機率爆頭，改裝後為 10%。克里斯的手槍為 7%，改裝後為 15%，M-100P 為 8%。手槍強化優先於隨機判定，可按 F5 切換總開關，或依敵人種類個別設定。部分頭目仍須多次命中。"
          ],
          [
            "命中與斷肢效果",
            "爆頭後能看見頭部缺損與頸部斷面。硫酸彈致死時有專屬的頭部與腿部效果。殭屍斷腿後，殘肢會留在地上，爬行時可能留下拖痕。按 F6 切換這些視覺效果，傷害不變。獵殺者致命攻擊的斬首演出可單獨關閉。"
          ],
          [
            "敵人血量與傷害數字",
            "在「輔助功能」中可持續顯示敵人血量，或只在受傷後顯示約 3 秒。血量與傷害數字預設關閉，開啟血量會連帶開啟數字，之後可個別設定。"
          ]
        ]
      },
      {
        "title": "速通與練習",
        "items": [
          [
            "內建 LiveSplit 計時器",
            "採用 livesplit-core，可同時查看遊戲時間、實際經過時間、練習計時與自動分段。可選精簡或完整面板、供擷取用的獨立視窗，或兩者一起顯示。隱藏面板後仍會計時。可依章節、頭目或房間分段，另有小刀、火箭筒和 S 級等路線。自訂路線會在下一局讀取 personal/route.txt。"
          ],
          [
            "無敵、生命保護與無限彈藥",
            "無敵優先於生命保護。生命保護會保留受擊動作。滿血保護可防止中毒，30 HP 和 1 HP 兩檔仍會中毒，也能治療，普通傷害不會讓體力低於設定值。三檔都能防止即死。無限彈藥可獨立開啟。"
          ],
          [
            "編輯道具欄",
            "角色可正常操作時，可依分類尋找武器、彈藥、藥品或關鍵物品，替換道具或調整數量，再確認套用。離開設定會捨棄尚未套用的修改。雙格道具需要兩個空位。加入劇情道具不會觸發事件或擴充背包。"
          ],
          [
            "移動至指定房間",
            "依區域、房間、場景版本與原始入口選擇目的地，也能預覽相鄰房間。移動後保留目前角色與劇情進度，跨章節可能影響事件觸發。套用道具修改或傳送後，本局視為練習，不計成績與獎勵。自動存檔設定不變，建議先另存一份。"
          ]
        ]
      },
      {
        "title": "角色與原版光碟特典",
        "items": [
          [
            "替換玩家與劇情角色外觀",
            "玩家和劇情角色可分別換裝。克蕾兒、賽車服克蕾兒、克里斯、史提夫和威斯卡可使用各自的動作與語音，其餘玩家模型沿用劇情角色的動作與語音。換裝會保留道具和劇情進度，部分角色還能單獨穿脫外套。"
          ],
          [
            "Wii 版九種外觀",
            "匯入 Wii 美版《惡靈古堡：黑暗面編年史》SBDE08 Rev 0 的 RVZ 檔。克蕾兒、克里斯和史提夫各有兩套，另有亞弗雷德、禮服版亞蕾克西亞與第一型態亞蕾克西亞。啟動器中的選擇僅在本次啟動生效，若要保留設定，請在遊戲內儲存。"
          ],
          [
            "Dreamcast 美版初版",
            "第一片光碟提供史提夫的初版髮型與頭像、威斯卡的戰鬥模式照片及結算圖。加裝 dc-hd 包即可使用高畫質照片。第二片可還原威斯卡與亞蕾克西亞的初版對決及後續戰鬥銜接。每片的 CUE 和三個 BIN 音軌檔須放在同一資料夾。缺少對應資源時沿用 PS2 版。"
          ]
        ]
      }
    ],
    "bindings": [
      [
        "自定義操作",
        "經典模式操作",
        "現代模式操作"
      ],
      [
        "瞄準",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "瞄準 + 射擊或揮刀",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "換彈",
        "R",
        "R"
      ],
      [
        "互動／調查",
        "J / Space / C",
        "F / Space"
      ],
      [
        "跑步",
        "V",
        "Shift"
      ],
      [
        "瞄準 + 換肩",
        "—",
        "Shift"
      ],
      [
        "瞄準 + 射擊模式",
        "B",
        "B"
      ],
      [
        "瞄準 + 開關 MR-7 狙擊鏡",
        "—",
        "MMB / V"
      ],
      [
        "瞄準 + 切換目標",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "手電筒",
        "—",
        "T"
      ],
      [
        "道具欄",
        "Z / O",
        "Tab / O"
      ],
      [
        "地圖",
        "Tab / I",
        "M"
      ],
      [
        "設定／暫停選單",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "跳過劇情",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "跳過開門或樓梯",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "開啟「操作」，先選經典或現代模式，再選鍵盤與滑鼠或控制器。每個動作有三個按鍵欄，可以給同一個動作安排不同的按鍵。選中一欄，確認後按下新鍵。想清空這一欄，再輸入一次相同的鍵即可。改好後記得儲存。",
    "label": "玩家指南"
  },
  "en": {
    "heading": "What changes from the US PS2 release?",
    "intro": "Watch the camera cut as you cross the prison yard, or look around the corner yourself. This guide covers both ways to play v1.0.53. It uses the default controls and mentions some enemies and story scenes.",
    "sections": [
      {
        "title": "Picture and sound",
        "items": [
          [
            "Resolution and framing",
            "Set the window and rendering resolutions independently, or use borderless fullscreen. Pick a preset from 480p to 4K or enter a custom size. Keep 4:3 or install both ui and textures for 16:9. Some fixed shots have been reframed for widescreen. Without the required artwork the game uses 4:3. Cap rendering at 30–240 FPS or leave it uncapped. Game logic still runs at 30 Hz."
          ],
          [
            "Lighting, fog and shadows",
            "Fog reduction is tuned per shot for fixed cameras and averaged across the room in shoulder view. Turn it off for the PS2 fog density. Enhanced lighting lets nearby fixtures illuminate the scene, with a choice of 3, 4, 6 or 8 local lights at once. Use soft shadows that follow the character’s silhouette or keep the original shadows. The flashlight works independently."
          ],
          [
            "Image quality",
            "Direct3D 11 is the default. Choose texture filtering, anisotropic filtering, MSAA, FXAA, TAA or FSR 1 as appropriate. DLSS, DLAA and XeSS require compatible hardware, drivers and runtimes. Disable MSAA before selecting temporal anti-aliasing. Adjust exposure, shadow detail, contrast, saturation, sharpness and UI brightness, or restore the original colors."
          ],
          [
            "Cutscenes, menus and audio",
            "The movies pack plays 1080p cinematics at about 59.94 FPS, preserving their aspect ratio and syncing to the original audio. The disc version plays when an HD clip is missing. The ui pack replaces menu and item art. The audio pack adds the Japanese title call. Choose stereo or mono output."
          ],
          [
            "HD environments and characters",
            "Separate from the HD interface and widescreen backgrounds. Allow at least 6 GiB extra and press F11 to switch temporarily between original and HD textures."
          ],
          [
            "Music player",
            "Save favorites in the music player, drag the seek bar or press left or right to jump 10 seconds. Loop the playlist or listen in the background, with synced lyrics on select tracks."
          ]
        ]
      },
      {
        "title": "Cameras and controls",
        "items": [
          [
            "Classic or Modern",
            "Press F10 during the story to switch. In Classic mode, the left stick and numpad 8, 5, 4 and 6 move you relative to the screen. The D-pad and WASD keep the original tank controls. In Modern, move with WASD or the left stick and look with the mouse or right stick. Hold right-click to aim and left-click to fire, or use LT/RT or L2/R2. Press Shift while aiming to switch shoulders to see past a corner. The MR-7 has a zoomable scope."
          ],
          [
            "Weapons and exploration",
            "In Modern, tap 1–4 or a D-pad direction to equip a weapon. Hold to edit a slot or select an empty slot to put your weapon away. Press R to reload and T for the flashlight. Type letters and numbers directly at computer terminals. Backspace deletes, Enter submits and Esc exits."
          ],
          [
            "Custom bindings and DualSense",
            "Classic and Modern each have separate keyboard and mouse and gamepad layouts. Bind up to three inputs to an action. Adjust sensitivity, stick dead zones and trigger thresholds, and choose hold or toggle for running. Button prompts and rumble are supported. When Windows recognizes a compatible PS5 DualSense, aim and fire resistance varies by weapon in Modern. Adaptive triggers and vibration have separate switches. The over-the-shoulder camera pulls in near walls and can switch shoulders when aiming in tight spaces. Choose a controller and invert each mouse or stick axis independently."
          ],
          [
            "Languages and subtitles",
            "The installer, launcher and game support 18 languages and can follow the Windows display language. Choose the game language independently. Install the text pack for translations and subtitles. Auto hides subtitles in English and shows available lines in other languages. You can also force them on or off."
          ]
        ]
      },
      {
        "title": "Saves and pacing",
        "items": [
          [
            "Typewriters and room snapshots",
            "Typewriters still use ink ribbons. Modern saves are optional in Story and use no ribbons. A snapshot restores the moment you entered the room. Save after a fight and you’ll still have to repeat that fight and collect any items again when you load."
          ],
          [
            "Manual saves and autosaves",
            "Use right Alt with 1–7 on the number row to save and right Ctrl with 0–9 to load. Cycle slots with minus and plus. F7 saves and F8 loads the selected slot. Autosaves fill 8, 9 and 0 in order. Once full, slot 0 always holds the newest entry. Manual overwrites of those slots are blocked by default."
          ],
          [
            "Doors, stairs and cutscenes",
            "Press F4 to cycle between playing transitions in full, skipping on request (the default) and skipping automatically. Press Space for a manual skip. You can also skip the intro or enable automatic scene skipping. Scripts without a skip point fast-forward until they need your input."
          ],
          [
            "Modern saves and history",
            "Press F2 while you control your character, or pause and choose Session → Load modern save. Search by room name, number or note. Compare thumbnails, play time and local timestamps, or filter by session or build. To retry a doorway transition, mark the room you left as a favorite."
          ]
        ]
      },
      {
        "title": "Combat and challenges",
        "items": [
          [
            "Hard difficulty",
            "Choose Hard when starting a new story. It builds on Normal, with roughly 1.7 times the starting HP for zombies and about 20% more contact damage from certain enemies. Tuning varies by enemy and boss. Poison, scripted deaths and special finishing conditions retain their own rules."
          ],
          [
            "Battle Game and The Mercenaries",
            "Race to clear rooms in first person, classic third person or modern third person in Battle Game. Each view has its own times. Selecting The Mercenaries in v1.0.53 plays an alert sound and leaves you at the menu."
          ],
          [
            "Random critical hits",
            "Each bullet that hits a zombie or Cerberus gets a separate roll. With the handgun boost off, Claire’s handgun has a 5% chance, rising to 10% when customized. Chris’s goes from 7% to 15%. The M-100P has an 8% chance. The handgun boost takes priority. F5 toggles the global boost, with individual enemy overrides available. Some bosses still require several hits."
          ],
          [
            "Headshots and limb damage",
            "Headshots can leave a visible neck wound. Fatal acid rounds have distinct head and leg effects. Severed zombie legs can remain on the floor, and crawling zombies can leave drag marks. F6 toggles the visuals without changing damage. The Hunter’s fatal decapitation effect has its own switch."
          ],
          [
            "Enemy health and damage",
            "Under Accessibility, show enemy health all the time or for about three seconds after a hit. Both health and damage numbers are off by default. Enabling health turns on both, then you can adjust them separately."
          ]
        ]
      },
      {
        "title": "Speedrunning and practice",
        "items": [
          [
            "Built-in LiveSplit timer",
            "Powered by livesplit-core, the timer tracks game time, real time, practice time and automatic splits. Choose a compact or full overlay, a separate capture window or both. Timing continues when hidden. Split by chapter, boss or room, or choose routes such as Knife, Rocket Launcher and S Rank. Custom routes use personal/route.txt and take effect on the next run."
          ],
          [
            "Invincibility, HP protection and infinite ammo",
            "Invincibility takes priority. HP protection keeps hit reactions. Full HP blocks poison, while the 30 HP and 1 HP floors still allow poisoning and healing. All three protect against instant death. Infinite ammo is a separate option."
          ],
          [
            "Inventory editor",
            "While you have control, browse weapons, ammo, healing supplies and key items. Replace an item, adjust its quantity and confirm Apply. Leaving the settings screen discards unapplied edits. Large items take two spaces. Adding a key item does not trigger its event or expand your inventory."
          ],
          [
            "Room travel",
            "Choose an area, room, variant and original entrance. Preview adjacent rooms before jumping. You keep your character and story progress, so crossing chapters can affect which events fire. Applying inventory edits or traveling marks the run as practice, with no records or rewards. Autosaves remain active if enabled. Make a separate save first."
          ]
        ]
      },
      {
        "title": "Characters and disc extras",
        "items": [
          [
            "Player and story appearances",
            "Change the player and story characters separately. Claire, racing Claire, Chris, Steve and Wesker can use their own animations and voices. Other player models keep the story character’s movements and voice. Your items and story progress carry over. Some characters also have a jacket toggle."
          ],
          [
            "Nine Wii appearances",
            "Import the US Wii release of The Darkside Chronicles as an RVZ (SBDE08 Rev 0). Claire, Chris and Steve each get two outfits. Alfred, Alexia in her dress and Alexia’s first form complete the set. Launcher selections apply to one session. Save preferences in the game to keep them."
          ],
          [
            "Original US Dreamcast release",
            "Disc 1 adds Steve’s original hairstyle and portraits, plus Wesker’s Battle Game photos and results artwork. Add dc-hd for higher-resolution photos. Disc 2 restores the original Wesker and Alexia confrontation and its transition into battle. Keep each CUE alongside all three matching BIN tracks. Without those resources the PS2 presentation remains in place."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Make the controls yours",
        "Classic controls",
        "Modern controls"
      ],
      [
        "Aim",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Aim + Fire / knife",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Reload",
        "R",
        "R"
      ],
      [
        "Interact",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Run",
        "V",
        "Shift"
      ],
      [
        "Aim + Swap shoulder",
        "—",
        "Shift"
      ],
      [
        "Aim + Fire mode",
        "B",
        "B"
      ],
      [
        "Aim + MR-7 scope",
        "—",
        "MMB / V"
      ],
      [
        "Aim + Next target",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Flashlight",
        "—",
        "T"
      ],
      [
        "Inventory",
        "Z / O",
        "Tab / O"
      ],
      [
        "Map",
        "Tab / I",
        "M"
      ],
      [
        "Options / Pause",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Skip scene",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Skip door / stairs",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Choose a style and a device in Controls. Select an action and one of its three slots. Confirm and press the new button. Repeat the same input to clear that slot. Save to apply.",
    "label": "Player guide"
  },
  "ja": {
    "heading": "北米 PS2 版から変わったところ",
    "intro": "固定カメラで当時の感覚を味わうか、肩越しに死角を確かめながら進むか。ここでは v1.0.53 の遊び方を初期キー設定に沿って紹介します。敵や物語の演出に関する記述があります。",
    "sections": [
      {
        "title": "映像と音声",
        "items": [
          [
            "解像度と画面比率",
            "ウィンドウの大きさと内部描画解像度を別々に指定できます。ボーダーレス全画面にも対応。480p から 4K までのプリセットのほか、数値を直接入力できます。4:3 に加え、ui と textures の両パックを導入すると 16:9 を選べます。一部の固定カメラはワイド用に構図を調整しました。素材が足りない場合は 4:3 で表示します。描画は 30～240 FPS または上限なし、ゲームの進行処理は毎秒 30 回です。"
          ],
          [
            "光源・霧・キャラクターの影",
            "霧の軽減量は固定カメラではカットごとに、肩越し視点では部屋の平均値で決まります。オフにすると原作の濃さに戻ります。照明を強化すると周囲の照明器具が近くを照らします。同時に計算する光源数は 3、4、6、8 灯の 4 段階。影はキャラクターの輪郭に沿った柔らかい影と原作の影から選べます。ライトは別に操作できます。"
          ],
          [
            "画質調整",
            "標準は Direct3D 11 です。テクスチャや異方性フィルタリング、MSAA、FXAA、TAA、FSR 1 に対応します。DLSS、DLAA、XeSS には対応機器、ドライバー、ランタイムが必要です。時間方向のアンチエイリアスを使うときは MSAA をオフにします。露出、暗部、コントラスト、彩度、鮮明さ、UI の明るさを調整でき、原作の色にも戻せます。"
          ],
          [
            "ムービーとメニュー",
            "movies パックでは 1080p、約 59.94 FPS のムービーを縦横比を保ったまま原音に同期して再生します。該当する高画質版がなければディスクの映像を使います。ui はメニューやアイテムの画像、audio は日本版のタイトルコールを追加します。音声出力はステレオとモノラルから選べます。"
          ],
          [
            "HD背景・キャラクター",
            "HD画面表示やワイド画面用背景とは別のパックです。追加で6 GiB以上の空き容量を確保してください。F11でオリジナルとHDテクスチャを一時的に切り替えられます。"
          ],
          [
            "サウンドプレイヤー",
            "音楽鑑賞では曲をお気に入りに登録し、バーのドラッグや左右キーでの10秒送り・戻しができます。リストのリピート再生やバックグラウンド再生に対応し、一部の曲では歌詞も同期します。"
          ]
        ]
      },
      {
        "title": "視点と操作",
        "items": [
          [
            "クラシックとモダン",
            "本編では F10 で切り替えます。クラシック操作では、左スティックとテンキーの 8・5・4・6 で画面の上下左右に移動できます。方向キーと WASD は従来のラジコン操作です。モダンでは WASD または左スティックで移動し、マウスか右スティックで周囲を見渡します。右ボタンを押しながら狙い、左クリックで発砲。パッドは LT/RT または L2/R2 です。構えたまま Shift で左右の肩を切り替えると、物陰から狙いやすくなります。MR-7 はスコープの倍率を変えられます。"
          ],
          [
            "武器の切り替えと探索",
            "モダンでは 1～4 または方向キーの短押しで武器を装備し、長押しで登録を変更します。空き枠を選ぶと装備を外せます。R でリロード、T でライトを切り替えます。端末には英数字を直接入力でき、Backspace で削除、Enter で決定、Esc で終了します。"
          ],
          [
            "ボタン配置と DualSense",
            "クラシックとモダンでキーボード・マウスとパッドの設定を個別に保存できます。各操作に最大 3 つまで割り当てられます。マウス感度、スティックの遊び、トリガーの反応位置、走るときの長押しと切り替えも調整できます。ボタンアイコンと振動に対応。PS5 の DualSense を対応機器として認識すると、モダンでは構えと射撃のトリガーの重さが武器ごとに変わります。振動とは別にオフにできます。 肩越しカメラは壁際で近づき、狭い場所で構えると自動で左右を切り替えます。コントローラーを指定でき、マウスとスティックの各軸を個別に反転できます。"
          ],
          [
            "言語と字幕",
            "インストーラー、ランチャー、ゲームは 18 言語に対応し、Windows の表示言語に合わせられます。ゲームの言語だけを変えることもできます。翻訳と字幕には text パックを導入してください。字幕の自動設定では英語は非表示、ほかの言語は字幕がある台詞で表示されます。常にオンまたはオフにもできます。"
          ]
        ]
      },
      {
        "title": "セーブと場面のスキップ",
        "items": [
          [
            "タイプライターと入室時の記録",
            "タイプライターでは従来どおりインクリボンを使います。本編でモダンセーブを有効にすると、リボンを消費せずに入室時の状態を保存できます。戦闘後に保存しても、ロードすると部屋に入った時点に戻り、その部屋での戦闘やアイテムの入手はやり直しになります。"
          ],
          [
            "手動と自動のスロット",
            "右 Alt とキーボード上段の 1～7 で保存、右 Ctrl と 0～9 でロードします。マイナスとプラスで枠を選び、F7 で保存、F8 でロードできます。自動保存は 8、9、0 の順に埋まり、一巡後は常に 0 が最新です。初期設定では自動保存枠を手動で上書きできません。"
          ],
          [
            "ドア・階段・イベント",
            "ドアと階段の演出は全編再生、手動スキップ、常時スキップを F4 で切り替えます。初期設定は手動で、スペースキーで飛ばせます。起動時の映像やイベントも個別に省略できます。直接飛ばせないイベントは操作が必要なところまで早送りします。"
          ],
          [
            "モダンセーブと履歴",
            "操作中に F2 を押すか、一時停止して「ゲーム管理 → モダンセーブを読む」を選びます。部屋名、番号、メモで検索し、画像、プレイ時間、保存日時を見比べてください。同じセッションやバージョンで絞り込めます。ドアの通過からやり直すには、移動前の部屋をお気に入りに登録します。"
          ]
        ]
      },
      {
        "title": "難易度と戦闘",
        "items": [
          [
            "ハードモード",
            "本編の開始時に選択できます。ノーマルを基に、ゾンビの初期体力は約 1.7 倍、一部の敵の接触ダメージは約 20% 増加します。調整は敵やボスごとに異なります。毒やイベントによる即死、特殊なとどめの条件はそれぞれの処理に従います。"
          ],
          [
            "バトルゲームとマーセナリーズ",
            "バトルゲームでは主観視点、クラシックの三人称視点、モダンの三人称視点で敵の全滅に挑戦できます。タイムは視点別に記録されます。v1.0.53 ではマーセナリーズを選択しても効果音が鳴るだけで、プレイできません。"
          ],
          [
            "銃器と確率によるヘッドショット",
            "ゾンビとケルベロスには命中した弾ごとに判定があります。ハンドガン強化を切った場合、クレアのハンドガンは 5%、改造後は 10%、クリスは 7%、強化後は 15%、M-100P は 8% です。ハンドガン強化が優先されます。F5 で一括設定を切り替え、敵ごとにも指定できます。一部のボスには複数回の命中が必要です。"
          ],
          [
            "被弾時の演出",
            "ヘッドショットでは頭部の欠損と首の断面を表現します。硫酸弾で倒したときは頭部と脚に専用の演出があります。切断された脚が床に残り、ゾンビがはうと引きずった跡が残ることがあります。F6 は演出だけを切り替え、ダメージには影響しません。ハンターの即死攻撃による首切り演出は個別にオフにできます。"
          ],
          [
            "敵の体力とダメージ表示",
            "補助機能では敵の体力を常時、または被弾後約3秒間表示できます。体力とダメージ数値は初期設定ではどちらもオフで、体力をオンにすると数値も表示され、その後は個別に設定できます。"
          ]
        ]
      },
      {
        "title": "タイムアタックと練習",
        "items": [
          [
            "内蔵 LiveSplit タイマー",
            "livesplit-core でゲーム内時間、実時間、練習時間と自動スプリットを計測します。簡易・詳細表示、取り込み用の別ウィンドウ、両方の同時表示に対応。非表示でも計測は続きます。章、ボス、部屋ごとの区間に加え、ナイフ、ロケットランチャー、S ランクなどのルートを選べます。カスタムルートは personal/route.txt から読み込み、次のプレイから有効になります。"
          ],
          [
            "無敵・体力保護・弾数無限",
            "無敵が体力保護より優先されます。体力保護では被弾時の動作が残ります。全快設定は毒も防ぎます。下限を 30 HP または 1 HP にすると、毒や回復は有効なまま、通常のダメージで下限を下回らなくなります。いずれも即死を防ぎます。弾数無限は別に設定できます。"
          ],
          [
            "所持品の編集",
            "キャラクターを操作できるときに武器、弾薬、回復アイテム、キーアイテムを分類から選び、入れ替えや個数変更を行って適用します。適用せずに設定を閉じると変更は破棄されます。大型のアイテムには空きが 2 枠必要です。キーアイテムを追加してもイベントの進行や所持枠の拡張は起こりません。"
          ],
          [
            "部屋移動",
            "エリア、部屋、場面の違いと元の入口を指定します。隣の部屋もプレビューできます。操作キャラクターと物語の進行状況は維持されるため、章をまたぐとイベントの発生状況が変わることがあります。所持品の編集を適用するか部屋移動を使うと、その回は練習扱いとなり、記録や報酬は得られません。自動保存の設定はそのままなので、先に別枠へ保存しておきましょう。"
          ]
        ]
      },
      {
        "title": "キャラクターと他機種版の特典",
        "items": [
          [
            "操作キャラクターと登場人物",
            "操作キャラクターとイベント中の登場人物の外見を別々に変えられます。クレア、レーシングスーツのクレア、クリス、スティーブ、ウェスカーは固有の動作と音声を使用できます。それ以外のモデルでは本編のキャラクターの動作と音声を引き継ぎます。所持品と物語の進行は維持されます。一部のキャラクターは上着の有無も選べます。"
          ],
          [
            "Wii 版の外見 9 種類",
            "北米 Wii 版『バイオハザード／ダークサイド・クロニクルズ』の RVZ（SBDE08 Rev 0）を取り込みます。クレア、クリス、スティーブが各 2 種、アルフレッド、ドレス姿のアレクシア、アレクシア第一形態が各 1 種です。ランチャーでの指定はその回のみ有効です。次回も使う場合はゲーム内で設定を保存します。"
          ],
          [
            "北米ドリームキャスト初版",
            "ディスク 1 で初版のスティーブの髪型と顔写真、ウェスカーのバトルゲーム用写真とリザルト画像を使えます。dc-hd を追加すると写真が高精細になります。ディスク 2 ではウェスカーとアレクシアの対決から戦闘に入るまでの初版の演出を選べます。各 CUE と対応する 3 本の BIN を同じフォルダーに置いてください。該当する素材がなければ PS2 版の演出になります。"
          ]
        ]
      }
    ],
    "bindings": [
      [
        "ボタン割り当て",
        "クラシック操作",
        "モダン操作"
      ],
      [
        "構える",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "構え + 攻撃",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "リロード",
        "R",
        "R"
      ],
      [
        "調べる",
        "J / Space / C",
        "F / Space"
      ],
      [
        "走る",
        "V",
        "Shift"
      ],
      [
        "構え + 肩切替",
        "—",
        "Shift"
      ],
      [
        "構え + 単発／連射",
        "B",
        "B"
      ],
      [
        "構え + MR-7 スコープ",
        "—",
        "MMB / V"
      ],
      [
        "構え + 標的切替",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "ライト",
        "—",
        "T"
      ],
      [
        "アイテム",
        "Z / O",
        "Tab / O"
      ],
      [
        "マップ",
        "Tab / I",
        "M"
      ],
      [
        "設定／ポーズ",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "スキップ",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "ドア・階段をスキップ",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "操作設定で操作タイプと機器を選び、変更する項目の三つの枠から一つを選びます。決定後に新しいボタンを押します。同じ入力を繰り返すと解除できます。保存すると反映されます。",
    "label": "プレイガイド"
  },
  "ko": {
    "heading": "북미 PS2판에서 Windows 네이티브 버전으로",
    "intro": "고정 카메라와 어깨너머 조준, 타자기 저장과 방 진입 시점 저장 등 v1.0.53의 차이를 플레이 방식에 따라 소개합니다. 단축키는 기본값입니다. 키를 바꿨다면 게임 내 표시를 따르세요. 일부 적과 스토리 연출에 관한 내용이 포함되어 있습니다.",
    "sections": [
      {
        "title": "화면과 사운드",
        "items": [
          [
            "해상도와 화면 비율",
            "창 크기와 렌더링 해상도는 따로 설정할 수 있으며 테두리 없는 전체 화면도 지원합니다. 480p부터 4K까지 프리셋을 선택하거나 직접 입력하세요. 4:3을 유지하거나 ui와 textures 팩을 모두 설치해 16:9로 즐길 수 있습니다. 일부 고정 카메라의 구도는 와이드스크린에 맞게 조정했습니다. 필요한 리소스가 없으면 4:3으로 돌아갑니다. 표시 프레임은 무제한 또는 30–240 FPS로 설정할 수 있으며 게임 로직은 초당 30회 처리됩니다."
          ],
          [
            "조명, 안개, 캐릭터 그림자",
            "안개 완화 기능은 고정 시점에서 카메라별로, 어깨너머 시점에서는 방 평균값으로 안개 농도를 낮춥니다. 끄면 원작의 농도로 돌아갑니다. 강화된 조명은 주변을 밝히며 품질에 따라 광원을 최대 3개, 4개, 6개 또는 8개까지 동시에 처리합니다. 부드러운 실루엣 그림자와 원작 그림자 중에서 선택하세요. 손전등은 별도로 켜고 끕니다."
          ],
          [
            "화질과 색 보정",
            "기본은 Direct3D 11입니다. 텍스처 필터링, 이방성 필터링, MSAA, FXAA, TAA, FSR 1을 지원합니다. DLSS, DLAA, XeSS에는 호환 하드웨어와 드라이버, 런타임이 필요합니다. 시간축 안티앨리어싱을 쓸 때는 MSAA를 끄세요. 노출, 암부, 대비, 채도, 선명도, UI 밝기를 조절하거나 원래 색감으로 되돌릴 수 있습니다."
          ],
          [
            "HD 영상과 메뉴",
            "movies 팩은 1080p, 약 59.94 FPS의 CG 영상을 원래 비율로 재생하고 원본 오디오에 맞춰 동기화합니다. 해당 HD 파일이 없으면 디스크 영상을 재생합니다. ui 팩은 메뉴와 아이템 그림, UI 텍스처를 교체하며 audio 팩은 일본판 타이틀 음성을 제공합니다. 스테레오와 모노를 선택할 수 있습니다."
          ],
          [
            "HD 배경 및 캐릭터",
            "HD 인터페이스 및 와이드 화면 배경과 별개입니다. 최소 6 GiB의 여유 공간을 추가로 확보하고 F11로 원본과 HD 텍스처를 일시적으로 전환하세요."
          ],
          [
            "음악 감상",
            "음악 감상에서 곡을 즐겨찾기에 추가하고 진행 막대를 끌거나 좌우 키로 10초씩 이동하세요. 목록 반복과 백그라운드 재생을 지원하며 일부 곡은 가사가 동기화됩니다."
          ]
        ]
      },
      {
        "title": "시점과 조작",
        "items": [
          [
            "클래식과 모던",
            "스토리 모드에서 F10으로 전환합니다. 클래식 모드에서 왼쪽 스틱과 숫자 키패드의 8, 5, 4, 6으로 화면 기준 이동이 가능합니다. 방향키와 WASD는 기존처럼 캐릭터가 바라보는 방향을 기준으로 합니다. 모던은 WASD나 왼쪽 스틱으로 이동하고 마우스나 오른쪽 스틱으로 시점을 돌립니다. 마우스 오른쪽 버튼을 누른 채 왼쪽 버튼으로 사격하세요. 컨트롤러는 LT/RT 또는 L2/R2를 씁니다. 조준할 때 어깨 방향을 바꿔 벽을 피할 수 있고 MR-7은 스코프 배율도 조절됩니다."
          ],
          [
            "무기 슬롯과 탐색",
            "모던 모드에서 1–4 또는 방향 패드를 짧게 누르면 무기를 바꾸고 길게 누르면 슬롯을 편집합니다. 빈 슬롯을 고르면 무기를 해제합니다. R은 재장전, T는 손전등입니다. 단말기에는 영문과 숫자를 직접 입력하고 Backspace로 삭제, Enter로 확인, Esc로 종료합니다."
          ],
          [
            "컨트롤러와 키 설정",
            "클래식과 모던은 키보드·마우스와 컨트롤러 설정을 각각 저장합니다. 동작마다 최대 세 가지 입력을 지정할 수 있습니다. 마우스 감도, 스틱 데드존, 트리거 입력 기준과 달리기 방식(길게 누르기 또는 전환)을 조정하세요. 진동과 버튼 아이콘을 지원합니다. 시스템에서 PS5 DualSense를 인식하면 모던 모드에서 무기에 따라 조준 및 발사 시 트리거 저항이 달라집니다. 적응형 트리거와 진동은 따로 끌 수 있습니다. 어깨 너머 카메라는 벽 가까이에서 당겨지고 좁은 곳에서 조준할 때 자동으로 어깨를 바꿉니다. 컨트롤러를 지정하고 마우스와 스틱의 각 축을 개별적으로 반전할 수 있습니다."
          ],
          [
            "언어와 자막",
            "설치 프로그램과 런처, 게임은 Windows 표시 언어를 따르며 18개 언어를 지원합니다. 게임 언어는 따로 지정할 수 있습니다. 번역과 자막은 text 팩을 설치하세요. 자동 설정에서는 영어 자막은 꺼지고 다른 언어는 해당 자막이 있을 때 표시됩니다. 직접 켜거나 끌 수도 있습니다."
          ]
        ]
      },
      {
        "title": "저장과 진행",
        "items": [
          [
            "타자기와 방 진입 스냅샷",
            "타자기에는 여전히 잉크 리본이 필요합니다. 스토리 모드에서 모던 저장을 켜면 리본 없이 스냅샷을 저장할 수 있습니다. 전투를 마친 후 저장해도 불러오면 방에 처음 들어선 순간으로 돌아갑니다. 방 안의 적과 다시 싸우고 아이템도 다시 주워야 합니다."
          ],
          [
            "수동 및 자동 저장 슬롯",
            "오른쪽 Alt와 키보드 상단 숫자 1–7로 저장하고 오른쪽 Ctrl과 0–9로 불러옵니다. 빼기와 더하기 키로 슬롯을 바꾸고 F7로 현재 슬롯에 저장, F8로 불러옵니다. 자동 저장은 8, 9, 0 순으로 채우며 모두 찬 뒤에는 0번이 항상 최신입니다. 기본 설정에서는 자동 슬롯을 수동으로 덮어쓸 수 없습니다."
          ],
          [
            "문, 계단, 이벤트",
            "문을 열거나 계단을 오르내리는 연출은 모두 재생, 수동 건너뛰기(기본), 자동 건너뛰기 중에서 F4로 전환합니다. 오프닝과 스토리 영상도 따로 건너뛸 수 있습니다. 바로 넘길 수 없는 이벤트는 빠르게 재생하다가 조작이 필요한 순간 멈춥니다."
          ],
          [
            "모던 저장과 저장 기록",
            "캐릭터를 조작할 수 있을 때 F2를 누르거나 일시 정지 후 게임 관리 → 모던 저장 불러오기를 선택하세요. 방 이름, 번호나 메모로 검색하고 미리 보기, 플레이 시간과 저장 시각을 비교하세요. 같은 세션이나 버전으로 좁힐 수도 있습니다. 문을 다시 통과하려면 출발한 방의 기록을 즐겨찾기에 추가하세요."
          ]
        ]
      },
      {
        "title": "도전과 전투",
        "items": [
          [
            "하드 모드",
            "새 게임에서 하드 난이도를 고르세요. 노멀에 비해 좀비의 초기 체력은 약 1.7배, 일부 적의 접촉 피해는 약 20% 증가합니다. 적과 보스에 따라 수치가 다릅니다. 중독, 이벤트에 따른 즉사, 특수 마무리 조건은 원래 규칙을 유지합니다."
          ],
          [
            "배틀 모드와 머서너리즈",
            "배틀 모드에서는 1인칭, 클래식 3인칭, 모던 3인칭으로 적을 모두 처치하는 시간에 도전합니다. 세 방식은 따로 기록됩니다. v1.0.53에서 머서너리즈를 선택하면 알림음만 울리고 시작되지 않습니다."
          ],
          [
            "총기와 확률 헤드샷",
            "좀비와 좀비견에 명중한 탄환마다 판정합니다. 권총 강화 옵션을 끄면 클레어의 권총은 5%, 개조 후 10%, 크리스의 권총은 7%, 개조 후 15%, M-100P는 8%입니다. 권총 강화가 확률 판정보다 우선합니다. F5로 전체 옵션을 바꾸거나 적별로 설정할 수 있습니다. 일부 보스는 여러 번 맞혀야 합니다."
          ],
          [
            "피격과 신체 절단 효과",
            "헤드샷은 머리 손상과 목의 절단면을 표현합니다. 유산탄으로 처치하면 머리와 다리에 전용 효과가 나타납니다. 좀비의 잘린 다리는 바닥에 남고 기어갈 때 흔적이 생길 수 있습니다. F6은 시각 효과만 전환하며 피해량은 같습니다. 헌터의 치명타로 목이 잘리는 연출은 따로 끌 수 있습니다."
          ],
          [
            "적 체력과 피해량",
            "접근성 설정에서 적 체력을 항상 표시하거나 피격 후 약 3초만 표시할 수 있습니다. 체력과 피해 수치는 기본적으로 꺼져 있으며 체력을 켜면 피해 수치도 켜지고 이후에는 따로 설정할 수 있습니다."
          ]
        ]
      },
      {
        "title": "스피드런과 연습",
        "items": [
          [
            "내장 LiveSplit 타이머",
            "livesplit-core 기반으로 게임 시간, 실제 경과 시간, 연습 시간과 자동 구간 기록을 표시합니다. 간략 또는 상세 패널과 캡처용 별도 창을 함께 쓰거나 하나만 표시할 수 있습니다. 화면을 숨겨도 시간은 흐릅니다. 챕터·보스·방별로 나누거나 나이프, 로켓 런처, S 랭크 등의 경로를 선택하세요. 사용자 경로는 다음 도전부터 personal/route.txt에서 불러옵니다."
          ],
          [
            "무적, 체력 보호, 무한 탄약",
            "무적이 체력 보호보다 우선합니다. 체력 보호는 피격 동작을 유지합니다. 최대 체력 단계는 중독을 막고, 30 HP와 1 HP 단계는 중독과 회복이 가능하며 일반 피해로는 설정값 아래로 떨어지지 않습니다. 세 단계 모두 즉사를 막습니다. 무한 탄약은 따로 켤 수 있습니다."
          ],
          [
            "인벤토리 편집",
            "캐릭터를 조작할 수 있을 때 분류별로 무기, 탄약, 회복약, 주요 아이템을 찾아 교체하거나 수량을 바꾼 후 적용하세요. 설정에서 나가면 적용하지 않은 변경 사항은 사라집니다. 두 칸짜리 아이템은 빈칸 두 개가 필요합니다. 주요 아이템을 추가해도 이벤트가 실행되거나 가방이 확장되지는 않습니다."
          ],
          [
            "방 이동",
            "지역, 방, 장면 버전과 원래 입구를 선택하고 인접한 방을 미리 볼 수 있습니다. 캐릭터와 스토리 진행 상황은 그대로지만 챕터를 넘으면 이벤트 발생 조건이 달라질 수 있습니다. 아이템 변경을 적용하거나 방을 이동하면 해당 회차는 연습으로 처리되어 기록과 보상이 없습니다. 자동 저장은 계속되므로 먼저 따로 저장하세요."
          ]
        ]
      },
      {
        "title": "캐릭터와 다른 기종의 추가 요소",
        "items": [
          [
            "플레이어와 스토리 캐릭터 교체",
            "플레이어와 스토리 캐릭터의 외형을 따로 바꿀 수 있습니다. 클레어, 레이싱 복장의 클레어, 크리스, 스티브, 웨스커는 각자의 동작과 음성을 쓸 수 있습니다. 다른 플레이어 모델은 스토리 캐릭터의 동작과 음성을 유지합니다. 아이템과 진행 상황은 그대로이며 일부 캐릭터는 재킷을 따로 벗거나 입을 수 있습니다."
          ],
          [
            "Wii판 외형 9종",
            "미국판 Wii용 《바이오하자드 다크사이드 크로니클즈》 SBDE08 Rev 0의 RVZ 파일을 가져오세요. 클레어, 크리스, 스티브는 각 2종이며 알프레드, 드레스 차림의 알렉시아와 알렉시아 제1형태도 있습니다. 런처의 선택은 한 번만 적용됩니다. 계속 쓰려면 게임 안에서 저장하세요."
          ],
          [
            "드림캐스트 미국판 초판",
            "디스크 1에는 스티브의 초기 헤어스타일과 초상화, 웨스커의 배틀 모드 사진과 결과 화면 그림이 있습니다. dc-hd 팩을 더하면 HD 사진을 이용할 수 있습니다. 디스크 2는 웨스커와 알렉시아의 초기 대결 연출과 전투로 이어지는 장면을 복원합니다. 각 디스크의 CUE와 BIN 트랙 세 개를 같은 폴더에 두세요. 필요한 파일이 없으면 PS2판을 사용합니다."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "조작 설정",
        "클래식 조작",
        "모던 조작"
      ],
      [
        "조준",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "조준 + 공격",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "재장전",
        "R",
        "R"
      ],
      [
        "조사",
        "J / Space / C",
        "F / Space"
      ],
      [
        "달리기",
        "V",
        "Shift"
      ],
      [
        "조준 + 어깨 전환",
        "—",
        "Shift"
      ],
      [
        "조준 + 사격 모드",
        "B",
        "B"
      ],
      [
        "조준 + 조준경",
        "—",
        "MMB / V"
      ],
      [
        "조준 + 표적 변경",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "손전등",
        "—",
        "T"
      ],
      [
        "소지품",
        "Z / O",
        "Tab / O"
      ],
      [
        "지도",
        "Tab / I",
        "M"
      ],
      [
        "설정 / 일시 정지",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "장면 건너뛰기",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "문 장면 건너뛰기",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "조작 방식과 장치를 선택하세요. 동작과 세 칸 중 하나를 선택하고 확인한 다음 새 버튼을 누르세요. 같은 입력을 반복하면 해당 칸이 비워집니다. 저장하면 적용됩니다.",
    "label": "플레이 가이드"
  },
  "ar": {
    "heading": "من نسخة PS2 الأمريكية إلى نسخة Windows الأصلية",
    "intro": "يوضّح هذا الدليل ما يقدّمه الإصدار v1.0.53، من الكاميرات الثابتة والتصويب من فوق الكتف إلى الحفظ بالآلة الكاتبة ولقطات دخول الغرف. الاختصارات المذكورة هي الافتراضية. إذا غيّرتها، فاتبع الإرشادات داخل اللعبة. تتناول بعض الفقرات أعداء ومشاهد من القصة.",
    "sections": [
      {
        "title": "الصورة والصوت",
        "items": [
          [
            "الدقة وأبعاد الشاشة",
            "اضبط حجم النافذة ودقة عرض المشهد كلًّا على حدة، أو العب بملء الشاشة بلا حدود. تتراوح الإعدادات الجاهزة من 480p إلى 4K ويمكنك إدخال الأبعاد يدويًا. احتفظ بنسبة 4:3 أو ثبّت حزمتَي ui وtextures معًا لتفعيل 16:9. عُدّل تأطير بعض الكاميرات الثابتة ليلائم الشاشة العريضة. عند نقص الملفات يعود العرض إلى 4:3. اترك معدل الإطارات مفتوحًا أو حدّده بين 30 و240 إطارًا في الثانية. يبقى منطق اللعبة عند 30 تحديثًا في الثانية."
          ],
          [
            "الإضاءة والضباب وظلال الشخصيات",
            "يخفّ الضباب بدرجة خاصة بكل كاميرا ثابتة، ويُستخدم متوسط الغرفة في منظور الكتف. أوقف التخفيف لاستعادة الكثافة الأصلية. تضيء المصابيح محيطها عند تفعيل الإضاءة المحسّنة، وتسمح مستويات الجودة بحساب تأثير 3 أو 4 أو 6 أو 8 مصادر ضوء محلية في آن واحد. اختر ظلالًا ناعمة تتبع هيئة الشخصية أو الظلال الأصلية. للمصباح اليدوي تحكم مستقل."
          ],
          [
            "جودة الرسوم والألوان",
            "تستخدم اللعبة Direct3D 11 افتراضيًا. تدعم ترشيح الخامات، بما فيه الترشيح متباين الخواص، وتقنيات MSAA وFXAA وTAA وFSR 1. تتطلب DLSS وDLAA وXeSS عتادًا وبرامج تشغيل ومكتبات متوافقة. أوقف MSAA عند استخدام تنعيم الحواف الزمني. اضبط التعريض والمناطق الداكنة والتباين والتشبع والحدّة وسطوع الواجهة أو استعد الألوان الأصلية."
          ],
          [
            "المشاهد والقوائم عالية الدقة",
            "تقدّم حزمة movies مشاهد بدقة 1080p ونحو 59.94 إطارًا في الثانية مع الحفاظ على أبعاد الصورة والتزامن مع الصوت الأصلي. عند غياب الملف تُشغّل اللعبة مشهد القرص الأصلي. تحدّث حزمة ui القوائم وصور الأدوات وخامات الواجهة، وتتيح حزمة audio سماع اسم اللعبة بصوت النسخة اليابانية في شاشة العنوان. يتوفر صوت ستيريو أو أحادي."
          ],
          [
            "البيئات والشخصيات عالية الدقة",
            "هذه الحزمة مستقلة عن واجهة HD وخلفيات الشاشة العريضة. وفّر مساحة إضافية لا تقل عن 6 GiB واضغط F11 للتبديل مؤقتًا بين الخامات الأصلية وعالية الدقة."
          ],
          [
            "مشغل الموسيقى",
            "أضف المقاطع إلى المفضلة واسحب شريط التشغيل أو اضغط يمينًا أو يسارًا للتنقل 10 ثوانٍ. يدعم المشغّل تكرار القائمة والتشغيل في الخلفية، وتظهر كلمات متزامنة لبعض الأغاني."
          ]
        ]
      },
      {
        "title": "الكاميرا والتحكم",
        "items": [
          [
            "النمط الكلاسيكي والنمط الحديث",
            "اضغط F10 للتبديل في طور القصة. في النمط الكلاسيكي تتحرك الشخصية وفق اتجاهات الشاشة بالعصا اليسرى أو مفاتيح 8 و5 و4 و6 على لوحة الأرقام. وتظل أزرار الاتجاهات ومفاتيح WASD مرتبطة باتجاه الشخصية. في النمط الحديث تحرّك بمفاتيح WASD أو العصا اليسرى وحرّك الكاميرا بالماوس أو العصا اليمنى. اضغط باستمرار على زر الماوس الأيمن للتصويب وأطلق النار بالأيسر، أو استخدم LT/RT أو L2/R2. بدّل الكتف عند التصويب إذا حجبت الزاوية الرؤية. يمكنك ضبط تكبير منظار MR-7."
          ],
          [
            "تبديل الأسلحة والاستكشاف",
            "في النمط الحديث، اضغط سريعًا على أحد المفاتيح 1–4 أو أحد أزرار الاتجاهات لتبديل السلاح، أو اضغط مطولًا لتعديل الخانة. اختر خانة فارغة لإلغاء تجهيز السلاح. اضغط R لإعادة التلقيم وT لتشغيل المصباح أو إطفائه. أدخل الحروف والأرقام مباشرة في أجهزة الحاسوب واستخدم Backspace للحذف وEnter للتأكيد وEsc للخروج."
          ],
          [
            "وحدة التحكم وتخصيص الأزرار",
            "يحفظ كل نمط إعدادات منفصلة للوحة المفاتيح والماوس ووحدة التحكم، ويمكن ربط كل حركة بثلاثة أزرار. اضبط حساسية الماوس والمنطقة الميتة للعصا وعتبة الزناد، واختر الركض بضغطة أو بالضغط المستمر. تتوفر رموز الأزرار والاهتزاز. إذا تعرّف النظام على وحدة PS5 DualSense، تتغيّر مقاومة الزناد في النمط الحديث بحسب السلاح عند التصويب والإطلاق. يمكنك إيقاف الزناد التكيفي بمعزل عن الاهتزاز. تقترب الكاميرا من الشخصية قرب الجدران وتبدّل الكتف تلقائيًا عند التصويب في الممرات الضيقة. يمكنك اختيار وحدة التحكم وعكس كل محور للفأرة وعصي التحكم على حدة."
          ],
          [
            "اللغة وترجمة الحوارات",
            "يدعم برنامج التثبيت والمشغّل واللعبة 18 لغة ويمكنها اتباع لغة عرض Windows. تستطيع اختيار لغة اللعبة بشكل مستقل. ثبّت حزمة text للنصوص المترجمة وترجمة الحوارات. يخفي الوضع التلقائي الترجمة الإنجليزية ويعرض الترجمات المتاحة للغات الأخرى. ويمكنك إظهارها أو إخفاؤها يدويًا."
          ]
        ]
      },
      {
        "title": "الحفظ والتقدم",
        "items": [
          [
            "الآلة الكاتبة ولقطات دخول الغرف",
            "لا تزال الآلة الكاتبة تستهلك شريط حبر. فعّل الحفظ الحديث في طور القصة لحفظ لقطات بلا أشرطة. تُعيدك اللقطة إلى لحظة دخول الغرفة، حتى لو حفظتها بعد القتال. عليك خوض المعارك وجمع الأدوات داخل الغرفة من جديد."
          ],
          [
            "خانات الحفظ اليدوي والتلقائي",
            "استخدم مفتاح Alt الأيمن مع الأرقام 1–7 من الصف العلوي للحفظ، وCtrl الأيمن مع 0–9 للتحميل. غيّر الخانة بمفتاحَي الطرح والجمع، ثم استخدم F7 للحفظ وF8 للتحميل. يملأ الحفظ التلقائي الخانات 8 ثم 9 ثم 0. بعد امتلائها تكون أحدث لقطة في الخانة 0 دائمًا. هذه الخانات محمية افتراضيًا من الكتابة اليدوية فوقها."
          ],
          [
            "الأبواب والسلالم والمشاهد",
            "يبدّل F4 بين عرض حركات الأبواب والسلالم كاملة وتخطّيها يدويًا، وهو الخيار الافتراضي، أو تلقائيًا. يمكنك أيضًا تخطّي المقدمة وتفعيل التخطّي التلقائي لمشاهد القصة. تتسارع المشاهد التي لا يمكن تخطّيها مباشرة إلى أن تتطلب اللعبة تدخّلك."
          ],
          [
            "الحفظ الحديث وسجل الحفظ",
            "اضغط F2 أثناء التحكم بالشخصية، أو أوقف اللعب مؤقتًا واختر «تحميل حفظ حديث» من «إدارة الجلسة». ابحث باسم الغرفة أو رقمها أو بملاحظة. قارن الصور ومدة اللعب ووقت الحفظ المحلي، أو اعرض سجلات الجلسة أو الإصدار نفسه. لتكرار المرور من باب، أضف سجل الغرفة التي غادرتها إلى المفضلة."
          ]
        ]
      },
      {
        "title": "التحديات والقتال",
        "items": [
          [
            "المستوى الصعب",
            "اختر المستوى الصعب عند بدء لعبة جديدة. مقارنة بالمستوى العادي، تبلغ صحة الزومبي عند ظهوره نحو 1.7 ضعف قيمتها، ويزيد ضرر الاحتكاك ببعض الأعداء بنحو 20%. تختلف التعديلات من عدو وزعيم إلى آخر. يحتفظ التسمم والموت الفوري المرتبط بالقصة وشروط الضربة القاضية الخاصة بقواعدها الأصلية."
          ],
          [
            "طور المعركة وطور المرتزقة",
            "في طور المعركة، اقضِ على الأعداء من منظور الشخص الأول أو بمنظور الشخص الثالث الكلاسيكي أو الحديث. لكل خيار توقيت مستقل. اختيار طور المرتزقة في v1.0.53 يُصدر صوت تنبيه فقط ولا يبدأ الطور."
          ],
          [
            "الأسلحة واحتمال إصابة الرأس",
            "يُحسب الاحتمال لكل رصاصة تصيب زومبي أو كلب زومبي. عند تعطيل تعزيز المسدسات تبلغ النسبة لمسدس كلير 5% وترتفع إلى 10% بعد التعديل، ولمسدس كريس 7% وترتفع إلى 15%، ولسلاح M-100P تبلغ 8%. للتعزيز الأولوية على الاحتمال العشوائي. اضغط F5 لتبديل الخيار العام أو خصّصه حسب نوع العدو. يظل بعض الزعماء بحاجة إلى عدة إصابات."
          ],
          [
            "تأثيرات الإصابة وبتر الأطراف",
            "قد تُظهر إصابة الرأس تلفًا في الرأس وموضع القطع عند الرقبة. للقضاء على الزومبي بقذيفة حمضية تأثيرات خاصة على الرأس والساقين. تبقى الساق المبتورة على الأرض وقد يترك الزومبي أثرًا عند الزحف. يبدّل F6 هذه المؤثرات البصرية دون تغيير الضرر. يمكنك تعطيل مشهد قطع الرأس عند تلقي ضربة قاتلة من الهانتر بشكل منفصل."
          ],
          [
            "صحة الأعداء والضرر",
            "من خيارات تسهيل الاستخدام، اعرض صحة العدو دائمًا أو لنحو ثلاث ثوانٍ بعد الإصابة. عرض الصحة وأرقام الضرر معطّل افتراضيًا، وعند تفعيل الصحة يظهر الاثنان ثم يمكنك ضبط كل منهما على حدة."
          ]
        ]
      },
      {
        "title": "الإنهاء السريع والتدريب",
        "items": [
          [
            "مؤقّت LiveSplit المدمج",
            "يعرض المؤقّت المبني على livesplit-core وقت اللعبة والوقت الفعلي ووقت التدريب وأزمنة المقاطع تلقائيًا. اختر لوحة موجزة أو كاملة، أو نافذة منفصلة لالتقاط الفيديو، أو اعرضهما معًا. يستمر التوقيت عند إخفاء اللوحة. قسّم المحاولة بحسب الفصول أو الزعماء أو الغرف. تتوفر مسارات للسكين وقاذف الصواريخ والرتبة S. يبدأ العمل بمسارك المخصّص من ملف personal/route.txt في المحاولة التالية."
          ],
          [
            "المناعة وحماية الصحة والذخيرة غير المحدودة",
            "للمناعة الأولوية على حماية الصحة. تحتفظ الحماية بحركة تلقّي الضربة. تمنع الصحة الكاملة التسمم، أما عند اختيار 30 HP أو 1 HP فيمكنك التسمم والعلاج، ولا ينخفض رصيدك بفعل الضرر العادي عن الحد المحدد. تمنع الخيارات الثلاثة الموت الفوري. يمكنك تفعيل الذخيرة غير المحدودة بشكل مستقل."
          ],
          [
            "تعديل الحقيبة",
            "عندما تتحكم بالشخصية بحرية، ابحث ضمن فئات الأسلحة والذخيرة والأدوية وأدوات القصة. استبدل الأدوات أو عدّل الكميات ثم أكّد التطبيق. الخروج من الإعدادات يلغي التعديلات غير المطبّقة. تتطلب الأدوات الكبيرة خانتين فارغتين. إضافة أداة مرتبطة بالقصة لا تُطلق الحدث ولا توسّع الحقيبة."
          ],
          [
            "الانتقال بين الغرف",
            "حدّد المنطقة والغرفة ونسخة المشهد والمدخل الأصلي. يمكنك معاينة الغرف المجاورة. تحتفظ بشخصيتك وتقدّمك، لكن الانتقال إلى فصل آخر قد يؤثر في الأحداث. بعد الانتقال أو تطبيق تعديلات الحقيبة تُعدّ المحاولة تدريبية ولا تُحتسب النتائج أو المكافآت. يظل الحفظ التلقائي على إعداداته، لذا احفظ نسخة مستقلة أولًا."
          ]
        ]
      },
      {
        "title": "الشخصيات وإضافات الأقراص الأخرى",
        "items": [
          [
            "تغيير مظهر اللاعب وشخصيات القصة",
            "يمكن تغيير المظهرين بشكل مستقل. تتوفر حركات وأصوات خاصة لكلير وكلير بزي السباق وكريس وستيف وويسكر. تستخدم النماذج الأخرى حركات شخصية القصة وصوتها. تبقى الأدوات وتقدّم القصة كما هما، ويمكن لبعض الشخصيات ارتداء السترة أو خلعها."
          ],
          [
            "تسعة مظاهر من نسخة Wii",
            "استورد ملف RVZ للإصدار الأمريكي من The Darkside Chronicles برمز SBDE08 Rev 0. لكل من كلير وكريس وستيف مظهران، وتتوفّر أيضًا شخصية ألفريد وأليكسيا بالفستان وأليكسيا في هيئتها الأولى. اختيار المشغّل يسري لمرة واحدة. احفظ تفضيلاتك داخل اللعبة لاستعمالها لاحقًا."
          ],
          [
            "الإصدار الأمريكي الأول على Dreamcast",
            "يضيف القرص الأول تسريحة ستيف الأصلية وصوره وصور ويسكر في طور المعركة وشاشة النتائج. أضف حزمة dc-hd للصور عالية الدقة. يعيد القرص الثاني المواجهة الأصلية بين ويسكر وأليكسيا والمشهد المؤدي إلى القتال. ضع ملف CUE والمسارات الثلاثة بصيغة BIN لكل قرص في مجلد واحد. عند غياب الملفات تستخدم اللعبة محتوى PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "تخصيص التحكم",
        "التحكم الكلاسيكي",
        "التحكم الحديث"
      ],
      [
        "تصويب",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "تصويب وهجوم",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "تلقيم",
        "R",
        "R"
      ],
      [
        "فحص",
        "J / Space / C",
        "F / Space"
      ],
      [
        "ركض",
        "V",
        "Shift"
      ],
      [
        "تصويب وتبديل الكتف",
        "—",
        "Shift"
      ],
      [
        "تصويب ونمط إطلاق النار",
        "B",
        "B"
      ],
      [
        "تصويب ومنظار",
        "—",
        "MMB / V"
      ],
      [
        "تغيير الهدف أثناء التصويب",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "مصباح",
        "—",
        "T"
      ],
      [
        "الأدوات",
        "Z / O",
        "Tab / O"
      ],
      [
        "الخريطة",
        "Tab / I",
        "M"
      ],
      [
        "الإعدادات والإيقاف",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "تخطي المشهد",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "تخطي الباب",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "اختر نمطا وجهازا من قائمة التحكم، ثم اختر أمرا وإحدى خاناته الثلاث. أكد الاختيار واضغط الزر الجديد. كرر الإدخال نفسه لإفراغ الخانة. احفظ لتطبيق التغييرات.",
    "label": "دليل اللاعب"
  },
  "cs": {
    "heading": "Od americké verze pro PS2 k nativní verzi pro Windows",
    "intro": "Pevná kamera, nebo míření přes rameno? Psací stroj, nebo uložení při vstupu do místnosti? Projděte si možnosti verze v1.0.53. Zkratky odpovídají výchozímu nastavení. Po změně se řiďte pokyny ve hře. Některé části prozrazují podrobnosti o nepřátelích a ději.",
    "sections": [
      {
        "title": "Obraz a zvuk",
        "items": [
          [
            "Rozlišení a poměr stran",
            "Velikost okna a rozlišení vykreslování nastavíte zvlášť. K dispozici je celá obrazovka bez okrajů, předvolby od 480p po 4K i vlastní rozměry. Ponechte 4:3 nebo pro 16:9 nainstalujte ui a textures. Některé pevné záběry mají nové rámování. Bez potřebných dat se hra vrátí k 4:3. Snímkovou frekvenci nechte bez omezení nebo nastavte limit 30–240 FPS. Herní logika běží ve 30 krocích za sekundu."
          ],
          [
            "Světla, mlha a stíny",
            "Zeslabení mlhy se řídí polohou pevné kamery, při pohledu přes rameno průměrem v místnosti. Vypnutím obnovíte původní hustotu. Vylepšené osvětlení počítá podle nastavení až se 3, 4, 6 nebo 8 místními zdroji světla současně. Zvolte měkké stíny podle siluety postavy nebo původní stíny. Svítilnu ovládáte zvlášť."
          ],
          [
            "Kvalita obrazu a barvy",
            "Výchozí je Direct3D 11. Hra podporuje filtrování textur včetně anizotropního, MSAA, FXAA, TAA a FSR 1. DLSS, DLAA a XeSS vyžadují kompatibilní hardware, ovladače a knihovny. Pro časové vyhlazování vypněte MSAA. Upravte expozici, tmavé oblasti, kontrast, sytost, ostrost a jas rozhraní nebo obnovte původní barvy."
          ],
          [
            "HD videa a nabídky",
            "Balíček movies nabízí videa v 1080p při zhruba 59,94 snímku za sekundu se zachováním poměru stran a synchronizace s původním zvukem. Chybí-li HD soubor, přehraje se video z disku. Balíček ui vylepšuje nabídky, obrázky předmětů a rozhraní. Balíček audio přidává japonské namluvení názvu hry. Vyberte stereo nebo mono."
          ],
          [
            "Prostředí a postavy v HD",
            "Balíček je nezávislý na HD rozhraní a širokoúhlých pozadích. Vyhraďte dalších alespoň 6 GiB a klávesou F11 dočasně přepínejte mezi původními a HD texturami."
          ],
          [
            "Přehrávač hudby",
            "V přehrávači si uložte oblíbené skladby, přetáhněte posuvník nebo se šipkami vlevo a vpravo přesuňte o 10 sekund. Seznam lze opakovat a přehrávat na pozadí, některé skladby mají synchronizovaný text."
          ]
        ]
      },
      {
        "title": "Kamera a ovládání",
        "items": [
          [
            "Klasické a moderní ovládání",
            "V příběhu přepnete pohled klávesou F10. V klasickém režimu se levou páčkou a klávesami 8, 5, 4 a 6 na numerické klávesnici pohybujete podle obrazu. Směrový kříž a WASD zachovávají původní ovládání podle natočení postavy. V moderním režimu se pohybujte pomocí WASD nebo levé páčky. Kameru otáčejte myší nebo pravou páčkou. Držte pravé tlačítko myši pro míření a levým střílejte. Na ovladači použijte LT/RT nebo L2/R2. Při míření můžete změnit rameno, abyste viděli za roh. Puškohled MR-7 umožňuje přiblížení."
          ],
          [
            "Rychlá volba zbraní a průzkum",
            "V moderním režimu krátce stiskněte 1–4 nebo směr na směrovém kříži pro změnu zbraně. Přidržením upravíte přiřazení, prázdná pozice zbraň schová. R přebíjí, T přepíná svítilnu. U terminálů pište písmena a číslice přímo. Backspace maže, Enter potvrzuje a Esc ukončí práci."
          ],
          [
            "Ovladače a vlastní přiřazení",
            "Oba režimy mají vlastní nastavení klávesnice, myši a ovladače. Každé akci přiřadíte až tři vstupy. Upravte citlivost myši, mrtvé zóny páček, práh spouští a běh podržením nebo stiskem. Hra podporuje vibrace a ikony tlačítek. Pokud Windows rozpozná DualSense pro PS5, odpor spouští se v moderním režimu při míření a střelbě mění podle zbraně. Adaptivní spouště lze vypnout nezávisle na vibracích. Kamera přes rameno se u stěn přiblíží a při míření v úzkých prostorách může změnit stranu. Můžete vybrat ovladač a obrátit každou osu myši i páček zvlášť."
          ],
          [
            "Jazyk a titulky",
            "Instalátor, spouštěč i hra podporují 18 jazyků a mohou převzít jazyk systému Windows. Jazyk hry nastavíte také samostatně. Pro překlady a titulky nainstalujte text. V automatickém režimu se dostupné titulky zobrazí ve všech jazycích kromě angličtiny. Můžete je i ručně zapnout nebo vypnout."
          ]
        ]
      },
      {
        "title": "Ukládání a průběh hry",
        "items": [
          [
            "Psací stroje a ukládání při vstupu",
            "Psací stroje stále spotřebovávají barvicí pásky. V příběhu můžete navíc zapnout moderní ukládání bez pásek. Načtení obnoví stav při vstupu do místnosti. I když uložíte až po souboji, budete v místnosti muset bojovat a sbírat předměty znovu."
          ],
          [
            "Ruční a automatické pozice",
            "Pravý Alt + 1–7 v horní řadě ukládá, pravý Ctrl + 0–9 načítá. Pozici měňte klávesami minus a plus. F7 do ní ukládá, F8 ji načítá. Automatické ukládání postupně obsadí pozice 8, 9 a 0. Po zaplnění obsahuje 0 vždy nejnovější záznam. Ve výchozím nastavení je nelze ručně přepsat."
          ],
          [
            "Dveře, schody a příběhové scény",
            "Klávesou F4 zvolte přehrávání celých animací dveří a schodů, výchozí ruční přeskakování nebo automatické přeskočení. Můžete přeskočit i úvod a automaticky přeskakovat příběhové scény. Scény bez možnosti přeskočení se zrychlí až do dalšího zásahu hráče."
          ],
          [
            "Moderní ukládání a historie",
            "Při ovládání postavy stiskni F2 nebo v pauze vyber Správa hry → Načíst moderní pozici. Hledej podle názvu či čísla místnosti nebo poznámky. Porovnej náhledy, herní čas a místní čas uložení. Můžeš omezit výběr na stejnou relaci či verzi. Chceš-li znovu projít dveřmi, přidej do oblíbených místnost, ze které jsi vyšel."
          ]
        ]
      },
      {
        "title": "Výzvy a boj",
        "items": [
          [
            "Těžká obtížnost",
            "Při spuštění nové hry zvolte těžkou obtížnost. Oproti normální mají zombie na začátku přibližně 1,7násobek zdraví a některé kontaktní útoky působí asi o 20 % větší poškození. Úpravy se liší podle nepřítele a bosse. Otrava, úmrtí daná scénářem a zvláštní podmínky pro poslední zásah si zachovávají vlastní pravidla."
          ],
          [
            "Bojový režim a Žoldáci",
            "V bojovém režimu zlikvidujte nepřátele z pohledu první osoby nebo ze třetí osoby s klasickou či moderní kamerou. Každá varianta má samostatnou časomíru. Ve verzi 1.0.53 po výběru režimu Žoldáci pouze zazní zvuk a režim se nespustí."
          ],
          [
            "Náhodné zásahy do hlavy",
            "U zombií a nakažených psů se počítá každá střela, která zasáhne cíl. Při vypnutém posílení pistolí má pistole Claire šanci 5 %, po úpravě 10 %. U Chrise je to 7 % a 15 %, u M-100P 8 %. Posílení má přednost před náhodou. F5 přepíná hlavní volbu, nastavení lze měnit i podle nepřátel. Někteří bossové vyžadují více zásahů."
          ],
          [
            "Zásahy a ztráta končetin",
            "Po zásahu hlavy může zůstat viditelná rána na krku. Smrtící zásahy kyselinou mají vlastní efekty na hlavě a nohách. Oddělené nohy zůstávají na zemi a plazící se zombie mohou zanechat stopy. F6 přepíná efekty bez vlivu na poškození. Stětí při smrtícím útoku Huntera vypnete samostatně."
          ],
          [
            "Zdraví nepřátel a poškození",
            "V nastavení přístupnosti můžete zobrazit zdraví nepřátel stále nebo asi na tři sekundy po zásahu. Zdraví i čísla poškození jsou ve výchozím stavu vypnutá, zapnutím zdraví se zobrazí obojí a dál je lze nastavit zvlášť."
          ]
        ]
      },
      {
        "title": "Speedrun a trénink",
        "items": [
          [
            "Vestavěná časomíra LiveSplit",
            "Díky livesplit-core uvidíte herní, skutečný a tréninkový čas i automatické mezičasy. Použijte stručný nebo úplný panel, samostatné okno pro záznam nebo obojí. Skrytím panelu časomíru nezastavíte. Rozdělte trasu podle kapitol, bossů či místností. K dispozici jsou i trasy s nožem, raketometem a pro hodnocení S. Vlastní trasa z personal/route.txt platí od příští hry."
          ],
          [
            "Nezranitelnost, ochrana zdraví a nekonečná munice",
            "Nezranitelnost má přednost. Ochrana zdraví zachovává reakce na zásahy. Plné zdraví brání otravě. Při hranici 30 HP nebo 1 HP se můžete otrávit i léčit, běžné poškození však nesníží zdraví pod zvolenou mez. Všechny tři možnosti chrání před okamžitou smrtí. Nekonečnou munici zapnete zvlášť."
          ],
          [
            "Úpravy inventáře",
            "Když ovládáte postavu, vyhledejte zbraně, munici, léčiva nebo klíčové předměty podle kategorie. Vyměňte předměty, upravte množství a potvrďte změny. Opuštěním nabídky nepotvrzené změny zahodíte. Velké předměty vyžadují dvě volná místa. Přidání klíčového předmětu nespustí událost ani nezvětší inventář."
          ],
          [
            "Přesun mezi místnostmi",
            "Vyberte oblast, místnost, variantu a původní vstup. Můžete si prohlédnout sousední místnosti. Postava i postup příběhem zůstávají zachovány, přechod mezi kapitolami však může ovlivnit události. Po přesunu nebo potvrzené úpravě inventáře se hra počítá jako trénink bez výsledků a odměn. Automatické ukládání funguje podle nastavení. Nejdříve si hru uložte do jiné pozice."
          ]
        ]
      },
      {
        "title": "Postavy a bonusy z jiných vydání",
        "items": [
          [
            "Změna vzhledu",
            "Vzhled hráčské postavy a dalších postav změňte nezávisle. Claire, Claire v závodní kombinéze, Chris, Steve a Wesker mohou používat vlastní pohyby a hlasy. Ostatní hráčské modely přebírají pohyby a hlas příběhové postavy. Inventář i děj zůstávají beze změny. U některých postav můžete přepnout bundu."
          ],
          [
            "Devět variant z Wii",
            "Importujte americký obraz RVZ hry The Darkside Chronicles, SBDE08 Rev 0. Claire, Chris a Steve mají každý dva obleky. Dále získáte Alfreda, Alexii v šatech a její první formu. Výběr ve spouštěči platí pro jediné spuštění. Pro trvalé nastavení jej uložte ve hře."
          ],
          [
            "První americké vydání pro Dreamcast",
            "Disk 1 přidává původní účes a portréty Steva i Weskerovy fotografie z bojového režimu a obrazovky výsledků. Balíček dc-hd nabízí fotografie v HD. Disk 2 obnovuje původní střet Weskera s Alexií a přechod do boje. Soubor CUE a tři stopy BIN každého disku ponechte ve stejné složce. Chybějící data hra nahradí verzí pro PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Přizpůsobte si ovládání",
        "Klasické ovládání",
        "Moderní ovládání"
      ],
      [
        "Mířit",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Mířit + útok",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Přebít",
        "R",
        "R"
      ],
      [
        "Prozkoumat",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Běh",
        "V",
        "Shift"
      ],
      [
        "Mířit + rameno",
        "—",
        "Shift"
      ],
      [
        "Mířit + režim palby",
        "B",
        "B"
      ],
      [
        "Mířit + optika",
        "—",
        "MMB / V"
      ],
      [
        "Mířit + změnit cíl",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Svítilna",
        "—",
        "T"
      ],
      [
        "Inventář",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Možnosti / pauza",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Přeskočit scénu",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Přeskočit dveře",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "V nastavení ovládání vyberte režim a zařízení. Zvolte akci a jedno ze tří polí. Potvrďte volbu a stiskněte nové tlačítko. Opětovným zadáním téhož tlačítka pole vymažete. Uložením změny použijete.",
    "label": "Herní příručka"
  },
  "de": {
    "heading": "Von der US-Fassung für PS2 zur nativen Windows-Version",
    "intro": "Feste Kamera oder Schulterperspektive, Schreibmaschine oder Speicherstand beim Betreten eines Raums? Hier erfährst du, was sich mit v1.0.53 ändert. Alle Tastenangaben beziehen sich auf die Standardbelegung. Hast du sie geändert, gelten die Hinweise im Spiel. Einige Abschnitte verraten Details zu Gegnern und Handlung.",
    "sections": [
      {
        "title": "Bild und Ton",
        "items": [
          [
            "Auflösung und Bildformat",
            "Stelle Fenstergröße und interne Auflösung unabhängig voneinander ein. Neben randlosem Vollbild gibt es Vorgaben von 480p bis 4K und freie Maße. Spiele in 4:3 oder installiere ui und textures für 16:9. Einige Kamerabilder wurden fürs Breitbild neu eingerahmt. Fehlen die Pakete, bleibt es bei 4:3. Lass die Bildrate frei oder begrenze sie auf 30–240 FPS. Die Spiellogik läuft mit 30 Schritten pro Sekunde."
          ],
          [
            "Licht, Nebel und Schatten",
            "Die Nebelreduktion richtet sich nach der festen Kameraposition, in der Schulterperspektive nach dem Raumdurchschnitt. Schalte sie für die ursprüngliche Nebeldichte aus. Die verbesserte Beleuchtung berücksichtigt je nach Stufe bis zu 3, 4, 6 oder 8 Lichtquellen in der Nähe. Wähle weiche Schatten entlang der Figurenkonturen oder die Originalschatten. Die Taschenlampe ist unabhängig davon."
          ],
          [
            "Grafik und Farben",
            "Standard ist Direct3D 11. Verfügbar sind Texturfilter einschließlich anisotroper Filterung, MSAA, FXAA, TAA und FSR 1. DLSS, DLAA und XeSS benötigen passende Hardware, Treiber und Laufzeitbibliotheken. Deaktiviere MSAA für zeitliche Kantenglättung. Passe Belichtung, dunkle Bildbereiche, Kontrast, Sättigung, Schärfe und Menühelligkeit an oder stelle die Originalfarben wieder her."
          ],
          [
            "HD-Videos und Menüs",
            "Das Paket movies enthält Videos in 1080p mit rund 59,94 Bildern pro Sekunde, im richtigen Seitenverhältnis und synchron zum Originalton. Fehlt eine HD-Datei, läuft das Video von der Disc. ui verbessert Menüs, Objektbilder und Oberflächen. Mit audio hörst du die japanische Titelansage. Die Ausgabe ist in Stereo oder Mono möglich."
          ],
          [
            "HD-Umgebungen und Figuren",
            "Unabhängig von HD-Oberfläche und Breitbildhintergründen. Halte mindestens 6 GiB zusätzlich frei und wechsle mit F11 vorübergehend zwischen Original- und HD-Texturen."
          ],
          [
            "Musikplayer",
            "Markiere Favoriten im Musikplayer, ziehe die Zeitleiste oder springe mit Links und Rechts um zehn Sekunden. Die Wiedergabeliste lässt sich wiederholen und im Hintergrund abspielen, einige Titel haben synchronisierte Liedtexte."
          ]
        ]
      },
      {
        "title": "Kamera und Steuerung",
        "items": [
          [
            "Klassisch oder modern",
            "Mit F10 wechselst du im Storymodus die Perspektive. Im klassischen Modus bewegst du dich mit dem linken Stick oder den Tasten 8, 5, 4 und 6 des Ziffernblocks in Bildschirmrichtung. Steuerkreuz und WASD richten sich weiter nach der Blickrichtung der Figur. Modern bewegst du dich mit WASD oder dem linken Stick und schaust dich per Maus oder rechtem Stick um. Halte die rechte Maustaste zum Zielen und drücke die linke zum Schießen. Am Controller nutzt du LT/RT oder L2/R2. Wechsle beim Zielen die Schulter, um an Ecken vorbeizusehen. Das Zielfernrohr des MR-7 hat einen Zoom."
          ],
          [
            "Schnellwahl und Erkundung",
            "Drücke bei moderner Steuerung 1–4 oder das Steuerkreuz kurz zum Waffenwechsel und halte die Taste zum Belegen gedrückt. Ein leerer Platz legt die Waffe ab. R lädt nach, T schaltet die Taschenlampe. Tippe Buchstaben und Zahlen an Terminals direkt ein. Rücktaste löscht, Eingabe bestätigt, Esc beendet die Eingabe."
          ],
          [
            "Controller und Tastenbelegung",
            "Beide Modi speichern eigene Belegungen für Maus, Tastatur und Controller. Pro Aktion sind drei Eingaben möglich. Passe Mausempfindlichkeit, Stick-Totzonen, Triggerschwellen und Rennen per Halten oder Umschalten an. Vibration und Tastensymbole werden unterstützt. Erkennt Windows den PS5-DualSense, variiert bei moderner Steuerung der Widerstand beim Zielen und Schießen je nach Waffe. Die adaptiven Trigger lassen sich unabhängig von der Vibration abschalten. Die Schulterkamera rückt an Wänden näher heran und kann beim Zielen in engen Gängen die Seite wechseln. Wähle einen Controller und kehre die Achsen von Maus und Sticks einzeln um."
          ],
          [
            "Sprache und Untertitel",
            "Installationsprogramm, Launcher und Spiel können die Windows-Anzeigesprache übernehmen und unterstützen 18 Sprachen. Die Spielsprache ist separat wählbar. Installiere text für Übersetzungen und Untertitel. Die Automatik blendet verfügbare Untertitel außer bei englischer Sprache ein. Du kannst sie auch manuell ein- oder ausschalten."
          ]
        ]
      },
      {
        "title": "Speichern und Spielablauf",
        "items": [
          [
            "Schreibmaschine und Raumspeicherstände",
            "Die Schreibmaschine verbraucht weiterhin Farbbänder. Optional speicherst du im Storymodus ohne Farbband den Zustand beim Betreten eines Raums. Selbst wenn du erst nach einem Kampf speicherst, musst du nach dem Laden erneut kämpfen und alle Gegenstände im Raum wieder einsammeln."
          ],
          [
            "Manuelle und automatische Plätze",
            "Rechte Alt-Taste + 1–7 in der Zahlenreihe speichert, rechte Strg-Taste + 0–9 lädt. Mit Minus und Plus wechselst du den Platz. F7 speichert dort, F8 lädt. Die Automatik belegt nacheinander 8, 9 und 0. Sind sie voll, enthält 0 immer den neuesten Stand. Diese Plätze sind standardmäßig vor manuellem Überschreiben geschützt."
          ],
          [
            "Türen, Treppen und Zwischensequenzen",
            "Mit F4 wählst du, ob Tür- und Treppenanimationen ganz abgespielt, per Tastendruck oder automatisch übersprungen werden. Standard ist die manuelle Variante. Intro und Zwischensequenzen lassen sich separat überspringen. Bei Szenen ohne Sprungfunktion läuft das Spiel bis zur nächsten Eingabe im Schnellvorlauf."
          ],
          [
            "Moderne Spielstände und Speicherverlauf",
            "Drücke F2, während du die Figur steuerst, oder wähle im Pausenmenü Sitzung → Modernen Spielstand laden. Suche nach Raumname, Nummer oder Notiz. Vergleiche Vorschaubilder, Spielzeit und lokale Speicherzeit oder filtere nach Sitzung und Version. Willst du erneut durch eine Tür gehen, markiere den Ausgangsraum als Favoriten."
          ]
        ]
      },
      {
        "title": "Herausforderungen und Kampf",
        "items": [
          [
            "Schwierigkeitsgrad Schwer",
            "Wähle Schwer beim Spielstart. Gegenüber Normal haben Zombies anfangs etwa das 1,7-Fache an Lebenspunkten. Bestimmte Kontaktangriffe verursachen rund 20 % mehr Schaden. Gegner und Bosse sind einzeln angepasst. Vergiftungen, vorgegebene Todesfälle und besondere Bedingungen für den letzten Treffer behalten ihre Regeln."
          ],
          [
            "Kampfmodus und The Mercenaries",
            "Räume im Kampfmodus die Zimmer aus der Ego-, der klassischen oder der Schulterperspektive. Die Zeiten werden getrennt erfasst. In v1.0.53 ertönt bei Auswahl von The Mercenaries lediglich ein Hinweiston, der Modus lässt sich nicht starten."
          ],
          [
            "Zufällige Kopftreffer",
            "Bei Zombies und Zombiehunden zählt jeder Treffer einzeln. Ohne Pistolenverstärkung liegt die Chance mit Claires Pistole bei 5 %, nach dem Umbau bei 10 %. Bei Chris sind es 7 % und 15 %, bei der M-100P 8 %. Die Verstärkung hat Vorrang. F5 schaltet sie global um, zusätzlich gibt es Einstellungen je Gegnerart. Manche Bosse brauchen mehrere Treffer."
          ],
          [
            "Treffereffekte und abgetrennte Gliedmaßen",
            "Kopftreffer können eine offene Halswunde hinterlassen. Tödliche Säuretreffer haben eigene Kopf- und Beineffekte. Abgetrennte Beine bleiben liegen, kriechende Zombies können Schleifspuren hinterlassen. F6 schaltet diese Effekte ohne Änderung des Schadens um. Die Enthauptung durch einen tödlichen Hunter-Angriff lässt sich separat abschalten."
          ],
          [
            "Gegner-LP und Schaden",
            "Unter Barrierefreiheit lässt sich die Lebensenergie der Gegner dauerhaft oder für etwa drei Sekunden nach einem Treffer anzeigen. Lebensenergie und Schadenszahlen sind zunächst aus. Mit der Lebensenergie werden beide aktiviert und lassen sich danach getrennt einstellen."
          ]
        ]
      },
      {
        "title": "Speedruns und Training",
        "items": [
          [
            "Integrierter LiveSplit-Timer",
            "Mit livesplit-core siehst du Spielzeit, Echtzeit, Trainingszeit und automatische Zwischenzeiten. Wähle die kompakte oder vollständige Anzeige, ein separat aufnehmbares Fenster oder beides. Der Timer läuft auch ausgeblendet weiter. Setze Splits nach Kapiteln, Bossen oder Räumen. Es gibt auch Routen für Messer, Raketenwerfer oder S-Rang. Eigene Routen aus personal/route.txt gelten ab dem nächsten Lauf."
          ],
          [
            "Unverwundbarkeit, Lebensschutz und unbegrenzte Munition",
            "Unverwundbarkeit hat Vorrang. Beim Lebensschutz reagiert die Figur weiterhin auf Treffer. Volle Gesundheit verhindert Vergiftungen. Bei 30 HP oder 1 HP bleiben Heilung und Gift aktiv, gewöhnlicher Schaden unterschreitet die gewählte Grenze nicht. Alle drei Stufen schützen vor sofortigem Tod. Unbegrenzte Munition ist separat zuschaltbar."
          ],
          [
            "Inventar bearbeiten",
            "Sobald du die Figur steuern kannst, wähle Waffen, Munition, Heilmittel oder Schlüsselobjekte nach Kategorie. Ersetze Gegenstände, ändere Mengen und bestätige die Übernahme. Beim Verlassen verfallen unbestätigte Änderungen. Große Gegenstände brauchen zwei freie Plätze. Schlüsselobjekte lösen beim Hinzufügen keine Ereignisse aus und erweitern das Inventar nicht."
          ],
          [
            "Direkter Raumwechsel",
            "Wähle Gebiet, Raum, Variante und ursprünglichen Eingang. Eine Vorschau zeigt benachbarte Räume. Figur und Spielfortschritt bleiben erhalten, doch Kapitelsprünge können Ereignisse verändern. Nach einem Sprung oder einer übernommenen Inventaränderung gilt der Lauf als Training ohne Wertung oder Belohnungen. Automatisches Speichern bleibt wie eingestellt. Lege vorher einen eigenen Spielstand an."
          ]
        ]
      },
      {
        "title": "Figuren und Extras anderer Fassungen",
        "items": [
          [
            "Aussehen ändern",
            "Passe Spielfigur und Nebenfiguren getrennt an. Claire, Claire im Rennanzug, Chris, Steve und Wesker können ihre eigenen Bewegungen und Stimmen nutzen. Andere Spielermodelle übernehmen beides von der aktuellen Storyfigur. Inventar und Handlung bleiben erhalten. Bei manchen Figuren kannst du die Jacke wechseln."
          ],
          [
            "Neun Varianten aus der Wii-Fassung",
            "Importiere das US-Abbild von The Darkside Chronicles als RVZ, SBDE08 Rev 0. Claire, Chris und Steve haben je zwei Outfits. Dazu kommen Alfred, Alexia im Kleid und ihre erste Verwandlungsform. Die Launcherauswahl gilt nur für diesen Start. Speichere deine Auswahl im Spiel, um sie beizubehalten."
          ],
          [
            "US-Erstauflage für Dreamcast",
            "Disc 1 liefert Steves ursprüngliche Frisur und Porträts sowie Weskers Bilder im Kampfmodus und auf dem Ergebnisbildschirm. dc-hd ergänzt HD-Fotos. Disc 2 stellt das ursprüngliche Duell zwischen Wesker und Alexia mit dem Übergang zum Kampf wieder her. Lege pro Disc die CUE-Datei und die drei BIN-Spuren im selben Ordner ab. Fehlende Inhalte ersetzt das Spiel durch die PS2-Fassung."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Steuerung anpassen",
        "Klassische Steuerung",
        "Moderne Steuerung"
      ],
      [
        "Zielen",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Zielen + Angriff",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Nachladen",
        "R",
        "R"
      ],
      [
        "Untersuchen",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Rennen",
        "V",
        "Shift"
      ],
      [
        "Zielen + Schulterwechsel",
        "—",
        "Shift"
      ],
      [
        "Zielen + Feuermodus",
        "B",
        "B"
      ],
      [
        "Zielen + Zielfernrohr",
        "—",
        "MMB / V"
      ],
      [
        "Zielen + Zielwechsel",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Taschenlampe",
        "—",
        "T"
      ],
      [
        "Inventar",
        "Z / O",
        "Tab / O"
      ],
      [
        "Karte",
        "Tab / I",
        "M"
      ],
      [
        "Optionen / Pause",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Szene überspringen",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Tür überspringen",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Wähle unter Steuerung einen Stil und ein Gerät, dann eine Aktion und einen ihrer drei Plätze. Bestätige und drücke die neue Taste. Dieselbe Eingabe löscht die Belegung wieder. Speichere, um die Änderung zu übernehmen.",
    "label": "Spielanleitung"
  },
  "es": {
    "heading": "De la edición estadounidense de PS2 a la versión nativa para Windows",
    "intro": "De las cámaras fijas a la vista sobre el hombro, de la máquina de escribir a las instantáneas de sala. Así se juega en la versión v1.0.53. Indicamos los controles predeterminados. Si los has cambiado, sigue las indicaciones del juego. Hay detalles sobre enemigos y escenas de la historia.",
    "sections": [
      {
        "title": "Imagen y sonido",
        "items": [
          [
            "Resolución y formato de pantalla",
            "Ajusta por separado el tamaño de la ventana y la resolución de renderizado, de 480p a 4K o a medida. También hay pantalla completa sin bordes. Para jugar en 16:9, instala ui y textures. Algunos planos se han reencuadrado para el formato panorámico. Si faltan recursos, se usa 4:3. Puedes jugar sin límite de FPS o fijarlo entre 30 y 240. La lógica del juego se actualiza 30 veces por segundo."
          ],
          [
            "Iluminación, niebla y sombras",
            "La reducción de niebla se ajusta a cada cámara fija. La vista sobre el hombro usa la media de la sala. Desactívala para recuperar la densidad original. Las lámparas iluminan el entorno con hasta 3, 4, 6 u 8 luces locales simultáneas según la calidad elegida. Alterna entre sombras suaves con la silueta del personaje y las originales. La linterna se controla aparte."
          ],
          [
            "Calidad gráfica y color",
            "Se usa Direct3D 11 por defecto. Hay filtrado de texturas, incluido el anisotrópico, MSAA, FXAA, TAA y FSR 1. DLSS, DLAA y XeSS requieren hardware, controladores y bibliotecas compatibles. Desactiva MSAA para usar antialiasing temporal. Ajusta exposición, sombras, contraste, saturación, nitidez y brillo de la interfaz o recupera los colores originales."
          ],
          [
            "Vídeos y menús en HD",
            "El pack movies ofrece cinemáticas a 1080p y unos 59,94 FPS, con el formato original y el sonido sincronizado del disco. Si falta un vídeo en HD, se reproduce el del disco. El pack ui renueva menús, iconos de objetos y texturas de la interfaz. Con audio puedes oír la voz japonesa en la pantalla de título. Elige entre estéreo y mono."
          ],
          [
            "Entornos y personajes en HD",
            "Independiente de la interfaz HD y los fondos panorámicos. Reserva al menos 6 GiB adicionales y pulsa F11 para alternar temporalmente entre las texturas originales y las HD."
          ],
          [
            "Reproductor de música",
            "Guarda favoritos en el reproductor, arrastra la barra de progreso o usa izquierda y derecha para saltar diez segundos. Puedes repetir la lista y escucharla en segundo plano, con letras sincronizadas en algunos temas."
          ]
        ]
      },
      {
        "title": "Cámara y controles",
        "items": [
          [
            "Clásico y moderno",
            "Pulsa F10 en la historia para cambiar de modo. En el modo clásico, el stick izquierdo y las teclas 8, 5, 4 y 6 del teclado numérico mueven al personaje según la pantalla. La cruceta y WASD mantienen los controles originales. En el moderno, muévete con WASD o el stick izquierdo y gira la cámara con el ratón o el stick derecho. Mantén pulsado el botón derecho para apuntar y dispara con el izquierdo. En el mando, usa LT/RT o L2/R2. Al apuntar puedes cambiar de hombro para ver mejor en las esquinas. La mira del MR-7 tiene zoom."
          ],
          [
            "Acceso rápido a armas y exploración",
            "En el modo moderno, pulsa 1–4 o la cruceta para cambiar de arma. Mantén pulsado para editar los accesos. Elige uno vacío para guardar el arma. R recarga y T enciende o apaga la linterna. Escribe letras y números en los terminales. Usa Retroceso para borrar, Intro para confirmar y Esc para salir."
          ],
          [
            "Mando y asignación de botones",
            "Cada modo guarda sus propios ajustes de teclado, ratón y mando. Asigna hasta tres controles a cada acción. Ajusta la sensibilidad del ratón, la zona muerta de los sticks y el umbral de los gatillos. Puedes correr con una pulsación o manteniendo el botón. Hay vibración e iconos de botones. Si Windows reconoce un DualSense de PS5 compatible, en el modo moderno la resistencia de los gatillos al apuntar y disparar cambia según el arma. Puedes desactivarla sin perder la vibración. La cámara sobre el hombro se acerca junto a las paredes y puede cambiar de lado al apuntar en pasillos estrechos. Elige el mando e invierte por separado cada eje del ratón y de las palancas."
          ],
          [
            "Idiomas y subtítulos",
            "El instalador, el lanzador y el juego admiten 18 idiomas y pueden usar el idioma de Windows. Elige el del juego por separado. Instala el pack text para las traducciones y los subtítulos. En automático se ocultan en inglés y se muestran en otros idiomas cuando hay texto disponible. También puedes activarlos o desactivarlos."
          ]
        ]
      },
      {
        "title": "Guardado y ritmo de juego",
        "items": [
          [
            "Máquinas de escribir e instantáneas",
            "La máquina de escribir sigue gastando cintas de tinta. El guardado moderno opcional de la historia crea instantáneas sin consumir cintas. Al cargar, vuelves al momento de entrar en la sala. Aunque guardes tras el combate, tendrás que repetirlo y volver a recoger los objetos."
          ],
          [
            "Ranuras manuales y automáticas",
            "Guarda con Alt derecho y 1–7 de la fila superior del teclado. Carga con Ctrl derecho y 0–9. Cambia de ranura con − y +. F7 guarda en la seleccionada y F8 la carga. El guardado automático ocupa las ranuras 8, 9 y 0 en ese orden. Cuando se llenan, la 0 siempre contiene la instantánea más reciente. Por defecto están protegidas contra la sobrescritura manual."
          ],
          [
            "Puertas, escaleras y escenas",
            "F4 alterna entre ver las animaciones completas, saltarlas a mano (opción predeterminada) y omitirlas automáticamente. También puedes saltar la introducción u omitir las escenas de la historia. Las que no se pueden saltar se aceleran hasta que vuelvas a tener que intervenir."
          ],
          [
            "Guardado moderno e historial de partidas",
            "Pulsa F2 mientras controlas al personaje o pon el juego en pausa y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las miniaturas, el tiempo de juego y la hora local de guardado, o filtra por sesión y versión. Para volver a cruzar una puerta, añade a favoritas la partida de la sala de origen."
          ]
        ]
      },
      {
        "title": "Desafíos y combate",
        "items": [
          [
            "Dificultad Difícil",
            "Elige Difícil al empezar una partida. Frente a Normal, los zombis empiezan con unas 1,7 veces la salud habitual y ciertos ataques de contacto hacen alrededor de un 20 % más de daño. Cada enemigo y jefe tiene sus propios ajustes. El veneno, las muertes instantáneas de guion y los remates especiales conservan sus reglas."
          ],
          [
            "Modo Batalla y Los Mercenarios",
            "En Batalla, despeja las salas en primera persona o en tercera con la cámara clásica o moderna. Cada variante tiene su propio cronómetro. En v1.0.53 solo se oye un aviso al seleccionar Los Mercenarios y no se puede entrar."
          ],
          [
            "Armas de fuego y disparos críticos en la cabeza",
            "Cada bala que alcanza a un zombi o perro zombi tiene su propia probabilidad de provocar un disparo crítico. Con la ayuda de pistola desactivada, la de Claire tiene un 5 % y un 10 % al modificarla. La de Chris pasa del 7 % al 15 %. Las M-100P tienen un 8 %. La ayuda de pistola tiene prioridad sobre el azar. F5 controla la opción general y hay ajustes por enemigo. Algunos jefes aún requieren varios impactos."
          ],
          [
            "Impactos y desmembramientos",
            "Los disparos críticos pueden dejar visible la herida del cuello. Las muertes por granadas ácidas tienen efectos propios en cabeza y piernas. Las piernas amputadas quedan en el suelo y los zombis pueden dejar rastros al arrastrarse. F6 cambia estos efectos sin alterar el daño. La decapitación por un ataque mortal de un Hunter se puede desactivar aparte."
          ],
          [
            "Salud enemiga y daño",
            "En Accesibilidad puedes mostrar la salud enemiga siempre o durante unos tres segundos tras cada impacto. La salud y las cifras de daño vienen desactivadas. Al activar la salud aparecen ambas opciones y después puedes ajustarlas por separado."
          ]
        ]
      },
      {
        "title": "Speedruns y práctica",
        "items": [
          [
            "Cronómetro LiveSplit integrado",
            "Con livesplit-core puedes ver el tiempo de juego, el real, el de práctica y los parciales automáticos. Elige el panel compacto o completo, una ventana aparte para capturarla o ambos. Ocultar el panel no detiene el reloj. Hay parciales por capítulos, jefes o salas y rutas de cuchillo, lanzacohetes o rango S. La ruta personalizada de personal/route.txt se aplica en la siguiente partida."
          ],
          [
            "Invencibilidad, protección de salud y munición infinita",
            "La invencibilidad tiene prioridad. La protección conserva la reacción al impacto e impide la muerte instantánea en sus tres niveles. Con salud máxima evita el veneno. Con un mínimo de 30 HP o 1 HP, el daño normal no te hace bajar de ese límite, pero puedes envenenarte y curarte. La munición infinita se activa aparte."
          ],
          [
            "Editor de inventario",
            "Cuando controles al personaje, busca armas, munición, medicinas u objetos clave por categoría. Sustituye objetos, ajusta cantidades y confirma los cambios antes de salir o se descartarán. Los objetos dobles requieren dos huecos libres. Añadir objetos clave no activa eventos ni amplía el inventario."
          ],
          [
            "Salto entre salas",
            "Elige zona, sala, variante de la escena y entrada original. Puedes previsualizar salas contiguas. Se conservan el personaje y el progreso, aunque cambiar de capítulo puede afectar a los eventos. Al aplicar cambios al inventario o saltar de sala, la partida pasa a ser de práctica, sin marcas ni recompensas. El guardado automático sigue activo si lo tenías habilitado. Guarda antes en otra ranura."
          ]
        ]
      },
      {
        "title": "Personajes y extras de otras ediciones",
        "items": [
          [
            "Cambios de aspecto",
            "Personaliza por separado al protagonista y a los demás personajes. Claire, Claire con traje de carreras, Chris, Steve y Wesker pueden usar sus propias voces y animaciones. Los demás modelos jugables conservan las del protagonista de la historia. Se mantienen el inventario y el progreso. Algunos personajes pueden ponerse o quitarse la chaqueta."
          ],
          [
            "Nueve aspectos de Wii",
            "Importa el RVZ estadounidense de The Darkside Chronicles (SBDE08 Rev 0). Claire, Chris y Steve tienen dos aspectos cada uno. Se suman Alfred, Alexia con vestido y su primera transformación. El lanzador solo aplica la selección a esa sesión. Guárdala en el juego para conservarla."
          ],
          [
            "Primera edición de Dreamcast de EE. UU.",
            "El disco 1 recupera el peinado y los retratos originales de Steve, además de las fotos de Wesker en Batalla y su imagen de resultados. Añade dc-hd para ver las fotos en HD. El disco 2 recupera el enfrentamiento original entre Wesker y Alexia y la transición al combate. Guarda el CUE y las tres pistas BIN de cada disco en la misma carpeta. Si falta algún recurso, se usa el de PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personalizar los controles",
        "Controles clásicos",
        "Controles modernos"
      ],
      [
        "Apuntar",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Apuntar + atacar",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Recargar",
        "R",
        "R"
      ],
      [
        "Examinar",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Correr",
        "V",
        "Shift"
      ],
      [
        "Apuntar + hombro",
        "—",
        "Shift"
      ],
      [
        "Apuntar + modo de tiro",
        "B",
        "B"
      ],
      [
        "Apuntar + mira",
        "—",
        "MMB / V"
      ],
      [
        "Cambiar objetivo al apuntar",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Linterna",
        "—",
        "T"
      ],
      [
        "Inventario",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Opciones / pausa",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Saltar escena",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Saltar puerta",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "En los controles, elige un estilo y un dispositivo. Selecciona una acción y uno de sus tres espacios. Confirma y pulsa la nueva tecla. Repítela para borrar la asignación. Guarda para aplicar.",
    "label": "Guía del jugador"
  },
  "es-419": {
    "heading": "De la edición estadounidense de PS2 a la versión nativa para Windows",
    "intro": "De las cámaras fijas a la vista sobre el hombro y de las máquinas de escribir a las instantáneas de sala. Estas son las opciones de la versión v1.0.53. Los atajos corresponden a la configuración predeterminada. Si los cambiaste, consulta los íconos del juego. Algunos apartados revelan detalles de enemigos y escenas de la historia.",
    "sections": [
      {
        "title": "Imagen y sonido",
        "items": [
          [
            "Resolución y formato de pantalla",
            "Ajusta por separado el tamaño de la ventana y la resolución de renderizado, de 480p a 4K o a medida. También hay pantalla completa sin bordes. Para jugar en 16:9, instala ui y textures. Algunos planos se adaptaron para el formato panorámico. Si faltan recursos, se usa 4:3. Puedes jugar sin límite de FPS o fijarlo entre 30 y 240. La lógica del juego se actualiza 30 veces por segundo."
          ],
          [
            "Iluminación, niebla y sombras",
            "La reducción de niebla se ajusta a cada cámara fija. La vista sobre el hombro usa la media de la sala. Desactívala para recuperar la densidad original. Las lámparas iluminan el entorno con hasta 3, 4, 6 u 8 luces locales simultáneas según la calidad elegida. Alterna entre sombras suaves con la silueta del personaje y las originales. La linterna se controla aparte."
          ],
          [
            "Calidad gráfica y color",
            "Se usa Direct3D 11 por defecto. Hay filtrado de texturas, incluido el anisotrópico, MSAA, FXAA, TAA y FSR 1. DLSS, DLAA y XeSS requieren hardware, controladores y bibliotecas compatibles. Desactiva MSAA para usar antialiasing temporal. Ajusta exposición, sombras, contraste, saturación, nitidez y brillo de la interfaz o recupera los colores originales."
          ],
          [
            "Vídeos y menús en HD",
            "El paquete movies ofrece cinemáticas a 1080p y unos 59.94 FPS, con el formato original y el sonido sincronizado del disco. Si falta un vídeo en HD, se reproduce el del disco. El paquete ui renueva menús, iconos de objetos y texturas de la interfaz. Con audio puedes oír la voz japonesa en la pantalla de título. Elige entre estéreo y mono."
          ],
          [
            "Entornos y personajes en HD",
            "Independiente de la interfaz HD y los fondos de pantalla ancha. Reserva al menos 6 GiB adicionales y presiona F11 para alternar temporalmente entre las texturas originales y las HD."
          ],
          [
            "Reproductor de música",
            "Guarda favoritos en el reproductor, arrastra la barra de progreso o usa izquierda y derecha para avanzar o retroceder diez segundos. Puedes repetir la lista y escucharla en segundo plano, con letras sincronizadas en algunas canciones."
          ]
        ]
      },
      {
        "title": "Cámara y controles",
        "items": [
          [
            "Clásico y moderno",
            "Presiona F10 en la historia para cambiar de modo. En el modo clásico, mueve al personaje según la pantalla con la palanca izquierda o las teclas 8, 5, 4 y 6 del teclado numérico. La cruceta y WASD conservan los controles originales. En el moderno, muévete con WASD o el joystick izquierdo y gira la cámara con el mouse o el joystick derecho. Mantén presionado el botón derecho para apuntar y dispara con el izquierdo. En el control, usa LT/RT o L2/R2. Al apuntar puedes cambiar de hombro para ver mejor en las esquinas. La mira del MR-7 tiene zoom."
          ],
          [
            "Acceso rápido a armas y exploración",
            "En el modo moderno, presiona 1–4 o la cruz direccional para cambiar de arma. Mantén presionado para editar los accesos. Elige uno vacío para desequipar el arma. R recarga y T enciende o apaga la linterna. Escribe letras y números en los terminales. Usa Retroceso para borrar, Enter para confirmar y Esc para salir."
          ],
          [
            "Control y asignación de botones",
            "Cada modo guarda sus propios ajustes de teclado, mouse y control. Asigna hasta tres controles a cada acción. Ajusta la sensibilidad del mouse, la zona muerta de los joysticks y el umbral de los gatillos. Puedes correr con una sola pulsación o manteniendo presionado el botón. Hay vibración e íconos de botones. Si Windows reconoce un DualSense de PS5 compatible, en el modo moderno la resistencia de los gatillos al apuntar y disparar cambia según el arma. Puedes desactivarla sin perder la vibración. La cámara sobre el hombro se acerca junto a las paredes y puede cambiar de lado al apuntar en pasillos angostos. Elige el control e invierte por separado cada eje del mouse y de las palancas."
          ],
          [
            "Idiomas y subtítulos",
            "El instalador, el iniciador y el juego admiten 18 idiomas y pueden usar el idioma de Windows. Elige el del juego por separado. Instala el paquete text para las traducciones y los subtítulos. En automático se ocultan en inglés y se muestran en otros idiomas cuando hay texto disponible. También puedes activarlos o desactivarlos."
          ]
        ]
      },
      {
        "title": "Guardado y ritmo de juego",
        "items": [
          [
            "Máquinas de escribir e instantáneas",
            "La máquina de escribir sigue gastando cintas de tinta. El guardado moderno opcional de la historia crea instantáneas sin consumir cintas. Al cargar, vuelves al momento de entrar en la sala. Aunque guardes tras el combate, tendrás que repetirlo y volver a recoger los objetos."
          ],
          [
            "Espacios de guardado manual y automático",
            "Guarda con Alt derecho y 1–7 de la fila superior del teclado. Carga con Ctrl derecho y 0–9. Cambia de espacio con − y +. F7 guarda en el espacio seleccionado y F8 lo carga. El guardado automático usa los espacios 8, 9 y 0 en ese orden. Una vez llenos, el 0 conserva la instantánea más reciente. De forma predeterminada no puedes sobrescribirlos a mano."
          ],
          [
            "Puertas, escaleras y escenas",
            "Con F4 puedes alternar entre ver las animaciones completas, omitirlas a mano (opción predeterminada) o saltarlas automáticamente. También puedes omitir la introducción o saltar las escenas de la historia en automático. Las que no se pueden omitir se aceleran hasta que tengas que intervenir."
          ],
          [
            "Guardado moderno e historial de partidas",
            "Presiona F2 mientras controlas al personaje o pausa el juego y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las imágenes, el tiempo de juego y la hora local de guardado o filtra por sesión y versión. Para volver a cruzar una puerta, agrega a favoritas la partida de la sala de donde saliste."
          ]
        ]
      },
      {
        "title": "Desafíos y combate",
        "items": [
          [
            "Dificultad Difícil",
            "Elige Difícil al empezar una partida. Frente a Normal, los zombis empiezan con unas 1.7 veces la salud habitual y ciertos ataques de contacto hacen alrededor de un 20% más de daño. Cada enemigo y jefe tiene sus propios ajustes. El veneno, las muertes instantáneas de guion y los remates especiales conservan sus reglas."
          ],
          [
            "Modo Batalla y Los Mercenarios",
            "En Batalla, despeja las salas en primera persona o en tercera con la cámara clásica o moderna. Cada variante tiene su propio cronómetro. En v1.0.53 solo se oye un aviso al seleccionar Los Mercenarios y no se puede entrar."
          ],
          [
            "Armas de fuego y disparos críticos en la cabeza",
            "Cada bala que alcanza a un zombi o perro zombi tiene su propia probabilidad de provocar un disparo crítico. Con la ayuda de pistola desactivada, la de Claire tiene un 5% y un 10% al modificarla. La de Chris pasa del 7% al 15%. Las M-100P tienen un 8%. La ayuda de pistola tiene prioridad sobre el azar. F5 controla la opción general y hay ajustes por enemigo. Algunos jefes aún requieren varios impactos."
          ],
          [
            "Impactos y desmembramientos",
            "Los disparos críticos pueden dejar visible la herida del cuello. Las muertes por granadas ácidas tienen efectos propios en cabeza y piernas. Las piernas amputadas quedan en el suelo y los zombis pueden dejar rastros al arrastrarse. F6 cambia estos efectos sin alterar el daño. La decapitación por un ataque mortal de un Hunter se puede desactivar aparte."
          ],
          [
            "Vida del enemigo y daño",
            "En Accesibilidad puedes mostrar la salud enemiga siempre o durante unos tres segundos después de un impacto. La salud y las cifras de daño vienen desactivadas. Al activar la salud se muestran ambas y luego puedes ajustarlas por separado."
          ]
        ]
      },
      {
        "title": "Speedruns y práctica",
        "items": [
          [
            "Cronómetro LiveSplit integrado",
            "Con livesplit-core puedes ver el tiempo de juego, el real, el de práctica y los parciales automáticos. Elige el panel compacto o completo, una ventana aparte para la captura de video o ambos. Ocultar el panel no detiene el reloj. Hay parciales por capítulos, jefes o salas y rutas de cuchillo, lanzacohetes o rango S. La ruta personalizada de personal/route.txt se aplica en la siguiente partida."
          ],
          [
            "Invencibilidad, protección de salud y munición infinita",
            "La invencibilidad tiene prioridad. La protección conserva la reacción al impacto e impide la muerte instantánea en sus tres niveles. Con salud máxima evita el veneno. Con un mínimo de 30 HP o 1 HP, el daño normal no te hace bajar de ese límite, pero puedes envenenarte y curarte. La munición infinita se activa aparte."
          ],
          [
            "Editor de inventario",
            "Cuando controles al personaje, busca armas, munición, medicinas u objetos clave por categoría. Sustituye objetos, ajusta cantidades y confirma los cambios antes de salir o se descartarán. Los objetos dobles requieren dos espacios libres. Agregar objetos clave no activa eventos ni amplía el inventario."
          ],
          [
            "Salto entre salas",
            "Elige zona, sala, variante de la escena y entrada original. Puedes previsualizar salas contiguas. Conservas el personaje y el progreso, aunque cambiar de capítulo puede afectar a los eventos. Al aplicar cambios al inventario o saltar de sala, la partida se considera de práctica, sin marcas ni recompensas. El guardado automático respeta tu configuración. Guarda antes en otro espacio."
          ]
        ]
      },
      {
        "title": "Personajes y extras de otras ediciones",
        "items": [
          [
            "Cambios de aspecto",
            "Personaliza por separado al protagonista y a los demás personajes. Claire, Claire con traje de carreras, Chris, Steve y Wesker pueden usar sus propias voces y animaciones. Los demás modelos jugables conservan las del protagonista de la historia. Se mantienen el inventario y el progreso. Algunos personajes pueden ponerse o quitarse la chaqueta."
          ],
          [
            "Nueve aspectos de Wii",
            "Importa el RVZ estadounidense de The Darkside Chronicles (SBDE08 Rev 0). Claire, Chris y Steve tienen dos aspectos cada uno. Se suman Alfred, Alexia con vestido y su primera transformación. El iniciador solo aplica la selección a esa sesión. Guárdala en el juego para conservarla."
          ],
          [
            "Primera edición de Dreamcast de EE. UU.",
            "El disco 1 recupera el peinado y los retratos originales de Steve, además de las fotos de Wesker en Batalla y su imagen de resultados. Agrega dc-hd para ver las fotos en HD. El disco 2 recupera el enfrentamiento original entre Wesker y Alexia y la transición al combate. Guarda el CUE y las tres pistas BIN de cada disco en la misma carpeta. Si falta algún recurso, se usa el de PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personalizar los controles",
        "Controles clásicos",
        "Controles modernos"
      ],
      [
        "Apuntar",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Apuntar + atacar",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Recargar",
        "R",
        "R"
      ],
      [
        "Examinar",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Correr",
        "V",
        "Shift"
      ],
      [
        "Apuntar + hombro",
        "—",
        "Shift"
      ],
      [
        "Apuntar + modo de tiro",
        "B",
        "B"
      ],
      [
        "Apuntar + mira",
        "—",
        "MMB / V"
      ],
      [
        "Cambiar objetivo al apuntar",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Linterna",
        "—",
        "T"
      ],
      [
        "Inventario",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Opciones / pausa",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Saltar escena",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Saltar puerta",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "En los controles, elige un estilo y un dispositivo. Selecciona una acción y uno de sus tres espacios. Confirma y presiona la nueva tecla. Repítela para borrar la asignación. Guarda para aplicar.",
    "label": "Guía de juego"
  },
  "fr": {
    "heading": "De la version PS2 américaine à la version native pour Windows",
    "intro": "Caméras fixes ou visée à l’épaule, machine à écrire ou sauvegarde à l’entrée d’une pièce… Voici ce que propose la v1.0.53. Les raccourcis indiqués sont ceux par défaut. Après modification, suivez les indications du jeu. Certains passages dévoilent des ennemis et des scènes du scénario.",
    "sections": [
      {
        "title": "Image et son",
        "items": [
          [
            "Résolution et format",
            "Réglez séparément la taille de la fenêtre et la résolution de rendu, de 480p à 4K ou sur mesure. Le plein écran sans bordure est disponible. Gardez le 4:3 ou installez les packs ui et textures pour le 16:9. Certains plans fixes ont été recadrés. Sans ces ressources, le jeu revient au 4:3. L’affichage est libre ou plafonné entre 30 et 240 FPS. La logique du jeu reste à 30 cycles par seconde."
          ],
          [
            "Éclairage, brouillard et ombres",
            "L’atténuation du brouillard varie selon le plan fixe. À l’épaule, elle reprend la moyenne de la pièce. Désactivez-la pour retrouver la densité d’origine. L’éclairage amélioré tient compte de 3, 4, 6 ou 8 sources locales à la fois. Choisissez les ombres d’origine ou des ombres douces épousant la silhouette des personnages. La lampe torche se règle à part."
          ],
          [
            "Rendu et couleurs",
            "Direct3D 11 est activé par défaut. Le jeu propose le filtrage des textures, dont le filtrage anisotrope, ainsi que MSAA, FXAA, TAA et FSR 1. DLSS, DLAA et XeSS exigent du matériel, des pilotes et des bibliothèques compatibles. Désactivez MSAA pour l’anticrénelage temporel. Réglez l’exposition, les tons sombres, le contraste, la saturation, la netteté et la luminosité de l’interface ou restaurez les couleurs d’origine."
          ],
          [
            "Cinématiques HD et menus",
            "Le pack movies propose des cinématiques en 1080p à environ 59,94 images/s, au format d’origine et synchronisées avec le son original. En l’absence de version HD, le jeu lit la vidéo du disque. Le pack ui améliore les menus, les icônes d’objets et l’interface. Le pack audio ajoute l’annonce japonaise du titre. Sortie stéréo ou mono au choix."
          ],
          [
            "Décors et personnages HD",
            "Ce pack est indépendant de l’interface HD et des arrière-plans panoramiques. Prévoyez au moins 6 GiB de plus et appuyez sur F11 pour alterner temporairement entre les textures d’origine et les textures HD."
          ],
          [
            "Lecteur de musique",
            "Ajoutez des favoris dans le lecteur, déplacez le curseur ou utilisez les flèches gauche et droite pour avancer ou reculer de dix secondes. La lecture en boucle et en arrière-plan est possible, avec des paroles synchronisées sur certains titres."
          ]
        ]
      },
      {
        "title": "Caméras et commandes",
        "items": [
          [
            "Classique ou moderne",
            "En mode Histoire, appuyez sur F10 pour changer de vue. En mode classique, le stick gauche et les touches 8, 5, 4 et 6 du pavé numérique suivent les directions à l’écran. La croix directionnelle et WASD conservent les commandes d’origine. En moderne, déplacez-vous avec WASD ou le stick gauche et orientez la caméra à la souris ou au stick droit. Maintenez le bouton droit pour viser et tirez avec le gauche, ou utilisez LT/RT ou L2/R2. Changez d’épaule pour dégager la vue près d’un mur. La lunette du MR-7 permet de zoomer."
          ],
          [
            "Armes et exploration",
            "En mode moderne, appuyez sur 1–4 ou la croix directionnelle pour changer d’arme. Maintenez la commande pour modifier un emplacement. Un emplacement vide range l’arme. R recharge et T allume ou éteint la lampe. Aux terminaux, saisissez les lettres et chiffres au clavier. Retour arrière efface, Entrée valide et Échap quitte."
          ],
          [
            "Manettes et personnalisation",
            "Chaque mode conserve ses réglages de clavier, souris et manette, avec trois raccourcis par action. Ajustez la sensibilité, les zones mortes, le seuil des gâchettes et la course par pression ou maintien. Le jeu gère les vibrations et les icônes des touches. Si Windows reconnaît votre DualSense de PS5, les gâchettes adaptatives opposent une résistance différente selon l’arme en mode moderne, à la visée comme au tir. Désactivez-les séparément des vibrations. La caméra à l’épaule se rapproche près des murs et peut changer de côté quand vous visez dans un passage étroit. Choisissez votre manette et inversez chaque axe de la souris et des sticks séparément."
          ],
          [
            "Langues et sous-titres",
            "Le programme d’installation, le lanceur et le jeu proposent 18 langues et peuvent suivre celle de Windows. Vous pouvez choisir une autre langue dans le jeu. Installez le pack text pour les traductions et les sous-titres. En mode automatique, ces derniers s’affichent lorsqu’ils sont disponibles, sauf en anglais. Vous pouvez aussi les activer ou les désactiver."
          ]
        ]
      },
      {
        "title": "Sauvegardes et rythme de jeu",
        "items": [
          [
            "Machines à écrire et sauvegardes d’entrée",
            "La machine à écrire consomme toujours un ruban encreur. En mode Histoire, les sauvegardes modernes facultatives mémorisent l’entrée dans la pièce sans utiliser de ruban. Même si vous sauvegardez après un combat, vous devrez le refaire et ramasser de nouveau les objets de cette pièce."
          ],
          [
            "Emplacements manuels et automatiques",
            "Alt droit + 1–7 sur la rangée supérieure pour sauvegarder, Ctrl droit + 0–9 pour charger. Changez d’emplacement avec − et +. F7 sauvegarde dans l’emplacement sélectionné, F8 le charge. Les sauvegardes automatiques utilisent successivement 8, 9 et 0. Une fois les trois remplis, 0 contient toujours la plus récente. Par défaut, l’écriture manuelle y est bloquée."
          ],
          [
            "Portes, escaliers et scènes",
            "F4 alterne entre lecture intégrale, passage manuel par défaut et passage automatique des animations de portes et d’escaliers. Vous pouvez aussi passer l’introduction et les cinématiques. Si une scène ne peut être passée, le jeu l’accélère jusqu’à la prochaine interaction."
          ],
          [
            "Sauvegardes modernes et historique",
            "Appuyez sur F2 quand vous contrôlez le personnage, ou faites pause puis choisissez Session → Charger (moderne). Cherchez par nom ou numéro de salle, ou par note. Comparez les aperçus, la durée de jeu et l’heure locale, ou filtrez par session et par version. Pour repasser une porte, ajoutez la salle de départ aux favoris."
          ]
        ]
      },
      {
        "title": "Défis et combats",
        "items": [
          [
            "Difficulté élevée",
            "Choisissez Difficile en lançant une nouvelle partie. Par rapport au mode Normal, les PV de départ des zombies sont multipliés par 1,7 environ et certaines attaques de contact infligent environ 20 % de dégâts supplémentaires. Les ajustements varient selon les ennemis et les boss. Poison, morts scénarisées et coups de grâce spéciaux gardent leurs règles."
          ],
          [
            "Mode Combat et Mercenaires",
            "En mode Combat, éliminez les ennemis à la première personne ou en vue classique ou moderne à la troisième personne. Chaque vue a son chronomètre. Dans la v1.0.53, sélectionner le mode Mercenaires produit uniquement un signal sonore."
          ],
          [
            "Tirs critiques aléatoires",
            "Chaque balle qui touche un zombie ou un chien zombie peut déclencher un tir à la tête. Sans renforcement des pistolets, les chances passent de 5 % à 10 % après modification pour Claire et de 7 % à 15 % pour Chris. Le M-100P offre 8 %. Le renforcement prime sur ce tirage. F5 le bascule globalement et vous pouvez le régler par ennemi. Certains boss exigent plusieurs impacts."
          ],
          [
            "Impacts et démembrement",
            "Les tirs à la tête peuvent exposer la plaie du cou. Les tirs acides mortels ont des effets propres à la tête et aux jambes. Une jambe sectionnée reste au sol et un zombie qui rampe peut laisser une traînée. F6 active ou masque ces effets sans modifier les dégâts. La décapitation lors d’une attaque mortelle de Hunter se désactive séparément."
          ],
          [
            "Santé des ennemis et dégâts",
            "Dans les options d’accessibilité, affichez la santé des ennemis en permanence ou pendant environ trois secondes après un coup. La santé et les dégâts chiffrés sont masqués par défaut. En activant la santé, vous affichez les deux, puis vous pouvez les régler séparément."
          ]
        ]
      },
      {
        "title": "Speedrun et entraînement",
        "items": [
          [
            "Chronomètre LiveSplit intégré",
            "Grâce à livesplit-core, suivez le temps de jeu, le temps réel, le temps d’entraînement et les temps intermédiaires automatiques. Affichez un panneau compact ou complet, une fenêtre de capture séparée ou les deux. Masquer le panneau ne suspend pas le chrono. Choisissez un découpage par chapitre, boss ou pièce, ou un parcours au couteau, au lance-roquettes ou de rang S. Un parcours personnalisé dans personal/route.txt prend effet à la prochaine partie."
          ],
          [
            "Invincibilité, protection des PV et munitions infinies",
            "L’invincibilité prime sur la protection des PV. Celle-ci conserve les réactions aux coups. La protection maximale empêche l’empoisonnement. Les seuils de 30 HP et 1 HP limitent les dégâts ordinaires sans bloquer soins et poison. Les trois réglages protègent contre la mort instantanée. Les munitions infinies se règlent séparément."
          ],
          [
            "Modifier l’inventaire",
            "Quand vous contrôlez le personnage, cherchez armes, munitions, soins ou objets clés par catégorie. Remplacez les objets, ajustez les quantités puis appliquez. Quitter sans appliquer annule les modifications. Les grands objets exigent deux cases libres. Ajouter un objet clé ne déclenche aucun événement et n’agrandit pas l’inventaire."
          ],
          [
            "Accès direct aux pièces",
            "Choisissez la zone, la pièce, sa variante et un point d’entrée d’origine. Vous pouvez prévisualiser les pièces voisines. Le personnage et la progression restent les mêmes, mais changer de chapitre peut modifier les événements. Un déplacement direct ou une modification d’inventaire appliquée place la partie en entraînement, sans record ni récompense. La sauvegarde automatique reste active si vous l’aviez choisie. Gardez une copie séparée."
          ]
        ]
      },
      {
        "title": "Personnages et bonus des autres éditions",
        "items": [
          [
            "Changer d’apparence",
            "Modifiez séparément le personnage jouable et ceux du scénario. Claire, Claire en tenue de course, Chris, Steve et Wesker peuvent avoir leurs propres animations et voix. Les autres modèles jouables gardent celles du personnage du scénario. L’inventaire et la progression sont conservés. Certains personnages peuvent retirer leur veste."
          ],
          [
            "Neuf apparences Wii",
            "Importez l’image RVZ américaine de The Darkside Chronicles, SBDE08 Rev 0. Claire, Chris et Steve ont deux tenues chacun. S’y ajoutent Alfred, Alexia en robe et sa première forme. Le choix du lanceur vaut pour la session. Enregistrez-le dans le jeu pour le conserver."
          ],
          [
            "Première édition américaine sur Dreamcast",
            "Le disque 1 apporte la coiffure et les portraits d’origine de Steve ainsi que les photos de Wesker en mode Combat et à l’écran des résultats. Le pack dc-hd fournit des photos HD. Le disque 2 rétablit le duel original entre Wesker et Alexia et la transition vers le combat. Gardez le fichier CUE de chaque disque avec ses trois pistes BIN. À défaut, le jeu utilise les ressources PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personnaliser les commandes",
        "Commandes classiques",
        "Commandes modernes"
      ],
      [
        "Viser",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Visée + attaque",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Recharger",
        "R",
        "R"
      ],
      [
        "Examiner",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Courir",
        "V",
        "Shift"
      ],
      [
        "Visée + épaule",
        "—",
        "Shift"
      ],
      [
        "Visée + mode de tir",
        "B",
        "B"
      ],
      [
        "Visée + lunette",
        "—",
        "MMB / V"
      ],
      [
        "Visée + cible",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Lampe",
        "—",
        "T"
      ],
      [
        "Inventaire",
        "Z / O",
        "Tab / O"
      ],
      [
        "Carte",
        "Tab / I",
        "M"
      ],
      [
        "Options / pause",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Passer la scène",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Passer la porte",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Choisissez un style et un périphérique dans les commandes. Sélectionnez une action et un de ses trois emplacements. Validez et appuyez sur la nouvelle touche. Répétez la même touche pour l'effacer. Enregistrez pour appliquer.",
    "label": "Guide de jeu"
  },
  "it": {
    "heading": "Dall’edizione americana per PS2 alla versione nativa per Windows",
    "intro": "Dalle inquadrature fisse alla mira da sopra la spalla, dalla macchina da scrivere ai salvataggi all’ingresso di una stanza, ecco le opzioni della v1.0.53. I tasti indicati sono quelli predefiniti. Se li hai modificati, segui le indicazioni sullo schermo. Alcune sezioni anticipano nemici e scene della storia.",
    "sections": [
      {
        "title": "Grafica e audio",
        "items": [
          [
            "Risoluzione e formato",
            "Regola separatamente le dimensioni della finestra e la risoluzione interna. Puoi giocare a schermo intero senza bordi e scegliere valori da 480p a 4K o personalizzati. Mantieni il 4:3 o installa ui e textures per il 16:9, con alcune inquadrature adattate. Senza le risorse richieste il gioco torna al 4:3. Lascia gli FPS illimitati o imposta un limite fra 30 e 240. La logica di gioco resta a 30 aggiornamenti al secondo."
          ],
          [
            "Luci, nebbia e ombre",
            "La riduzione della nebbia varia con l’inquadratura fissa. La visuale da sopra la spalla usa la media della stanza. Disattiva la riduzione per ripristinare la densità originale. L’illuminazione avanzata calcola fino a 3, 4, 6 o 8 luci locali alla volta. Scegli fra ombre morbide che seguono il profilo dei personaggi e ombre originali. La torcia ha un comando indipendente."
          ],
          [
            "Qualità e colori",
            "Direct3D 11 è la scelta predefinita. Sono disponibili filtri per le texture, compreso quello anisotropico, MSAA, FXAA, TAA e FSR 1. DLSS, DLAA e XeSS richiedono hardware, driver e librerie compatibili. Disattiva MSAA per l’antialiasing temporale. Regola esposizione, ombre, contrasto, saturazione, nitidezza e luminosità dell’interfaccia o ripristina i colori originali."
          ],
          [
            "Filmati e menu in HD",
            "Il pacchetto movies offre filmati in 1080p a circa 59,94 fotogrammi al secondo, nelle proporzioni corrette e sincronizzati con l’audio originale. Se manca un filmato HD, viene riprodotto quello del disco. ui aggiorna menu, immagini degli oggetti e interfaccia. audio aggiunge l’annuncio del titolo in giapponese. Puoi scegliere l’uscita stereo o mono."
          ],
          [
            "Ambienti e personaggi in HD",
            "Indipendente dall’interfaccia HD e dagli sfondi panoramici. Riserva almeno 6 GiB in più e premi F11 per passare temporaneamente dalle texture originali a quelle HD e viceversa."
          ],
          [
            "Lettore musicale",
            "Salva i preferiti nel lettore musicale, trascina la barra o usa le frecce sinistra e destra per spostarti di dieci secondi. Puoi ripetere la playlist e ascoltarla in sottofondo, con testi sincronizzati per alcuni brani."
          ]
        ]
      },
      {
        "title": "Visuale e comandi",
        "items": [
          [
            "Stile classico e moderno",
            "Nella storia premi F10 per cambiare visuale. In modalità classica la levetta sinistra e i tasti 8, 5, 4 e 6 del tastierino numerico seguono le direzioni sullo schermo. La croce direzionale e WASD mantengono i comandi originali. Con quelli moderni muoviti con WASD o la levetta sinistra e guarda intorno con il mouse o la levetta destra. Tieni premuto il tasto destro per mirare e spara con il sinistro, oppure usa LT/RT o L2/R2. Cambia spalla per vedere oltre un angolo. Il mirino del MR-7 permette di zoomare."
          ],
          [
            "Armi rapide ed esplorazione",
            "In modalità moderna premi 1–4 o la croce direzionale per cambiare arma. Tieni premuto per modificare uno slot e scegline uno vuoto per riporre l’arma. R ricarica, T accende o spegne la torcia. Ai terminali digita lettere e numeri, cancella con Backspace, conferma con Invio ed esci con Esc."
          ],
          [
            "Controller e personalizzazione",
            "Ogni modalità salva configurazioni separate per mouse e tastiera e per controller, con tre comandi per azione. Regola sensibilità, zone morte, soglia dei grilletti e corsa a pressione singola o prolungata. Sono supportati vibrazione e simboli dei tasti. Se Windows riconosce il DualSense di PS5, in modalità moderna la resistenza dei grilletti cambia a seconda dell’arma quando miri o spari. Puoi disattivarla lasciando attiva la vibrazione. La telecamera sulla spalla si avvicina in prossimità dei muri e può cambiare lato quando miri in spazi stretti. Scegli il controller e inverti separatamente ciascun asse del mouse e delle levette."
          ],
          [
            "Lingue e sottotitoli",
            "Programma di installazione, launcher e gioco supportano 18 lingue e possono seguire la lingua di Windows. Puoi impostare la lingua del gioco separatamente. Installa text per traduzioni e sottotitoli. In automatico i sottotitoli appaiono quando disponibili, tranne in inglese. Puoi anche attivarli o disattivarli manualmente."
          ]
        ]
      },
      {
        "title": "Salvataggi e ritmo di gioco",
        "items": [
          [
            "Macchine da scrivere e ingresso nelle stanze",
            "Le macchine da scrivere consumano ancora nastri d’inchiostro. Nella storia puoi attivare i salvataggi moderni senza nastro. Riparti dall’ingresso nella stanza, anche se salvi dopo uno scontro. Dovrai quindi affrontare di nuovo i nemici e raccogliere gli oggetti della stanza."
          ],
          [
            "Slot manuali e automatici",
            "Salva con Alt destro + 1–7 sulla fila dei numeri e carica con Ctrl destro + 0–9. Cambia slot con meno e più. F7 salva nello slot selezionato, F8 lo carica. I salvataggi automatici usano in ordine 8, 9 e 0. Una volta pieni, lo 0 contiene sempre il più recente. Per impostazione predefinita non puoi sovrascriverli a mano."
          ],
          [
            "Porte, scale e sequenze narrative",
            "Con F4 scegli se vedere per intero le animazioni di porte e scale, saltarle a mano come da impostazione iniziale o automaticamente. Puoi anche saltare l’introduzione e le sequenze narrative. Le scene senza opzione di salto avanzano rapidamente fino al prossimo intervento del giocatore."
          ],
          [
            "Salvataggi moderni e cronologia",
            "Premi F2 quando controlli il personaggio oppure metti in pausa e scegli Sessione → Carica salvataggio moderno. Cerca per nome o numero della stanza o per nota. Confronta le anteprime, il tempo di gioco e l’ora locale o filtra per sessione e versione. Per riattraversare una porta, aggiungi ai preferiti il salvataggio della stanza di partenza."
          ]
        ]
      },
      {
        "title": "Sfide e combattimento",
        "items": [
          [
            "Difficoltà elevata",
            "Seleziona Difficile iniziando una nuova partita. Rispetto a Normale gli zombi partono con circa 1,7 volte i punti vita e alcuni attacchi a contatto infliggono circa il 20% di danni in più. Le modifiche variano per nemico e boss. Veleno, morti previste dalla trama e colpi di grazia speciali mantengono le proprie regole."
          ],
          [
            "Modalità Battaglia e Mercenari",
            "In Battaglia elimina i nemici in prima persona o in terza persona con visuale classica o moderna. I tempi sono separati per le tre visuali. Nella v1.0.53, selezionando Mercenari si sente solo un segnale acustico e la modalità non si avvia."
          ],
          [
            "Colpi alla testa casuali",
            "La probabilità si calcola per ogni proiettile che colpisce uno zombi o un cane zombi. Con il potenziamento delle pistole disattivato, la pistola di Claire passa dal 5% al 10% dopo la modifica, quella di Chris dal 7% al 15%. La M-100P ha l’8%. Il potenziamento ha la precedenza. F5 lo attiva o disattiva globalmente e puoi regolarlo per nemico. Alcuni boss richiedono più colpi."
          ],
          [
            "Impatti e smembramenti",
            "Un colpo alla testa può lasciare scoperta la ferita al collo. I colpi acidi letali hanno effetti specifici su testa e gambe. Le gambe recise restano a terra e gli zombi che strisciano possono lasciare tracce. F6 cambia gli effetti visivi senza alterare i danni. La decapitazione causata da un attacco letale degli Hunter si disattiva a parte."
          ],
          [
            "Salute dei nemici e danni",
            "In Accessibilità puoi mostrare la salute dei nemici sempre o per circa tre secondi dopo un colpo. Salute e danni numerici sono disattivati all’inizio. Attivando la salute compaiono entrambi e poi puoi regolarli separatamente."
          ]
        ]
      },
      {
        "title": "Speedrun e allenamento",
        "items": [
          [
            "Cronometro LiveSplit integrato",
            "Con livesplit-core puoi seguire tempo di gioco, tempo reale, tempo di allenamento e intertempi automatici. Scegli il pannello compatto o completo, una finestra separata per la cattura video o entrambi. Nascondere il pannello non ferma il cronometro. Dividi il percorso per capitoli, boss o stanze. Sono disponibili anche percorsi per coltello, lanciarazzi e grado S. Il percorso personalizzato in personal/route.txt vale dalla prossima partita."
          ],
          [
            "Invincibilità, protezione della salute e munizioni infinite",
            "L’invincibilità ha la precedenza. La protezione della salute mantiene le reazioni ai colpi. A salute piena blocca il veleno. Le soglie di 30 HP e 1 HP permettono cure e avvelenamento, ma i danni normali non fanno scendere sotto la soglia scelta. Tutte e tre le opzioni proteggono dalla morte istantanea. Le munizioni infinite si attivano a parte."
          ],
          [
            "Modificare l’inventario",
            "Quando controlli il personaggio, cerca armi, munizioni, cure o oggetti chiave per categoria. Sostituisci gli oggetti, regola le quantità e applica. Uscendo perdi le modifiche non applicate. Gli oggetti grandi richiedono due spazi liberi. Aggiungere un oggetto chiave non attiva eventi né amplia l’inventario."
          ],
          [
            "Spostarsi fra le stanze",
            "Scegli zona, stanza, variante e ingresso originale. Puoi vedere un’anteprima delle stanze adiacenti. Conservi personaggio e progressi, ma cambiare capitolo può alterare gli eventi. Dopo uno spostamento diretto o una modifica applicata all’inventario, la partita conta come allenamento senza risultati né ricompense. Il salvataggio automatico mantiene le sue impostazioni. Salva prima in uno slot separato."
          ]
        ]
      },
      {
        "title": "Personaggi ed extra delle altre edizioni",
        "items": [
          [
            "Cambiare aspetto",
            "Personalizza separatamente il protagonista e gli altri personaggi. Claire, Claire in tuta da corsa, Chris, Steve e Wesker possono usare le proprie animazioni e voci. Gli altri modelli giocabili mantengono quelle del personaggio della storia. Inventario e trama restano invariati. Per alcuni personaggi puoi scegliere se indossare la giacca."
          ],
          [
            "Nove aspetti dalla versione Wii",
            "Importa l’immagine RVZ americana di The Darkside Chronicles, SBDE08 Rev 0. Claire, Chris e Steve hanno due abiti ciascuno. Si aggiungono Alfred, Alexia in abito da sera e Alexia nella prima forma. La scelta nel launcher vale per la sessione. Salvala nel gioco per mantenerla."
          ],
          [
            "Prima edizione americana per Dreamcast",
            "Il disco 1 aggiunge l’acconciatura e i ritratti originali di Steve, le foto di Wesker in Battaglia e le immagini dei risultati. Installa dc-hd per le foto in HD. Il disco 2 ripristina il duello originale fra Wesker e Alexia e il passaggio al combattimento. Tieni il CUE di ogni disco e le tre tracce BIN nella stessa cartella. In assenza dei dati si usano quelli PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personalizzare i comandi",
        "Comandi classici",
        "Comandi moderni"
      ],
      [
        "Mira",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Mira + attacco",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Ricarica",
        "R",
        "R"
      ],
      [
        "Esamina",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Corri",
        "V",
        "Shift"
      ],
      [
        "Mira + spalla",
        "—",
        "Shift"
      ],
      [
        "Mira + tipo di fuoco",
        "B",
        "B"
      ],
      [
        "Mira + ottica",
        "—",
        "MMB / V"
      ],
      [
        "Mira + bersaglio",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Torcia",
        "—",
        "T"
      ],
      [
        "Inventario",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mappa",
        "Tab / I",
        "M"
      ],
      [
        "Opzioni / pausa",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Salta scena",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Salta porta",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Nei comandi, scegli stile e dispositivo. Seleziona un'azione e uno dei tre spazi. Conferma e premi il nuovo tasto. Premi di nuovo lo stesso tasto per cancellarlo. Salva per applicare.",
    "label": "Guida al gioco"
  },
  "pl": {
    "heading": "Od amerykańskiej wersji na PS2 do natywnej wersji na Windows",
    "intro": "Stała kamera czy celowanie zza ramienia? Maszyna do pisania czy zapis przy wejściu do pomieszczenia? Poznaj możliwości wersji v1.0.53. Podane skróty są domyślne. Po zmianie sterowania kieruj się podpowiedziami w grze. Niektóre opisy zdradzają szczegóły dotyczące przeciwników i fabuły.",
    "sections": [
      {
        "title": "Obraz i dźwięk",
        "items": [
          [
            "Rozdzielczość i proporcje",
            "Ustaw osobno rozmiar okna i rozdzielczość renderowania. Dostępny jest pełny ekran bez ramek, ustawienia od 480p do 4K i własne wymiary. Zachowaj 4:3 lub zainstaluj pakiety ui i textures dla 16:9. Część stałych ujęć dostosowano do szerokiego ekranu. Bez wymaganych zasobów gra wraca do 4:3. Wybierz limit 30–240 FPS lub wyłącz go. Logika gry działa z częstotliwością 30 aktualizacji na sekundę."
          ],
          [
            "Światło, mgła i cienie",
            "Redukcja mgły zależy od ujęcia, a w widoku zza ramienia od średniej dla pomieszczenia. Wyłącz ją, by przywrócić pierwotną gęstość. Ulepszone oświetlenie uwzględnia do 3, 4, 6 lub 8 lokalnych źródeł światła naraz. Wybierz miękkie cienie odwzorowujące sylwetki postaci lub oryginalne cienie. Latarkę włączasz niezależnie."
          ],
          [
            "Jakość grafiki i kolory",
            "Domyślnie gra korzysta z Direct3D 11. Obsługuje filtrowanie tekstur, w tym anizotropowe, a także MSAA, FXAA, TAA i FSR 1. DLSS, DLAA i XeSS wymagają zgodnego sprzętu, sterowników i bibliotek. Wyłącz MSAA przy czasowym wygładzaniu krawędzi. Dostosuj ekspozycję, ciemne partie obrazu, kontrast, nasycenie, wyostrzenie i jasność interfejsu lub przywróć oryginalne kolory."
          ],
          [
            "Filmy HD i menu",
            "Pakiet movies zawiera filmy w 1080p przy około 59,94 kl./s, z zachowaniem proporcji i synchronizacji z oryginalnym dźwiękiem. Gdy brakuje wersji HD, gra odtwarza film z płyty. Pakiet ui odświeża menu, grafiki przedmiotów i interfejs. Pakiet audio dodaje japońską zapowiedź tytułu. Dźwięk może być stereo lub mono."
          ],
          [
            "Otoczenie i postacie HD",
            "Pakiet niezależny od interfejsu HD i panoramicznych teł. Zarezerwuj co najmniej 6 GiB dodatkowego miejsca i przełączaj tymczasowo tekstury oryginalne i HD klawiszem F11."
          ],
          [
            "Odtwarzacz muzyki",
            "Dodawaj utwory do ulubionych, przeciągaj suwakiem lub używaj strzałek w lewo i w prawo, by przewijać o dziesięć sekund. Możesz odtwarzać listę w pętli i w tle, a niektóre utwory mają zsynchronizowane teksty."
          ]
        ]
      },
      {
        "title": "Kamera i sterowanie",
        "items": [
          [
            "Tryb klasyczny i nowoczesny",
            "W kampanii przełączaj widok klawiszem F10. W trybie klasycznym lewy drążek i klawisze 8, 5, 4 i 6 na klawiaturze numerycznej pozwalają poruszać się względem ekranu. Krzyżak i WASD zachowują oryginalne sterowanie. W nowoczesnym poruszaj się za pomocą WASD lub lewej gałki, a kamerę obracaj myszą lub prawą gałką. Przytrzymaj prawy przycisk myszy, by celować, i strzelaj lewym. Na padzie użyj LT/RT lub L2/R2. Zmień ramię podczas celowania, gdy widok przesłania ściana. Luneta MR-7 ma regulowane powiększenie."
          ],
          [
            "Szybki wybór broni i eksploracja",
            "W trybie nowoczesnym naciśnij 1–4 lub kierunek na krzyżaku, by zmienić broń. Przytrzymaj, by zmienić przypisanie. Wybór pustego pola chowa broń. R przeładowuje, T przełącza latarkę. Przy terminalach wpisuj litery i cyfry z klawiatury. Backspace usuwa znak, Enter zatwierdza, Esc kończy pracę."
          ],
          [
            "Kontrolery i przypisanie przycisków",
            "Każdy tryb ma własne ustawienia klawiatury, myszy i kontrolera. Jednej akcji przypiszesz do trzech przycisków. Ustaw czułość myszy, martwe strefy, progi spustów i bieg po naciśnięciu lub przytrzymaniu. Gra obsługuje wibracje i ikony przycisków. Gdy Windows rozpozna kontroler DualSense z PS5, w trybie nowoczesnym opór spustów przy celowaniu i strzelaniu zależy od broni. Adaptacyjne spusty możesz wyłączyć niezależnie od wibracji. Kamera znad ramienia zbliża się przy ścianach i może zmienić stronę podczas celowania w ciasnych przejściach. Wybierz kontroler i odwróć każdą oś myszy oraz drążków osobno."
          ],
          [
            "Język i napisy",
            "Instalator, program uruchamiający i gra obsługują 18 języków i mogą korzystać z języka systemu Windows. Język gry ustawisz też osobno. Zainstaluj pakiet text z tłumaczeniami i napisami. W trybie automatycznym dostępne napisy pojawiają się we wszystkich językach poza angielskim. Możesz je też włączyć lub wyłączyć ręcznie."
          ]
        ]
      },
      {
        "title": "Zapisy i tempo gry",
        "items": [
          [
            "Maszyny do pisania i zapis przy wejściu",
            "Maszyny do pisania nadal zużywają taśmy. W kampanii możesz też włączyć nowoczesne zapisy bez taśm. Wczytanie przywraca stan z chwili wejścia do pomieszczenia. Nawet po zapisaniu gry po walce trzeba ponownie pokonać przeciwników i zebrać przedmioty w tym pomieszczeniu."
          ],
          [
            "Zapisy ręczne i automatyczne",
            "Prawy Alt + 1–7 w górnym rzędzie zapisuje grę, prawy Ctrl + 0–9 wczytuje. Zmieniaj slot minusem i plusem. F7 zapisuje w wybranym slocie, F8 wczytuje. Automatyczne zapisy zajmują kolejno sloty 8, 9 i 0. Po ich zapełnieniu najnowszy zapis zawsze trafia do 0. Domyślnie nie można ich ręcznie nadpisać."
          ],
          [
            "Drzwi, schody i przerywniki",
            "F4 pozwala oglądać animacje drzwi i schodów w całości, pomijać je ręcznie jak w ustawieniu domyślnym lub automatycznie. Możesz również pominąć intro i automatycznie pomijać przerywniki. Sceny bez opcji pominięcia zostaną przyspieszone do chwili, gdy gra znów wymaga twojej reakcji."
          ],
          [
            "Nowoczesne zapisy i historia",
            "Podczas sterowania postacią naciśnij F2 albo wstrzymaj grę i wybierz Sesja → Wczytaj nowoczesny zapis. Szukaj po nazwie lub numerze pomieszczenia albo treści notatki. Porównaj miniatury, czas gry i lokalny czas zapisu lub filtruj według sesji i wersji. Aby przejść przez drzwi ponownie, dodaj do ulubionych zapis z poprzedniego pomieszczenia."
          ]
        ]
      },
      {
        "title": "Wyzwania i walka",
        "items": [
          [
            "Wysoki poziom trudności",
            "Rozpoczynając nową grę, wybierz poziom trudny. W porównaniu z normalnym początkowe zdrowie zombie wzrasta około 1,7 raza, a niektóre ataki kontaktowe zadają około 20% więcej obrażeń. Zmiany zależą od przeciwnika i bossa. Zatrucie, śmierć wynikająca z fabuły i specjalne warunki dobicia zachowują własne zasady."
          ],
          [
            "Tryb walki i Najemnicy",
            "W trybie walki eliminuj przeciwników z perspektywy pierwszej osoby lub w klasycznym albo nowoczesnym widoku trzecioosobowym. Każdy wariant ma osobny pomiar czasu. W wersji 1.0.53 wybranie trybu Najemnicy odtwarza tylko sygnał dźwiękowy."
          ],
          [
            "Losowe trafienia w głowę",
            "Każdy pocisk trafiający w zombie lub psa zombie ma osobną szansę na trafienie w głowę. Przy wyłączonym wzmocnieniu pistoletów szansa dla broni Claire wynosi 5%, a po modyfikacji 10%. Dla Chrisa to 7% i 15%, dla M-100P 8%. Wzmocnienie ma pierwszeństwo. F5 przełącza je globalnie, a ustawienia pozwalają wybrać typy wrogów. Niektórzy bossowie wymagają kilku trafień."
          ],
          [
            "Efekty trafień i utraty kończyn",
            "Po trafieniu w głowę może być widoczna rana szyi. Śmiertelne trafienia kwasem mają osobne efekty dla głowy i nóg. Oderwane nogi zostają na ziemi, a pełzające zombie mogą pozostawiać ślady. F6 przełącza efekty bez zmiany obrażeń. Ścięcie głowy po śmiertelnym ataku Łowcy można wyłączyć osobno."
          ],
          [
            "Zdrowie wrogów i obrażenia",
            "W opcjach dostępności możesz wyświetlać zdrowie wroga stale lub przez około trzy sekundy po trafieniu. Zdrowie i liczby obrażeń są domyślnie ukryte. Włączenie zdrowia pokazuje oba wskaźniki, które potem można ustawiać oddzielnie."
          ]
        ]
      },
      {
        "title": "Speedrun i trening",
        "items": [
          [
            "Wbudowany licznik LiveSplit",
            "Dzięki livesplit-core sprawdzisz czas gry, czas rzeczywisty, czas treningu i automatyczne międzyczasy. Wybierz mały lub pełny panel, oddzielne okno do nagrywania albo oba naraz. Ukrycie panelu nie zatrzymuje licznika. Podziel trasę według rozdziałów, bossów lub pomieszczeń. Dostępne są też trasy z nożem, wyrzutnią rakiet i na rangę S. Własna trasa w personal/route.txt obowiązuje od następnej rozgrywki."
          ],
          [
            "Niezniszczalność, ochrona zdrowia i nieskończona amunicja",
            "Niezniszczalność ma pierwszeństwo przed ochroną zdrowia. Ochrona zachowuje reakcje na trafienia. Pełne zdrowie zapobiega zatruciu. Progi 30 HP i 1 HP pozwalają na zatrucie i leczenie, ale zwykłe obrażenia nie obniżą zdrowia poniżej progu. Wszystkie trzy opcje chronią przed natychmiastową śmiercią. Nieskończoną amunicję włączysz osobno."
          ],
          [
            "Edycja ekwipunku",
            "Gdy sterujesz postacią, wyszukaj broń, amunicję, środki lecznicze lub przedmioty kluczowe według kategorii. Wymień przedmioty, ustaw ilości i zastosuj zmiany. Wyjście odrzuca niezatwierdzone zmiany. Duże przedmioty wymagają dwóch pustych pól. Dodanie przedmiotu kluczowego nie wywołuje zdarzeń ani nie powiększa ekwipunku."
          ],
          [
            "Przenoszenie między pomieszczeniami",
            "Wybierz obszar, pomieszczenie, wariant i oryginalne wejście. Możesz podejrzeć sąsiednie pomieszczenia. Postać i postęp fabuły zostają zachowane, ale zmiana rozdziału może wpłynąć na zdarzenia. Po przeniesieniu lub zatwierdzeniu edycji ekwipunku trwa trening bez wyników i nagród. Automatyczny zapis działa zgodnie z ustawieniami. Wcześniej zapisz grę osobno."
          ]
        ]
      },
      {
        "title": "Postacie i dodatki z innych wydań",
        "items": [
          [
            "Zmiana wyglądu",
            "Zmieniaj osobno wygląd postaci grywalnej i pozostałych bohaterów. Claire, Claire w stroju wyścigowym, Chris, Steve i Wesker mogą używać własnych animacji i głosów. Inne modele gracza zachowują animacje i głos bohatera danej części historii. Ekwipunek i fabuła pozostają bez zmian. Niektórym postaciom można zdjąć kurtkę."
          ],
          [
            "Dziewięć wariantów z Wii",
            "Zaimportuj obraz RVZ amerykańskiej wersji The Darkside Chronicles, SBDE08 Rev 0. Claire, Chris i Steve mają po dwa stroje. Do tego dochodzą Alfred, Alexia w sukni i jej pierwsza forma. Wybór w programie uruchamiającym dotyczy jednej sesji. Zapisz go w grze, aby go zachować."
          ],
          [
            "Pierwsze amerykańskie wydanie na Dreamcasta",
            "Płyta 1 dodaje pierwotną fryzurę i portrety Steve’a oraz zdjęcia Weskera z trybu walki i ekranu wyników. Pakiet dc-hd dodaje zdjęcia HD. Płyta 2 przywraca pierwotny pojedynek Weskera z Alexią i przejście do walki. Plik CUE i trzy ścieżki BIN każdej płyty umieść w tym samym folderze. Przy braku danych gra korzysta z wersji na PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Dostosuj sterowanie",
        "Sterowanie klasyczne",
        "Sterowanie nowoczesne"
      ],
      [
        "Celowanie",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Celuj + atak",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Przeładuj",
        "R",
        "R"
      ],
      [
        "Zbadaj",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Bieg",
        "V",
        "Shift"
      ],
      [
        "Celuj + ramię",
        "—",
        "Shift"
      ],
      [
        "Celuj + tryb ognia",
        "B",
        "B"
      ],
      [
        "Celuj + luneta",
        "—",
        "MMB / V"
      ],
      [
        "Celuj + zmień cel",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Latarka",
        "—",
        "T"
      ],
      [
        "Ekwipunek",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Opcje / pauza",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Pomiń scenę",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Pomiń drzwi",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "W ustawieniach sterowania wybierz tryb i urządzenie. Wybierz czynność i jedno z trzech pól. Potwierdź i naciśnij nowy przycisk. Ponowne przypisanie tego samego przycisku czyści pole. Zapisz zmiany, aby je zastosować.",
    "label": "Poradnik gracza"
  },
  "pt-BR": {
    "heading": "Da edição americana de PS2 à versão nativa para Windows",
    "intro": "Das câmeras fixas à mira sobre o ombro, da máquina de escrever aos pontos de salvamento na entrada das salas. Conheça as opções da v1.0.53. Os atalhos são os da configuração padrão. Se você os alterou, siga os ícones do jogo. Alguns tópicos revelam detalhes de inimigos e cenas da história.",
    "sections": [
      {
        "title": "Imagem e som",
        "items": [
          [
            "Resolução e formato da tela",
            "Ajuste separadamente o tamanho da janela e a resolução de renderização. Escolha entre 480p e 4K, defina um tamanho personalizado ou use tela cheia sem bordas. Jogue em 4:3 ou instale ui e textures para ativar o formato 16:9. Algumas câmeras fixas têm enquadramento próprio para tela ampla. Se faltarem recursos, o jogo volta a 4:3. A taxa de quadros pode ficar livre ou limitada a 30–240 FPS. A lógica do jogo roda a 30 atualizações por segundo."
          ],
          [
            "Iluminação, neblina e sombras",
            "A redução da neblina varia conforme a câmera fixa. A visão sobre o ombro usa a média da sala. Desative a opção para restaurar a densidade original. Com a iluminação aprimorada, as luminárias iluminam o ambiente ao redor. Há quatro opções de qualidade, com até 3, 4, 6 ou 8 luzes locais simultâneas. Escolha entre sombras suaves que acompanham a silhueta dos personagens e as originais. A lanterna funciona à parte."
          ],
          [
            "Gráficos e cores",
            "O jogo usa Direct3D 11 por padrão. Há filtragem de texturas, inclusive anisotrópica, MSAA, FXAA, TAA e FSR 1. DLSS, DLAA e XeSS exigem hardware, drivers e bibliotecas compatíveis. Desative o MSAA para usar antialiasing temporal. Ajuste exposição, sombras, contraste, saturação, nitidez e brilho da interface ou restaure as cores originais."
          ],
          [
            "Vídeos e menus em HD",
            "O pacote movies traz cenas em 1080p a cerca de 59,94 FPS, na proporção original e em sincronia com o áudio do disco. Se faltar um vídeo em HD, o jogo usa o do disco. O pacote ui atualiza os menus, os ícones dos itens e as texturas da interface. Com o pacote audio, você pode ouvir a voz japonesa na tela de título. Escolha entre som estéreo e mono."
          ],
          [
            "Cenários e personagens em HD",
            "Independente da interface HD e dos fundos em tela ampla. Reserve pelo menos mais 6 GiB e pressione F11 para alternar temporariamente entre as texturas originais e as HD."
          ],
          [
            "Reprodutor de música",
            "Salve suas favoritas no reprodutor, arraste a barra de progresso ou use as setas para a esquerda e a direita para pular dez segundos. Você pode repetir a lista e ouvir em segundo plano, com letras sincronizadas em algumas faixas."
          ]
        ]
      },
      {
        "title": "Câmera e controles",
        "items": [
          [
            "Clássico e moderno",
            "Pressione F10 no modo história para alternar. No modo clássico, use o analógico esquerdo ou as teclas 8, 5, 4 e 6 do teclado numérico para seguir as direções da tela. O direcional e WASD mantêm os controles originais. No moderno, movimente-se com WASD ou o analógico esquerdo e gire a câmera com o mouse ou o analógico direito. Segure o botão direito para mirar e atire com o esquerdo. No controle, use LT/RT ou L2/R2. Ao mirar, troque de ombro para enxergar melhor nas esquinas. A mira do MR-7 tem zoom."
          ],
          [
            "Atalhos de armas e exploração",
            "No modo moderno, toque em 1–4 ou no direcional para trocar de arma. Segure o botão para editar os atalhos. Escolha um espaço vazio para desequipar a arma. R recarrega e T liga ou desliga a lanterna. Nos terminais, digite letras e números diretamente. Use Backspace para apagar, Enter para confirmar e Esc para sair."
          ],
          [
            "Controle e remapeamento de botões",
            "Cada modo salva seus próprios ajustes de teclado, mouse e controle. Atribua até três comandos a cada ação. Ajuste a sensibilidade do mouse, a zona morta dos analógicos e o limite de ativação dos gatilhos. Para correr, escolha entre apertar uma vez ou segurar o botão. Há vibração e ícones dos botões. Quando o Windows reconhece um DualSense de PS5 compatível, a resistência dos gatilhos ao mirar e atirar varia conforme a arma no modo moderno. É possível desligá-la sem perder a vibração. A câmera sobre o ombro se aproxima junto às paredes e pode trocar de lado ao mirar em corredores estreitos. Escolha o controle e inverta cada eixo do mouse e dos analógicos separadamente."
          ],
          [
            "Idiomas e legendas",
            "O instalador, o inicializador e o jogo oferecem 18 idiomas e podem seguir o idioma do Windows. Você pode escolher o idioma do jogo separadamente. Instale o pacote text para obter as traduções e legendas. No automático, as legendas ficam ocultas em inglês e aparecem nos demais idiomas quando disponíveis. Também é possível ativá-las ou desativá-las manualmente."
          ]
        ]
      },
      {
        "title": "Salvamento e ritmo de jogo",
        "items": [
          [
            "Máquinas de escrever e pontos de entrada",
            "A máquina de escrever ainda consome fitas de tinta. Na história, ative o salvamento moderno para salvar sem gastar fitas. Ao carregar, você volta ao momento em que entrou na sala. Mesmo que salve após o combate, terá que repeti-lo e pegar os itens de novo."
          ],
          [
            "Salvamento manual e automático",
            "Salve com Alt direito e 1–7 na fileira superior do teclado. Carregue com Ctrl direito e 0–9. Troque de espaço com − e +. F7 salva no espaço selecionado e F8 carrega o jogo salvo nele. O salvamento automático ocupa os espaços 8, 9 e 0 nessa ordem. Depois que todos são preenchidos, o 0 sempre guarda o registro mais recente. Por padrão, não é possível sobrescrevê-los manualmente."
          ],
          [
            "Portas, escadas e cenas",
            "Use F4 para alternar entre ver as animações completas, pulá-las manualmente (padrão) ou pulá-las automaticamente. Você também pode pular a abertura ou as cenas da história. As sequências que não podem ser puladas são aceleradas até exigirem sua intervenção."
          ],
          [
            "Salvamento moderno e histórico",
            "Pressione F2 enquanto controla o personagem ou pause o jogo e escolha Sessão → Carregar salvamento moderno. Busque pelo nome ou número da sala ou por uma nota. Compare as miniaturas, o tempo de jogo e o horário local ou filtre por sessão e versão. Para atravessar uma porta de novo, adicione aos favoritos o salvamento da sala de origem."
          ]
        ]
      },
      {
        "title": "Desafios e combate",
        "items": [
          [
            "Dificuldade Difícil",
            "Escolha Difícil ao iniciar um novo jogo. Em relação ao modo Normal, os zumbis começam com cerca de 1,7 vez a vida habitual e alguns ataques de contato causam cerca de 20% a mais de dano. Os ajustes variam por inimigo e chefe. O envenenamento, as mortes instantâneas previstas na história e os golpes finais especiais mantêm suas próprias regras."
          ],
          [
            "Modo Batalha e Os Mercenários",
            "Na Batalha, elimine os inimigos de cada sala em primeira pessoa ou em terceira pessoa com a câmera clássica ou moderna. Cada variante tem seu próprio cronômetro. Na v1.0.53, selecionar Os Mercenários apenas emite um aviso sonoro e não permite entrar."
          ],
          [
            "Armas de fogo e tiros críticos na cabeça",
            "Cada bala que acerta um zumbi ou cão zumbi pode resultar em um tiro crítico. Com a assistência de pistola desligada, a chance é de 5% para a pistola da Claire e 10% após a modificação. A do Chris passa de 7% para 15%. As M-100P têm 8%. A assistência tem prioridade sobre o sorteio. F5 ativa ou desativa a opção geral. Também há ajustes por inimigo. Alguns chefes exigem vários acertos."
          ],
          [
            "Impactos e desmembramento",
            "Os tiros na cabeça podem expor o ferimento no pescoço. Mortes por granadas de ácido têm efeitos próprios na cabeça e nas pernas. Pernas decepadas ficam no chão e os zumbis podem deixar rastros ao se arrastar. F6 alterna esses efeitos visuais sem mudar o dano. A decapitação por um ataque fatal de um Hunter pode ser desativada separadamente."
          ],
          [
            "Vida dos inimigos e dano",
            "Em Acessibilidade, exiba a vida dos inimigos sempre ou por cerca de três segundos após um acerto. A vida e os números de dano ficam ocultos por padrão. Ao ativar a vida, os dois aparecem e depois podem ser ajustados separadamente."
          ]
        ]
      },
      {
        "title": "Speedruns e treino",
        "items": [
          [
            "Cronômetro LiveSplit integrado",
            "Com livesplit-core, acompanhe o tempo de jogo, o tempo real, o treino e as parciais automáticas. Use o painel compacto ou completo, uma janela de captura separada ou ambos. Ocultar o painel não pausa o relógio. Divida a rota por capítulos, chefes ou salas. Há rotas de faca, lança-foguetes e classificação S. A rota personalizada em personal/route.txt vale a partir da próxima partida."
          ],
          [
            "Invencibilidade, proteção de vida e munição infinita",
            "A invencibilidade tem prioridade. Os três níveis de proteção preservam as reações aos golpes e evitam a morte instantânea. A vida máxima bloqueia o envenenamento. Com o mínimo de 30 HP ou 1 HP, o dano normal não reduz sua vida abaixo desse valor, mas você ainda pode sofrer envenenamento e se curar. Ative a munição infinita à parte."
          ],
          [
            "Editor de inventário",
            "Quando estiver no controle do personagem, procure armas, munição, remédios ou itens-chave por categoria. Substitua itens e ajuste quantidades. Confirme as alterações antes de sair para não as perder. Itens duplos exigem dois espaços livres. Adicionar itens da história não ativa eventos nem aumenta a capacidade do inventário."
          ],
          [
            "Teletransporte entre salas",
            "Escolha a área, a sala, a variante da cena e a entrada original. É possível pré-visualizar salas vizinhas. Você mantém o personagem e o progresso, mas mudar de capítulo pode afetar eventos. Aplicar alterações ao inventário ou se teletransportar transforma a partida em treino, sem recordes nem recompensas. O salvamento automático segue sua configuração. Salve em outro espaço antes."
          ]
        ]
      },
      {
        "title": "Personagens e extras de outras edições",
        "items": [
          [
            "Troca de aparência",
            "Personalize separadamente o personagem jogável e os demais. Claire, Claire com roupa de corrida, Chris, Steve e Wesker podem usar suas próprias vozes e animações. Os demais modelos jogáveis mantêm as do protagonista da história. O inventário e o progresso continuam os mesmos. Alguns personagens podem colocar ou tirar a jaqueta."
          ],
          [
            "Nove visuais do Wii",
            "Importe o RVZ americano de The Darkside Chronicles (SBDE08 Rev 0). Claire, Chris e Steve têm dois visuais cada. Há ainda Alfred, Alexia de vestido e a primeira transformação de Alexia. A escolha no inicializador vale apenas para essa sessão. Salve a preferência no jogo para mantê-la."
          ],
          [
            "Primeira edição americana do Dreamcast",
            "O disco 1 traz o penteado e os retratos originais de Steve, as fotos de Wesker na Batalha e a imagem de resultados. Instale dc-hd para ver as fotos em HD. O disco 2 recupera o confronto original entre Wesker e Alexia e a transição para o combate. Mantenha o CUE e as três faixas BIN de cada disco na mesma pasta. Se faltar algum recurso, o jogo usa o do PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personalize os controles",
        "Controles clássicos",
        "Controles modernos"
      ],
      [
        "Mirar",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Mira + ataque",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Recarregar",
        "R",
        "R"
      ],
      [
        "Examinar",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Correr",
        "V",
        "Shift"
      ],
      [
        "Mira + ombro",
        "—",
        "Shift"
      ],
      [
        "Mira + modo de tiro",
        "B",
        "B"
      ],
      [
        "Mira + luneta",
        "—",
        "MMB / V"
      ],
      [
        "Mira + alvo",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Lanterna",
        "—",
        "T"
      ],
      [
        "Inventário",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Opções / pausa",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Pular cena",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Pular porta",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Escolha o estilo e o dispositivo. Selecione uma ação e um dos três espaços. Confirme e aperte a nova tecla. Repita a mesma tecla para limpar o espaço. Salve para aplicar.",
    "label": "Guia do jogador"
  },
  "pt-PT": {
    "heading": "Da edição americana da PS2 à versão nativa para Windows",
    "intro": "Das câmaras fixas à pontaria sobre o ombro, da máquina de escrever aos registos de entrada nas salas. Descobre o que muda na v1.0.53. Indicamos os atalhos predefinidos. Se os alteraste, segue as indicações do jogo. Alguns tópicos revelam pormenores sobre inimigos e cenas da história.",
    "sections": [
      {
        "title": "Imagem e som",
        "items": [
          [
            "Resolução e formato do ecrã",
            "Ajusta o tamanho da janela e a resolução de renderização em separado. Há opções de 480p a 4K, dimensões à medida e ecrã inteiro sem margens. Mantém o formato 4:3 ou instala ui e textures para jogar em 16:9. Alguns planos foram reenquadrados para ecrãs panorâmicos. Se faltarem recursos, o jogo volta a 4:3. Podes limitar a apresentação a 30–240 FPS ou deixá-la sem limite. A lógica do jogo avança 30 vezes por segundo."
          ],
          [
            "Iluminação, nevoeiro e sombras",
            "A redução do nevoeiro varia consoante a câmara fixa. A perspetiva sobre o ombro usa a média da sala. Desativa a opção para repores a densidade original. Com a iluminação melhorada, os candeeiros iluminam a área em redor. Os quatro níveis permitem até 3, 4, 6 ou 8 luzes locais em simultâneo. Escolhe sombras suaves com a silhueta das personagens ou as sombras originais. A lanterna funciona em separado."
          ],
          [
            "Gráficos e cor",
            "O jogo usa Direct3D 11 por predefinição. Suporta filtragem de texturas, incluindo anisotrópica, MSAA, FXAA, TAA e FSR 1. DLSS, DLAA e XeSS exigem hardware, controladores e bibliotecas compatíveis. Desliga o MSAA para usares antialiasing temporal. Ajusta a exposição, as zonas escuras, o contraste, a saturação, a nitidez e o brilho da interface ou repõe as cores originais."
          ],
          [
            "Vídeos e menus em HD",
            "O pacote movies inclui sequências em 1080p a cerca de 59,94 FPS, no formato original e sincronizadas com o som do disco. Se faltar o vídeo em HD, é reproduzido o do disco. O pacote ui renova menus, ícones de objetos e texturas da interface. O pacote audio permite ouvir a voz japonesa no ecrã de título. Escolhe som estéreo ou mono."
          ],
          [
            "Cenários e personagens em HD",
            "Independente da interface HD e dos fundos panorâmicos. Reserva pelo menos mais 6 GiB e prime F11 para alternar temporariamente entre as texturas originais e as HD."
          ],
          [
            "Leitor de música",
            "Guarda os teus favoritos no leitor de música, arrasta a barra de progresso ou usa as setas para a esquerda e para a direita para saltar dez segundos. Podes repetir a lista e ouvir em segundo plano, com letras sincronizadas em algumas faixas."
          ]
        ]
      },
      {
        "title": "Câmara e controlos",
        "items": [
          [
            "Clássico e moderno",
            "Prime F10 no modo história para alternar. No modo clássico, usa o manípulo esquerdo ou as teclas 8, 5, 4 e 6 do teclado numérico para te moveres segundo as direções do ecrã. Os botões direcionais e WASD mantêm os controlos originais. No moderno, usa WASD ou o manípulo esquerdo para te moveres e o rato ou o manípulo direito para rodares a câmara. Mantém o botão direito premido para apontar e dispara com o esquerdo. No comando, usa LT/RT ou L2/R2. Troca de ombro ao apontar para veres melhor nas esquinas. A mira da MR-7 tem zoom."
          ],
          [
            "Acesso rápido às armas e exploração",
            "No modo moderno, prime 1–4 ou os botões direcionais para trocares de arma. Mantém o botão premido para editares os atalhos. Escolhe um espaço vazio para guardares a arma. R recarrega e T liga ou desliga a lanterna. Nos terminais, escreve letras e números diretamente. Usa Backspace para apagar, Enter para confirmar e Esc para sair."
          ],
          [
            "Comando e atribuição de botões",
            "Cada modo guarda definições próprias para teclado, rato e comando. Atribui até três teclas ou botões a cada ação. Ajusta a sensibilidade do rato, a zona morta dos manípulos e o limiar dos gatilhos. Escolhe se preferes premir uma vez ou manter o botão premido para correr. Há vibração e ícones dos botões. Se o Windows detetar um DualSense da PS5 compatível, no modo moderno a resistência dos gatilhos ao apontar e disparar varia com a arma. Podes desligá-la sem perder a vibração. A câmara sobre o ombro aproxima-se junto às paredes e pode mudar de lado ao apontar em corredores estreitos. Escolhe o comando e inverte cada eixo do rato e dos manípulos separadamente."
          ],
          [
            "Idiomas e legendas",
            "O instalador, o iniciador e o jogo suportam 18 idiomas e podem seguir o idioma do Windows. Podes escolher o idioma do jogo à parte. Instala o pacote text para obteres as traduções e as legendas. No modo automático, as legendas ficam ocultas em inglês e aparecem nos outros idiomas quando disponíveis. Também podes ligá-las ou desligá-las."
          ]
        ]
      },
      {
        "title": "Progresso e ritmo de jogo",
        "items": [
          [
            "Máquinas de escrever e registos de entrada",
            "As máquinas de escrever continuam a gastar fitas de tinta. Na história, podes ativar o sistema moderno para guardar sem gastar fitas. Ao carregares o jogo, regressas ao momento em que entraste na sala. Mesmo que guardes depois do combate, terás de o repetir e voltar a apanhar os objetos."
          ],
          [
            "Gravação manual e automática",
            "Guarda com Alt direito e 1–7 na fila superior do teclado. Carrega com Ctrl direito e 0–9. Muda de espaço com − e +. F7 guarda no espaço selecionado e F8 carrega-o. A gravação automática ocupa os espaços 8, 9 e 0 por esta ordem. Quando se enchem, o 0 conserva sempre a gravação mais recente. Por predefinição, não podes substituí-las manualmente."
          ],
          [
            "Portas, escadas e cenas",
            "Com F4 podes ver as animações completas, saltá-las manualmente (predefinição) ou ignorá-las automaticamente. Podes ainda saltar a introdução ou ignorar as cenas da história. As sequências que não permitem saltar avançam depressa até ser necessária a tua intervenção."
          ],
          [
            "Gravações modernas e histórico",
            "Prime F2 enquanto controlas a personagem ou faz uma pausa e escolhe a opção de carregar uma gravação moderna em Sessão. Pesquisa pelo nome ou número da sala ou por uma nota. Compara as miniaturas, o tempo de jogo e a hora local ou filtra por sessão e versão. Para voltares a passar por uma porta, adiciona às favoritas a gravação da sala de onde saíste."
          ]
        ]
      },
      {
        "title": "Desafios e combate",
        "items": [
          [
            "Dificuldade Difícil",
            "Escolhe Difícil ao iniciar um novo jogo. Em relação ao modo Normal, os zombies começam com cerca de 1,7 vezes a vida habitual e alguns ataques de contacto causam mais 20 % de dano. Os ajustes variam por inimigo e chefe. O veneno, as mortes instantâneas previstas na história e os golpes finais especiais mantêm as suas regras."
          ],
          [
            "Modo Batalha e Os Mercenários",
            "Na Batalha, elimina os inimigos de cada sala na primeira pessoa ou na terceira pessoa com câmara clássica ou moderna. Cada variante tem o seu cronómetro. Na v1.0.53, selecionar Os Mercenários apenas emite um aviso sonoro e não permite entrar."
          ],
          [
            "Armas de fogo e tiros críticos na cabeça",
            "Cada bala que atinge um zombie ou cão zombie pode causar um tiro crítico. Com a ajuda das pistolas desligada, a probabilidade é de 5 % para a pistola da Claire e 10 % depois de modificada. A do Chris passa de 7 % para 15 %. As M-100P têm 8 %. A ajuda tem prioridade sobre o cálculo aleatório. F5 liga ou desliga a opção geral. Há ainda ajustes por inimigo. Alguns chefes exigem vários impactos."
          ],
          [
            "Impactos e desmembramento",
            "Os tiros na cabeça podem expor a ferida no pescoço. As mortes por granadas de ácido têm efeitos próprios na cabeça e nas pernas. As pernas decepadas ficam no chão e os zombies podem deixar rastos ao rastejar. F6 alterna estes efeitos sem alterar o dano. Podes desligar à parte a decapitação provocada por um ataque fatal de um Hunter."
          ],
          [
            "Vida dos inimigos e dano",
            "Em Acessibilidade, mostra a vida dos inimigos sempre ou por cerca de três segundos após um acerto. A vida e os valores de dano estão ocultos por predefinição. Ao ativar a vida, ambos aparecem e depois podes ajustá-los em separado."
          ]
        ]
      },
      {
        "title": "Speedruns e treino",
        "items": [
          [
            "Cronómetro LiveSplit integrado",
            "Com livesplit-core podes acompanhar o tempo de jogo, o tempo real, o treino e os tempos parciais automáticos. Usa o painel compacto ou completo, uma janela própria para captura ou ambos. Ocultar o painel não para o cronómetro. Divide o percurso por capítulos, chefes ou salas. Há percursos de faca, lança-foguetes e classificação S. O percurso personalizado em personal/route.txt aplica-se à partida seguinte."
          ],
          [
            "Invencibilidade, proteção de vida e munições infinitas",
            "A invencibilidade tem prioridade. Os três níveis de proteção mantêm as reações aos golpes e impedem a morte instantânea. A vida máxima bloqueia o veneno. Com o mínimo de 30 HP ou 1 HP, o dano normal não te deixa abaixo desse valor, mas ainda podes sofrer envenenamento e receber tratamento. As munições infinitas ativam-se à parte."
          ],
          [
            "Editor de inventário",
            "Quando controlares a personagem, procura armas, munições, medicamentos ou objetos-chave por categoria. Substitui objetos e ajusta quantidades. Confirma as alterações antes de saíres para não as perderes. Os objetos duplos precisam de dois espaços livres. Adicionar objetos da história não desencadeia eventos nem aumenta a capacidade do inventário."
          ],
          [
            "Viagem entre salas",
            "Escolhe a zona, sala, variante da cena e entrada original. Podes pré-visualizar salas vizinhas. Manténs a personagem e o progresso, mas mudar de capítulo pode afetar os eventos. Aplicar alterações ao inventário ou saltar de sala passa a partida para treino, sem recordes nem recompensas. A gravação automática mantém as definições. Guarda primeiro noutro espaço."
          ]
        ]
      },
      {
        "title": "Personagens e extras de outras edições",
        "items": [
          [
            "Alterar a aparência",
            "Personaliza em separado a personagem jogável e as restantes. Claire, Claire com fato de corrida, Chris, Steve e Wesker podem usar as suas vozes e animações. Os restantes modelos jogáveis mantêm as da personagem da história. O inventário e o progresso não mudam. Algumas personagens podem vestir ou despir o casaco."
          ],
          [
            "Nove visuais da Wii",
            "Importa o RVZ da edição dos EUA de The Darkside Chronicles (SBDE08 Rev 0). Claire, Chris e Steve têm dois visuais cada. Há ainda Alfred, Alexia de vestido e a primeira transformação de Alexia. A escolha no iniciador vale apenas para essa sessão. Guarda-a no jogo para a manteres."
          ],
          [
            "Primeira edição dos EUA para a Dreamcast",
            "O disco 1 recupera o penteado e os retratos originais de Steve, as fotos de Wesker na Batalha e a imagem de resultados. Instala dc-hd para fotos em HD. O disco 2 recupera o confronto original entre Wesker e Alexia e a transição para o combate. Mantém o CUE e as três faixas BIN de cada disco na mesma pasta. Se faltar algum recurso, é usado o da PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Personalizar os controlos",
        "Controlos clássicos",
        "Controlos modernos"
      ],
      [
        "Mirar",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Mira + ataque",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Recarregar",
        "R",
        "R"
      ],
      [
        "Examinar",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Correr",
        "V",
        "Shift"
      ],
      [
        "Mira + ombro",
        "—",
        "Shift"
      ],
      [
        "Mira + modo de tiro",
        "B",
        "B"
      ],
      [
        "Mira + luneta",
        "—",
        "MMB / V"
      ],
      [
        "Mira + alvo",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Lanterna",
        "—",
        "T"
      ],
      [
        "Inventário",
        "Z / O",
        "Tab / O"
      ],
      [
        "Mapa",
        "Tab / I",
        "M"
      ],
      [
        "Opções / pausa",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Saltar cena",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Saltar porta",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Nos controlos, escolhe o estilo e o dispositivo. Seleciona uma ação e um dos três espaços. Confirma e prime a nova tecla. Repete a tecla para limpar a atribuição. Guarda para aplicar.",
    "label": "Guia do jogador"
  },
  "ru": {
    "heading": "От американской версии для PS2 к игре для Windows",
    "intro": "Что изменилось в v1.0.53 — от ракурсов камеры и прицеливания из-за плеча до сохранений при входе в комнату. Указаны стандартные клавиши. После переназначения сверяйтесь с подсказками в игре. Ниже упоминаются враги и отдельные сюжетные сцены.",
    "sections": [
      {
        "title": "Изображение и звук",
        "items": [
          [
            "Разрешение и формат экрана",
            "Размер окна и разрешение рендеринга настраиваются отдельно. Есть полноэкранный режим без рамки, варианты от 480p до 4K и ручной ввод размеров. Для 16:9 установите оба пакета, ui и textures. Часть фиксированных ракурсов адаптирована под широкий экран. Если ресурсов не хватает, игра использует 4:3. Кадровую частоту можно не ограничивать или задать предел в диапазоне 30–240 FPS. Логика игры обновляется 30 раз в секунду."
          ],
          [
            "Свет, туман и тени персонажей",
            "Для каждой фиксированной камеры степень ослабления тумана своя, а для вида из-за плеча берётся среднее по комнате. Отключите эту настройку, чтобы вернуть исходную плотность. Улучшенное освещение позволяет учитывать до 3, 4, 6 или 8 местных источников света одновременно. Выбирайте мягкие тени по силуэту персонажа или оригинальные тени. Фонарик включается отдельно."
          ],
          [
            "Качество графики и цвет",
            "По умолчанию используется Direct3D 11. Доступны фильтрация текстур, включая анизотропную, MSAA, FXAA, TAA и FSR 1. Для DLSS, DLAA и XeSS нужны совместимые видеокарта, драйвер и библиотеки. При временном сглаживании отключите MSAA. Можно менять экспозицию, яркость теней, контраст, насыщенность, резкость и яркость интерфейса или вернуть исходные цвета."
          ],
          [
            "Ролики и меню в HD",
            "Пакет movies содержит ролики в 1080p с частотой около 59,94 кадра/с. Сохраняются пропорции кадра и синхронизация с оригинальным звуком. Если HD-файла нет, воспроизводится ролик с диска. Пакет ui обновляет меню, изображения предметов и текстуры интерфейса, а audio добавляет японскую озвучку названия игры. Доступны стерео и моно."
          ],
          [
            "Окружение и персонажи в HD",
            "Пакет не зависит от HD-интерфейса и широкоформатных фонов. Оставьте ещё минимум 6 GiB и переключайтесь между исходными и HD-текстурами клавишей F11 до выхода из игры."
          ],
          [
            "Музыкальный плеер",
            "Добавляйте треки в избранное, перетаскивайте ползунок или перематывайте на десять секунд стрелками влево и вправо. Доступны повтор списка и фоновое воспроизведение, у некоторых песен есть синхронный текст."
          ]
        ]
      },
      {
        "title": "Камера и управление",
        "items": [
          [
            "Классический и современный режимы",
            "В сюжетной игре переключайтесь клавишей F10. В классическом режиме левый стик и клавиши 8, 5, 4 и 6 на цифровом блоке задают направление относительно экрана. Крестовина и WASD сохраняют исходное управление относительно персонажа. При смене ракурса продолжайте удерживать «вперёд». В современном режиме двигайтесь с помощью WASD или левого стика, вращайте камеру мышью или правым стиком. Удерживайте правую кнопку мыши для прицеливания, стреляйте левой. На геймпаде это LT/RT или L2/R2. Смените плечо, если угол закрывает обзор. У MR-7 есть оптический прицел с переменным увеличением."
          ],
          [
            "Быстрая смена оружия и исследование",
            "В современном режиме нажмите 1–4 или направление на крестовине для смены оружия, удерживайте для настройки ячейки. Пустая ячейка убирает оружие. R — перезарядка, T — фонарик. На терминалах вводите буквы и цифры с клавиатуры. Backspace удаляет символ, Enter подтверждает, Esc выходит."
          ],
          [
            "Геймпад и назначение кнопок",
            "В каждом режиме отдельно сохраняются раскладки геймпада и клавиатуры с мышью. На действие можно назначить до трёх кнопок. Настройте чувствительность мыши, мёртвую зону стиков, порог срабатывания курков и бег по нажатию или удержанию. Есть вибрация и значки кнопок. Если система распознала PS5 DualSense, в современном режиме сопротивление курков при прицеливании и стрельбе зависит от оружия. Эффект отключается отдельно от вибрации. У стен камера приближается к персонажу, а при прицеливании в узких проходах может сменить плечо. Можно выбрать геймпад и отдельно инвертировать каждую ось мыши и стиков."
          ],
          [
            "Язык и субтитры",
            "Установщик, лаунчер и игра поддерживают 18 языков и могут следовать языку интерфейса Windows. Язык игры выбирается отдельно. Для перевода и субтитров установите text. В автоматическом режиме английские субтитры скрыты, а на остальных языках показываются для переведённых реплик. Можно включить или выключить их вручную."
          ]
        ]
      },
      {
        "title": "Сохранения и прохождение",
        "items": [
          [
            "Пишущая машинка и снимки при входе",
            "Для машинки по-прежнему нужна красящая лента. Современные сохранения в сюжетном режиме её не расходуют. Снимок возвращает вас к моменту входа в комнату. Даже если сохранить его после боя, придётся заново сражаться и подбирать предметы в этой комнате."
          ],
          [
            "Ручные и автоматические ячейки",
            "Правый Alt и 1–7 в верхнем ряду — сохранить, правый Ctrl и 0–9 — загрузить. Минус и плюс меняют ячейку, F7 сохраняет в неё, F8 загружает. Автосохранение заполняет ячейки 8, 9, 0 по порядку. Затем новейший снимок всегда находится в ячейке 0. По умолчанию эти ячейки защищены от ручной перезаписи."
          ],
          [
            "Двери, лестницы и сцены",
            "Клавиша F4 переключает показ переходов целиком, ручной пропуск (по умолчанию) и автоматический пропуск. Отдельно можно пропустить вступление и автоматически пропускать сюжетные сцены. Эпизоды без прямого пропуска перематываются до момента, когда нужно вмешательство игрока."
          ],
          [
            "Современные сохранения и история",
            "Когда вы управляете персонажем, нажмите F2 или на паузе выберите «Сеанс → Загрузить новое сохранение». Ищите по названию или номеру комнаты либо по заметке. Сравните снимки, игровое время и местное время записи. Можно отобрать записи одного сеанса или версии. Чтобы снова пройти через дверь, добавьте в избранное запись из комнаты, откуда вы вышли."
          ]
        ]
      },
      {
        "title": "Испытания и бой",
        "items": [
          [
            "Высокая сложность",
            "Выберите сложность при начале новой игры. По сравнению с обычным режимом начальное здоровье зомби увеличено примерно в 1,7 раза, урон при контакте с некоторыми врагами — примерно на 20%. У противников и боссов свои поправки. Отравление, сюжетная гибель и особые условия добивания работают по прежним правилам."
          ],
          [
            "Боевой режим и «Наёмники»",
            "В боевом режиме зачищайте комнаты от первого лица или от третьего с классической либо современной камерой. Для каждого варианта время учитывается отдельно. В v1.0.53 при выборе режима «Наёмники» слышен только звуковой сигнал."
          ],
          [
            "Оружие и случайные попадания в голову",
            "Шанс рассчитывается для каждой пули, попавшей в зомби или зомби-собаку. Без усиления пистолетов шанс для пистолета Клэр — 5%, после модификации — 10%, для пистолета Криса — 7% и 15% соответственно, для M-100P — 8%. Усиление имеет приоритет над случайным исходом. F5 меняет общую настройку, есть и отдельные настройки для разных врагов. Некоторым боссам всё равно требуется несколько попаданий."
          ],
          [
            "Эффекты ранений",
            "Удачный выстрел в голову может оставить видимый срез на шее. У кислотных гранат особые эффекты поражения головы и ног при гибели. Отсечённые ноги зомби остаются на полу, а ползущий зомби может оставлять след. F6 переключает эффекты без изменения урона. Обезглавливание при смертельном ударе охотника отключается отдельно."
          ],
          [
            "Здоровье врагов и урон",
            "В специальных возможностях можно включить показ здоровья врага постоянно или примерно на три секунды после попадания. Здоровье и числа урона по умолчанию скрыты. При включении здоровья появляются оба показателя, затем их можно настроить отдельно."
          ]
        ]
      },
      {
        "title": "Спидран и тренировка",
        "items": [
          [
            "Встроенный таймер LiveSplit",
            "Таймер на базе livesplit-core показывает игровое и реальное время, время тренировки и автоматические отсечки. Доступны компактная и полная панели, отдельное окно для захвата или оба варианта сразу. Скрытие панели не останавливает отсчёт. Разбивайте забег по главам, боссам или комнатам. Есть маршруты для ножа, ракетницы и ранга S. Свой маршрут из personal/route.txt применяется со следующего забега."
          ],
          [
            "Неуязвимость, защита здоровья и бесконечные патроны",
            "Неуязвимость приоритетнее защиты здоровья. При защите сохраняется реакция на удар. Полное здоровье исключает отравление. При пороге 30 HP или 1 HP можно отравиться и лечиться, но обычный урон не снизит здоровье ниже порога. Все три варианта защищают от мгновенной смерти. Бесконечные патроны включаются отдельно."
          ],
          [
            "Редактор инвентаря",
            "Когда персонажем можно управлять, найдите оружие, боеприпасы, лекарства или ключевые предметы по категориям. Замените предметы, измените количество и подтвердите применение. При выходе несохранённые правки теряются. Крупным предметам нужны две свободные ячейки. Добавление ключевых предметов не запускает события и не расширяет инвентарь."
          ],
          [
            "Переход между комнатами",
            "Выберите зону, комнату, вариант сцены и один из исходных входов. Есть предпросмотр соседних комнат. Персонаж и прогресс сохраняются, но переход в другую главу может повлиять на события. После перехода или применения правок инвентаря забег считается тренировочным, без рекордов и наград. Автосохранение работает как прежде. Заранее сделайте отдельное сохранение."
          ]
        ]
      },
      {
        "title": "Персонажи и материалы с других дисков",
        "items": [
          [
            "Внешность игрока и сюжетных персонажей",
            "Их облик меняется независимо. Клэр, Клэр в гоночном костюме, Крис, Стив и Вескер могут использовать собственные анимации и голоса. Другие модели игрока сохраняют движения и голос героя по сюжету. Инвентарь и сюжет не меняются. Некоторые персонажи могут надевать и снимать куртку."
          ],
          [
            "Девять обликов с Wii",
            "Импортируйте RVZ американской версии The Darkside Chronicles, SBDE08 Rev 0. У Клэр, Криса и Стива по два варианта. Также доступны Альфред, Алексия в платье и её первая форма. Выбор в лаунчере действует один запуск. Для постоянного использования сохраните настройки в игре."
          ],
          [
            "Первое американское издание для Dreamcast",
            "Диск 1 добавляет раннюю причёску и портреты Стива, фотографии Вескера для боевого режима и экрана результатов. В dc-hd есть снимки высокого разрешения. Диск 2 возвращает раннюю версию противостояния Вескера и Алексии и перехода к бою. Для каждого диска положите CUE и три дорожки BIN в одну папку. При отсутствии материалов используется версия для PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Настройка управления",
        "Классическое управление",
        "Современное управление"
      ],
      [
        "Прицелиться",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Прицел + атака",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Перезарядка",
        "R",
        "R"
      ],
      [
        "Осмотр",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Бег",
        "V",
        "Shift"
      ],
      [
        "Прицел + плечо",
        "—",
        "Shift"
      ],
      [
        "Прицел + режим огня",
        "B",
        "B"
      ],
      [
        "Прицел + оптика",
        "—",
        "MMB / V"
      ],
      [
        "Прицел + цель",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Фонарик",
        "—",
        "T"
      ],
      [
        "Инвентарь",
        "Z / O",
        "Tab / O"
      ],
      [
        "Карта",
        "Tab / I",
        "M"
      ],
      [
        "Настройки / пауза",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Пропуск сцены",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Пропуск двери",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Выберите режим и устройство в настройках управления. Выберите действие и одну из трёх ячеек. Подтвердите выбор и нажмите новую кнопку. Повторный ввод той же кнопки очищает ячейку. Сохраните изменения.",
    "label": "Руководство игрока"
  },
  "tr": {
    "heading": "ABD PS2 sürümünden Windows’a özel sürüme",
    "intro": "Sabit kameralardan omuz üstü nişan almaya, daktilodan oda girişinde kayda kadar v1.0.53’un sunduğu seçenekleri keşfedin. Kısayollar varsayılan ayarlara göredir. Tuşları değiştirdiyseniz oyundaki simgeleri izleyin. Bazı bölümler düşmanlar ve hikâye sahneleri hakkında ipuçları içerir.",
    "sections": [
      {
        "title": "Görüntü ve ses",
        "items": [
          [
            "Çözünürlük ve en boy oranı",
            "Pencere boyutunu ve sahnenin çizim çözünürlüğünü ayrı ayarlayın. 480p ile 4K arasındaki hazır seçeneklerden birini seçin veya boyutu kendiniz girin. Kenarlıksız tam ekran da desteklenir. 4:3 oranını koruyabilir veya 16:9 için ui ve textures paketlerini birlikte yükleyebilirsiniz. Bazı sabit kamera açıları geniş ekrana göre düzenlendi. Gerekli dosyalar eksikse oyun 4:3’e döner. Kare hızını 30–240 FPS arasında sınırlayabilir veya serbest bırakabilirsiniz. Oyun mantığı saniyede 30 kez güncellenir."
          ],
          [
            "Aydınlatma, sis ve karakter gölgeleri",
            "Sis azaltma ayarı her sabit kamera için farklıdır. Omuz üstü görüşte odanın ortalaması kullanılır. Özgün sis yoğunluğu için bu ayarı kapatın. Geliştirilmiş aydınlatma, lambaların çevreyi aydınlatmasını sağlar. Dört kalite düzeyinde aynı anda en fazla 3, 4, 6 veya 8 yerel ışık kaynağı kullanılır. Karakterin siluetini izleyen yumuşak gölgeleri veya özgün gölgeleri seçin. El feneri bağımsız çalışır."
          ],
          [
            "Grafik kalitesi ve renkler",
            "Varsayılan olarak Direct3D 11 kullanılır. Anizotropik filtreleme dâhil doku filtreleme seçenekleri, MSAA, FXAA, TAA ve FSR 1 desteklenir. DLSS, DLAA ve XeSS için uyumlu donanım, sürücü ve kitaplıklar gerekir. Zamansal kenar yumuşatma için MSAA’yı kapatın. Pozlama, gölgeler, kontrast, doygunluk, keskinlik ve arayüz parlaklığını ayarlayabilir veya özgün renklere dönebilirsiniz."
          ],
          [
            "HD videolar ve menüler",
            "movies paketi ara sahneleri 1080p çözünürlükte ve yaklaşık 59,94 FPS hızında, özgün görüntü oranıyla ve disk sesiyle eşzamanlı oynatır. HD dosya yoksa diskteki video kullanılır. ui paketi menüleri, eşya simgelerini ve arayüz dokularını yeniler. audio paketiyle başlık ekranında Japonca seslendirmeyi seçebilirsiniz. Ses çıkışı stereo veya mono olabilir."
          ],
          [
            "HD ortamlar ve karakterler",
            "HD arayüzden ve geniş ekran arka planlarından bağımsızdır. En az 6 GiB ek alan ayır ve özgün dokularla HD dokular arasında geçici olarak geçiş yapmak için F11’e bas."
          ],
          [
            "Müzik çalar",
            "Müzik çalarda favorilerini kaydet, ilerleme çubuğunu sürükle veya sol ve sağ tuşlarıyla on saniye atla. Listeyi tekrarlayabilir ve arka planda dinleyebilirsin. Bazı şarkılarda sözler müzikle eş zamanlı gösterilir."
          ]
        ]
      },
      {
        "title": "Kamera ve kontroller",
        "items": [
          [
            "Klasik ve modern",
            "Hikâyede F10 ile mod değiştirin. Klasik modda sol çubukla veya sayısal tuş takımındaki 8, 5, 4 ve 6 tuşlarıyla ekrana göre hareket edebilirsiniz. Yön tuşları ve WASD karakterin baktığı yönü temel alır. Kamera değişse bile ileri tuşunu basılı tutabilirsiniz. Modern modda WASD veya sol çubukla hareket edin, fare veya sağ çubukla kamerayı döndürün. Sağ fare tuşunu basılı tutarak nişan alın, sol tuşla ateş edin. Kumandada LT/RT veya L2/R2 kullanın. Köşelerde görüş açmak için nişan alırken omuz değiştirin. MR-7 dürbünüyle yakınlaştırma yapabilirsiniz."
          ],
          [
            "Hızlı silah seçimi ve keşif",
            "Modern modda 1–4 tuşlarına veya yön tuşlarına kısa basarak silah değiştirin. Yuvaları düzenlemek için basılı tutun. Boş yuva seçmek silahı kaldırır. R ile şarjör değiştirin, T ile el fenerini açıp kapatın. Terminallerde harfleri ve rakamları doğrudan girin. Backspace siler, Enter onaylar, Esc çıkış yapar."
          ],
          [
            "Oyun kumandası ve tuş atamaları",
            "Her modun klavye, fare ve kumanda ayarları ayrıdır. Her eyleme üç tuşa kadar atama yapabilirsiniz. Fare hassasiyetini, çubukların ölü bölgesini ve tetik eşiğini ayarlayın. Koşmak için tuşa bir kez basmayı veya tuşu basılı tutmayı seçin. Titreşim ve tuş simgeleri desteklenir. Windows uyumlu bir PS5 DualSense algıladığında modern modda nişan alma ve ateş etme sırasında tetik direnci silaha göre değişir. Titreşimi koruyarak bu özelliği kapatabilirsiniz. Omuz kamerası duvarların yanında yaklaşır ve dar alanlarda nişan alırken taraf değiştirebilir. Kontrol cihazını seçebilir, farenin ve analog çubukların her eksenini ayrı ayrı ters çevirebilirsin."
          ],
          [
            "Diller ve altyazılar",
            "Kurulum programı, başlatıcı ve oyun 18 dili destekler ve Windows’un görüntüleme dilini izleyebilir. Oyun dili ayrı seçilebilir. Çeviriler ve altyazılar için text paketini yükleyin. Otomatik ayarda İngilizce altyazılar gizlenir, diğer dillerde mevcut altyazılar gösterilir. Altyazıları elle de açıp kapatabilirsiniz."
          ]
        ]
      },
      {
        "title": "Kayıt ve oyun akışı",
        "items": [
          [
            "Daktilo ve oda girişinde kayıt",
            "Daktilo hâlâ mürekkep şeridi harcar. Hikâyede modern kaydı açarsanız şerit harcamadan oda girişini kaydedebilirsiniz. Kaydı yüklediğinizde odaya girdiğiniz ana dönersiniz. Çatışmadan sonra kaydetseniz bile o odadaki çatışmayı ve eşya toplama işlemlerini tekrarlamanız gerekir."
          ],
          [
            "Elle ve otomatik kayıt yuvaları",
            "Sağ Alt ve klavyenin üst sırasındaki 1–7 ile kaydedin, sağ Ctrl ve 0–9 ile yükleyin. − ve + ile yuva değiştirin. F7 seçili yuvaya kaydeder, F8 o yuvadan yükler. Otomatik kayıt sırasıyla 8, 9 ve 0’ı kullanır. Yuvalar dolduğunda en yeni kayıt her zaman 0’dadır. Varsayılan ayarlarda otomatik kayıtların üzerine elle yazılamaz."
          ],
          [
            "Kapılar, merdivenler ve ara sahneler",
            "F4 ile kapı ve merdiven animasyonlarını tam izleme, elle atlama (varsayılan) ve otomatik atlama arasında geçiş yapın. Açılışı veya hikâye sahnelerini otomatik atlayabilirsiniz. Doğrudan atlanamayan sahneler, oyuncu müdahalesi gerekene kadar hızlandırılır."
          ],
          [
            "Modern kayıtlar ve kayıt geçmişi",
            "Karakteri kontrol ederken F2’ye bas veya oyunu duraklatıp Oturum → Modern kaydı yükle seçeneğini kullan. Oda adı, numarası veya notla ara. Önizlemeleri, oyun süresini ve yerel kayıt saatini karşılaştır ya da oturuma ve sürüme göre filtrele. Bir kapıdan tekrar geçmek için çıktığın odanın kaydını favorilere ekle."
          ]
        ]
      },
      {
        "title": "Zorluk ve çatışma",
        "items": [
          [
            "Zor mod",
            "Yeni oyunda Zor’u seçin. Normal moda göre zombiler yaklaşık 1,7 kat canla başlar ve bazı temas saldırıları yaklaşık %20 daha fazla hasar verir. Ayarlar düşmana ve bölüm sonu canavarına göre değişir. Zehirlenme, hikâye gereği ani ölümler ve özel bitirici vuruşlar kendi kurallarını korur."
          ],
          [
            "Savaş modu ve Paralı Askerler",
            "Savaş modunda odaları birinci şahıs bakışıyla veya üçüncü şahıs bakışının klasik ya da modern kamerasıyla temizleyin. Üç seçeneğin süreleri ayrı tutulur. v1.0.53’da Paralı Askerler seçeneğini seçtiğinizde yalnızca bir uyarı sesi duyulur ve mod açılmaz."
          ],
          [
            "Ateşli silahlar ve rastgele kafadan vuruşlar",
            "Zombilere ve zombi köpeklere isabet eden her mermi için ayrı hesaplama yapılır. Tabanca desteği kapalıyken Claire’in tabancasında olasılık %5, modifiye edilince %10’dur. Chris’in tabancasında %7’den %15’e çıkar. M-100P için %8’dir. Tabanca desteği rastgele hesaplamaya göre önceliklidir. F5 ile genel ayarı değiştirin veya düşman bazında ayarlayın. Bazı güçlü düşmanlara yine birden çok kez isabet ettirmek gerekir."
          ],
          [
            "İsabet ve uzuv kaybı efektleri",
            "Kafadan vuruşlar başın bir kısmını kopararak boyun yarasını açığa çıkarabilir. Asit mermileriyle ölümlerde baş ve bacak efektleri farklıdır. Kopan bacaklar yerde kalır ve sürünen zombiler iz bırakabilir. F6 bu efektleri hasarı değiştirmeden açıp kapatır. Hunter’ın ölümcül saldırısında başın kopması ayrıca kapatılabilir."
          ],
          [
            "Düşman sağlığı ve hasar",
            "Erişilebilirlik ayarlarında düşman sağlığını sürekli veya isabetten sonra yaklaşık üç saniye gösterebilirsin. Sağlık ve hasar sayıları varsayılan olarak kapalıdır. Sağlığı açtığında ikisi de görünür, ardından ayrı ayrı ayarlanabilir."
          ]
        ]
      },
      {
        "title": "Hızlı bitirme ve antrenman",
        "items": [
          [
            "Dâhilî LiveSplit kronometresi",
            "livesplit-core ile oyun süresini, gerçek süreyi, antrenman süresini ve otomatik ara zamanları izleyin. Küçük veya tam paneli, kayıt için ayrı bir pencereyi ya da ikisini birlikte kullanın. Paneli gizlemek süreyi durdurmaz. Bölüm, bölüm sonu canavarı veya oda bazında ara zamanlar alabilirsiniz. Bıçak, roketatar ve S derecesi rotaları da vardır. personal/route.txt içindeki özel rota bir sonraki oyunda geçerli olur."
          ],
          [
            "Yenilmezlik, can koruması ve sınırsız cephane",
            "Yenilmezlik önceliklidir. Can korumasının üç düzeyinde de darbe tepkileri korunur ve ani ölüm önlenir. Tam can zehirlenmeyi engeller. 30 HP ve 1 HP seçeneklerinde normal hasar canınızı seçilen sınırın altına düşürmez, ancak zehirlenebilir ve iyileşebilirsiniz. Sınırsız cephane ayrı açılır."
          ],
          [
            "Envanter düzenleyicisi",
            "Karakteri kontrol edebildiğinizde silah, cephane, ilaç ve önemli eşyaları kategoriye göre bulun. Eşyaları değiştirin ve miktarı ayarlayın. Çıkmadan önce onaylamadığınız değişiklikler silinir. İki yuvalık eşyalara iki boş yer gerekir. Hikâye eşyası eklemek olayları tetiklemez ve envanteri genişletmez."
          ],
          [
            "Odalar arası geçiş",
            "Bölgeyi, odayı, sahne sürümünü ve özgün girişi seçin. Komşu odaları önizleyebilirsiniz. Karakter ve hikâye ilerlemesi korunur, ancak bölüm değiştirmek olayları etkileyebilir. Envanter düzenlemesini uygulamak veya başka bir odaya atlamak mevcut oyunu antrenmana çevirir. Rekor ve ödül kazanılmaz. Otomatik kayıt ayarları korunur. Önce başka bir yuvaya kaydedin."
          ]
        ]
      },
      {
        "title": "Karakterler ve diğer sürümlerin ek içerikleri",
        "items": [
          [
            "Görünüm değiştirme",
            "Oynadığınız karakterin ve hikâyedeki diğer kişilerin görünümlerini ayrı seçin. Claire, yarış kıyafetli Claire, Chris, Steve ve Wesker kendi ses ve animasyonlarını kullanabilir. Diğer oyuncu modelleri hikâye karakterininkileri korur. Envanter ve ilerleme değişmez. Bazı karakterlerin ceketini giydirip çıkarabilirsiniz."
          ],
          [
            "Wii’den dokuz görünüm",
            "The Darkside Chronicles’ın ABD sürümünün RVZ dosyasını (SBDE08 Rev 0) içe aktarın. Claire, Chris ve Steve için ikişer görünümün yanı sıra Alfred, elbiseli Alexia ve Alexia’nın ilk dönüşümü bulunur. Başlatıcıdaki seçim yalnızca o oturumda geçerlidir. Kalıcı olması için tercihinizi oyunda kaydedin."
          ],
          [
            "Dreamcast’in ilk ABD sürümü",
            "İlk disk Steve’in özgün saçını ve portrelerini, Wesker’ın Savaş modu fotoğraflarını ve sonuç görselini sunar. HD fotoğraflar için dc-hd yükleyin. İkinci disk Wesker ile Alexia’nın özgün karşılaşmasını ve savaşa geçişi geri getirir. Her diskin CUE dosyasıyla üç BIN parçasını aynı klasörde tutun. Eksik içerik için PS2 sürümü kullanılır."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Kontrolleri özelleştirin",
        "Klasik kontroller",
        "Modern kontroller"
      ],
      [
        "Nişan al",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Nişan + saldırı",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Doldur",
        "R",
        "R"
      ],
      [
        "İncele",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Koş",
        "V",
        "Shift"
      ],
      [
        "Nişan + omuz",
        "—",
        "Shift"
      ],
      [
        "Nişan + atış modu",
        "B",
        "B"
      ],
      [
        "Nişan + dürbün",
        "—",
        "MMB / V"
      ],
      [
        "Nişan + hedef",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Fener",
        "—",
        "T"
      ],
      [
        "Envanter",
        "Z / O",
        "Tab / O"
      ],
      [
        "Harita",
        "Tab / I",
        "M"
      ],
      [
        "Ayarlar / duraklat",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Sahneyi geç",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Kapıyı geç",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Kontroller menüsünden bir tarz ve cihaz seçin. Bir eylem ve ona ait üç yuvadan birini seçin. Onaylayıp yeni tuşa basın. Atamayı kaldırmak için aynı tuşa tekrar basın. Uygulamak için kaydedin.",
    "label": "Oyuncu rehberi"
  },
  "uk": {
    "heading": "Від американського видання для PS2 до версії для Windows",
    "intro": "Як у v1.0.53 перемикати камеру, цілитися з-за плеча й повертатися до моменту входу в кімнату. Тут наведено стандартні клавіші. Якщо ви їх змінили, звіряйтеся з підказками в грі. Далі згадано ворогів і деякі сюжетні сцени.",
    "sections": [
      {
        "title": "Зображення та звук",
        "items": [
          [
            "Роздільна здатність і формат екрана",
            "Розмір вікна й роздільну здатність рендерингу можна налаштувати окремо. Є повноекранний режим без рамки, готові варіанти від 480p до 4K і ручне введення розмірів. Залиште 4:3 або встановіть пакети ui й textures для 16:9. Деякі фіксовані ракурси підлаштовано під широкий екран. Якщо бракує ресурсів, гра повертається до 4:3. Частоту кадрів можна не обмежувати або встановити межу від 30 до 240 FPS. Ігрова логіка оновлюється 30 разів на секунду."
          ],
          [
            "Світло, туман і тіні персонажів",
            "У режимі фіксованої камери туман розріджується окремо для кожного ракурсу, а для виду з-за плеча береться середнє значення по кімнаті. Вимкніть цю функцію, щоб відновити початкову густоту. Поліпшене освітлення враховує до 3, 4, 6 або 8 локальних джерел світла одночасно. Доступні м’які тіні за силуетом персонажа й оригінальні тіні. Ліхтарик вмикається окремо."
          ],
          [
            "Якість графіки та кольори",
            "Типово гра використовує Direct3D 11. Доступні фільтрація текстур, зокрема анізотропна, MSAA, FXAA, TAA та FSR 1. Для DLSS, DLAA й XeSS потрібні сумісне обладнання, драйвери й бібліотеки. Для часового згладжування вимкніть MSAA. Можна налаштувати експозицію, темні ділянки, контрастність, насиченість, різкість і яскравість інтерфейсу або відновити оригінальні кольори."
          ],
          [
            "Відео й меню в HD",
            "У пакеті movies є ролики з роздільною здатністю 1080p й частотою близько 59,94 кадру/с. Збережено пропорції кадру та синхронізацію з оригінальним звуком. Якщо HD-файлу немає, гра відтворює відео з диска. Пакет ui оновлює меню, малюнки предметів і текстури інтерфейсу, а audio додає японське озвучення назви гри. Доступні стерео й моно."
          ],
          [
            "Оточення й персонажі в HD",
            "Пакет незалежний від HD-інтерфейсу й широкоформатних фонів. Залиште щонайменше 6 GiB додаткового місця й натискайте F11 для тимчасового перемикання між оригінальними та HD-текстурами."
          ],
          [
            "Музичний програвач",
            "Додавайте композиції до улюблених, перетягуйте повзунок або перемотуйте на десять секунд стрілками ліворуч і праворуч. Можна повторювати список і слухати музику у фоновому режимі, деякі пісні мають синхронізований текст."
          ]
        ]
      },
      {
        "title": "Камера та керування",
        "items": [
          [
            "Класичний і сучасний режими",
            "У сюжетній грі натисніть F10 для перемикання. У класичному режимі лівий стік і клавіші 8, 5, 4 та 6 цифрового блока задають напрямок руху відносно екрана. Хрестовина й WASD зберігають керування відносно персонажа. Коли змінюється ракурс, утримуйте клавішу руху вперед. У сучасному режимі рухайтеся клавішами WASD або лівим стіком, а камеру повертайте мишею чи правим стіком. Утримуйте праву кнопку миші для прицілювання, стріляйте лівою. На геймпаді це LT/RT або L2/R2. Якщо стіна затуляє огляд, змініть плече. У MR-7 є оптичний приціл зі змінним збільшенням."
          ],
          [
            "Швидка зміна зброї та дослідження",
            "У сучасному режимі натисніть 1–4 або напрямок на хрестовині, щоб змінити зброю. Утримуйте для редагування комірки. Пуста комірка прибирає зброю. R — перезаряджання, T — ліхтарик. На терміналах вводьте літери й цифри з клавіатури. Backspace стирає символ, Enter підтверджує, Esc виходить."
          ],
          [
            "Геймпад і призначення кнопок",
            "У кожному режимі окремо зберігаються налаштування геймпада й клавіатури з мишею. Для кожної дії можна призначити до трьох кнопок. Налаштуйте чутливість миші, мертву зону стіків, поріг спрацьовування курків і біг за натисканням або утриманням. Є вібрація та піктограми кнопок. Якщо система розпізнала PS5 DualSense, у сучасному режимі опір курків під час прицілювання й стрільби залежить від зброї. Цей ефект вимикається окремо від вібрації. Біля стін камера наближається до персонажа, а під час прицілювання у вузьких проходах може змінити плече. Можна вибрати контролер і окремо інвертувати кожну вісь миші та стіків."
          ],
          [
            "Мова й субтитри",
            "Інсталятор, лаунчер і гра підтримують 18 мов і можуть використовувати мову інтерфейсу Windows. Мову гри можна вибрати окремо. Установіть пакет text для перекладу й субтитрів. В автоматичному режимі англійські субтитри приховано, решта з’являються для перекладених реплік. Їх можна вмикати й вимикати вручну."
          ]
        ]
      },
      {
        "title": "Збереження та проходження",
        "items": [
          [
            "Друкарська машинка й знімки на вході",
            "Для машинки досі потрібна фарбувальна стрічка. У сюжетному режимі ввімкніть сучасні збереження без витрат стрічки. Знімок повертає до моменту входу в кімнату. Навіть якщо зберегти гру після бою, доведеться ще раз битися й збирати предмети в цій кімнаті."
          ],
          [
            "Ручні й автоматичні збереження",
            "Правий Alt і 1–7 у верхньому ряду — збереження, правий Ctrl і 0–9 — завантаження. Мінус і плюс перемикають комірки, F7 зберігає в обрану, F8 завантажує з неї. Автозбереження послідовно заповнює комірки 8, 9, 0. Далі найновіший знімок завжди у комірці 0. Типово ручний перезапис цих комірок заблоковано."
          ],
          [
            "Двері, сходи й сюжетні сцени",
            "F4 перемикає повний показ переходів, ручний пропуск (типово) й автоматичний пропуск. Окремо можна пропустити вступ і автоматично пропускати сюжетні сцени. Епізоди без прямого пропуску відтворюються пришвидшено, доки не буде потрібна дія гравця."
          ],
          [
            "Сучасні збереження та історія",
            "Коли керуєте персонажем, натисніть F2 або на паузі виберіть «Сеанс → Завантажити сучасне збереження». Шукайте за назвою чи номером кімнати або нотаткою. Порівняйте знімки, тривалість гри й місцевий час запису або відфільтруйте записи за сеансом чи версією. Щоб знову пройти крізь двері, додайте до обраного запис із кімнати, з якої вийшли."
          ]
        ]
      },
      {
        "title": "Випробування й бій",
        "items": [
          [
            "Висока складність",
            "Оберіть складність на початку нової гри. Порівняно зі звичайним режимом початкове здоров’я зомбі зростає приблизно в 1,7 раза, а шкода від контакту з деякими ворогами — приблизно на 20%. Ворогів і босів налаштовано окремо. Отруєння, сюжетна загибель і особливі умови добивання зберігають попередні правила."
          ],
          [
            "Бойовий режим і «Найманці»",
            "У бойовому режимі зачищайте кімнати від першої особи або від третьої з класичною чи сучасною камерою. Час обліковується окремо для кожного варіанта. У v1.0.53 під час вибору режиму «Найманці» лунає лише сигнал."
          ],
          [
            "Зброя й випадкові влучання в голову",
            "Шанс обчислюється для кожної кулі, що влучила в зомбі чи собаку-зомбі. Без посилення пістолетів шанс для пістолета Клер — 5%, після модифікації — 10%, для пістолета Кріса — 7% і 15% відповідно, для M-100P — 8%. Посилення має перевагу над випадковим результатом. F5 перемикає загальне налаштування, можна також обрати окремих ворогів. Деякі боси все одно потребують кількох влучань."
          ],
          [
            "Ефекти поранень",
            "Після влучання в голову можна побачити пошкодження й зріз на шиї. Кислотні гранати мають окремі ефекти ураження голови й ніг під час загибелі. Відтяті ноги зомбі лишаються на підлозі, а зомбі, що повзе, може залишати слід. F6 перемикає ефекти без зміни шкоди. Обезголовлення від смертельного удару мисливця вимикається окремо."
          ],
          [
            "Здоров’я ворогів і шкода",
            "У налаштуваннях доступності можна показувати здоров’я ворогів постійно або приблизно три секунди після влучання. Здоров’я та числа шкоди типово приховані. Увімкнення здоров’я показує обидва індикатори, які потім можна налаштувати окремо."
          ]
        ]
      },
      {
        "title": "Спідран і тренування",
        "items": [
          [
            "Вбудований таймер LiveSplit",
            "Таймер на базі livesplit-core показує ігровий та реальний час, час тренування й автоматичні відмітки етапів. Є компактна або повна панель та окреме вікно для захоплення відео. Можна показувати обидва одночасно. Коли панель приховано, відлік триває. Діліть забіг за розділами, босами чи кімнатами. Є маршрути для ножа, ракетниці й рангу S. Власний маршрут із personal/route.txt діє з наступного забігу."
          ],
          [
            "Невразливість, захист здоров’я та нескінченні набої",
            "Невразливість має перевагу над захистом здоров’я. Захист зберігає реакцію на удари. Повне здоров’я запобігає отруєнню. За порога 30 HP або 1 HP можна отруїтися й лікуватися, але звичайна шкода не знизить здоров’я нижче порога. Усі три варіанти захищають від миттєвої смерті. Нескінченні набої вмикаються окремо."
          ],
          [
            "Редагування інвентарю",
            "Коли персонажем можна керувати, знайдіть зброю, боєприпаси, ліки або ключові предмети за категорією. Замініть предмети, змініть кількість і підтвердьте застосування. Після виходу незастосовані зміни зникнуть. Великим предметам потрібні дві вільні комірки. Додавання ключових предметів не запускає подій і не розширює інвентар."
          ],
          [
            "Перехід між кімнатами",
            "Виберіть зону, кімнату, варіант сцени й один із початкових входів. Можна переглянути сусідні кімнати. Персонаж і прогрес зберігаються, але перехід до іншого розділу може вплинути на події. Після переходу чи застосування змін інвентарю забіг стає тренувальним, без рекордів і нагород. Автозбереження діє як раніше, тому спершу збережіть гру окремо."
          ]
        ]
      },
      {
        "title": "Персонажі та матеріали з інших дисків",
        "items": [
          [
            "Зовнішність гравця й сюжетних персонажів",
            "Їхній вигляд змінюється незалежно. Клер, Клер у гоночному костюмі, Кріс, Стів і Вескер можуть мати власні рухи й голоси. Інші моделі гравця зберігають рухи та голос героя за сюжетом. Інвентар і перебіг подій не змінюються. Деякі персонажі можуть вдягати й знімати куртку."
          ],
          [
            "Дев’ять образів із Wii",
            "Імпортуйте RVZ американської версії The Darkside Chronicles, SBDE08 Rev 0. Клер, Кріс і Стів мають по два образи. Також доступні Альфред, Алексія в сукні та її перша форма. Вибір у лаунчері діє один запуск. Для подальшого використання збережіть налаштування в грі."
          ],
          [
            "Перше американське видання для Dreamcast",
            "Диск 1 додає початкову зачіску й портрети Стіва, фотографії Вескера для бойового режиму й екрана результатів. У dc-hd є світлини високої роздільної здатності. Диск 2 повертає початкову версію протистояння Вескера й Алексії та переходу до бою. Для кожного диска покладіть CUE і три доріжки BIN в одну папку. За відсутності матеріалів гра використовує версію для PS2."
          ]
        ]
      }
    ],
    "bindings": [
      [
        "Налаштуйте керування",
        "Класичне керування",
        "Сучасне керування"
      ],
      [
        "Прицілитися",
        "X / RMB",
        "RMB / Q"
      ],
      [
        "Приціл + атака",
        "C / J / LMB",
        "LMB / E"
      ],
      [
        "Перезарядка",
        "R",
        "R"
      ],
      [
        "Огляд",
        "J / Space / C",
        "F / Space"
      ],
      [
        "Біг",
        "V",
        "Shift"
      ],
      [
        "Приціл + плече",
        "—",
        "Shift"
      ],
      [
        "Приціл + режим вогню",
        "B",
        "B"
      ],
      [
        "Приціл + оптика",
        "—",
        "MMB / V"
      ],
      [
        "Приціл + ціль",
        "Shift",
        "Mouse 4 / C"
      ],
      [
        "Ліхтарик",
        "—",
        "T"
      ],
      [
        "Інвентар",
        "Z / O",
        "Tab / O"
      ],
      [
        "Карта",
        "Tab / I",
        "M"
      ],
      [
        "Параметри / пауза",
        "LCtrl / Esc / Pause",
        "Esc / LCtrl / Pause"
      ],
      [
        "Пропуск сцени",
        "LCtrl / Z",
        "Esc / Space"
      ],
      [
        "Пропуск дверей",
        "Space / C / J",
        "Space / F / Esc"
      ]
    ],
    "keyHelp": "Виберіть режим і пристрій у налаштуваннях керування. Виберіть дію й одну з трьох комірок. Підтвердьте вибір і натисніть нову кнопку. Повторне введення тієї самої кнопки очищає комірку. Збережіть зміни.",
    "label": "Посібник гравця"
  }
};
