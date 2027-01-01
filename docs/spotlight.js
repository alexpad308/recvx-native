'use strict';

// Each room pair uses identical crops of two 4K in-game captures.
// The eight canvases come directly from the two sets of textures.
window.renderSpotlight = (() => {
  const gallery = [
    ['gallery-120-sd.webp', 'gallery-120-hd.webp', 2160, 1440, 'RM1040'],
    ['portraits-before.webp', 'portraits-after.webp', 1920, 1280, '192 × 256 → 768 × 1024'],
    ['council-120-sd.webp', 'council-120-hd.webp', 960, 640, 'RM1060'],
    ['palace-120-sd.webp', 'palace-120-hd.webp', 810, 540, 'RM1020'],
    ['bedroom-120-sd.webp', 'bedroom-120-hd.webp', 1071, 714, 'RM2050']
  ];
  const content = {
    "zh-CN": {
      "title": "现代存档与历史",
      "saves": [
        "剧情模式下，在「增强设置 → 现代存档」开启总开关并保存。新装默认关闭，开启后进房会自动保存。手动保存也记录进房时刻。即使打完一场战斗才按保存，读档时仍会回到入口。快照不耗色带，重要进度可另用打字机保存。 弩枪的单发或连发模式以进房时为准。在房内切换后按 F7，读取时仍会恢复进房时的模式。旧快照默认单发，带连发标志的新快照需用 v1.0.69 或更高版本读取。 升级前请备份存档和自定义快照目录。新版兼容旧快照。继承其他房间敌人音效库的快照使用格式 3，需 v1.0.99 或更高版本读取。打字机存档格式不变。",
        "角色可操作时按 F2，或暂停后选「游戏管理 → 读取现代存档」。输入房间名、编号或备注搜索，再对照缩略图、游戏时长和本地保存时间。可筛选同一会话或同一版本。想重走某扇门，请先收藏出发房间的记录。",
        "用 − 和 + 换槽，F7 保存、F8 直读。右 Alt 加主键盘 1–7 指定保存，右 Ctrl 加 0–9 直接读取。自动槽依次写入 8、9、0，写满后新档进入 0，较早的记录转入历史。默认共保留 10 份自动档，也可选 3、30、100 或无限。手动档和收藏另计。",
        "清理仅移除筛选范围内已归档且未收藏的自动档。只写备注无法防止清理。分享时请发送「导出」生成的 .rqz，私人备注不会随包发送。导入后到收藏中手动读取。备份请退出游戏，复制整个 saves/states/，包括 history/ 和 exports/。"
      ],
      "heading": "八幅家主肖像的修复",
      "drag": "拖动分界线，或用方向键对比。点击上方图名可查看大图。",
      "original": "原盘",
      "linkText": "查看完整玩家指南",
      "credits": "高清包部分细节素材来自",
      "plates": [
        [
          "金钥匙画室",
          "从台阶下望向阿莱克西亚的紫裙肖像。让分界线从花瓶移到脸颊，瓶身的花纹、颈间的吊坠和耳畔的发丝会依次显现。四组房间画面均取自游戏实拍，原版和高清版使用相同机位与裁切范围。"
        ],
        [
          "八幅完整油画",
          "这里直接对照八幅完整画芯。每幅从 192 × 256 提升到 768 × 1024。上排可以看茶杯和瓷盘的花纹，下排可以看蓝宝石戒指和银烛台的轮廓。画框与墙纸仍按原来的位置衔接。部分细节为推测性补绘。"
        ],
        [
          "银钥匙会议室",
          "长桌上方的挂画和另外五幅画共用一张 128 × 128 的原版贴图。左半幅参考了水平翻转的卡拉瓦乔画作，右半幅沿用游戏里的构图。拖过白衣人的侧脸，再看暗处的人群。"
        ],
        [
          "大厅群像",
          "先看白裙上的褶皱，再把分界线移到画面左上角。原来融在天空里的树枝，现在能一根根分辨。画框、墙面和大厅里的光照可以作为参照。"
        ],
        [
          "卧室小画",
          "从烛台旁的小画看起。原版里，帽檐和脸颊几乎连成一片。高清版能辨出人物侧首的神情，以及衣袖在肘部的折痕。"
        ]
      ]
    },
    "zh-TW": {
      "title": "現代存檔與歷史",
      "saves": [
        "劇情模式下，在「增強設定 → 現代存檔」開啟功能並儲存設定。新安裝時預設關閉，啟用後進房就會自動儲存。手動存檔也會記錄進房時的狀態。即使打完一場戰鬥才存檔，讀取時仍會回到入口。快照不耗色帶，重要進度可另用打字機儲存。 升級前請備份存檔與自訂快照目錄。新版可讀取舊快照。繼承其他房間敵人音效的快照使用格式 3，需 v1.0.99 以上版本。打字機存檔格式不變。",
        "可以操控角色時按 F2，或暫停後選「遊戲管理 → 讀取現代存檔」。依房間名稱、編號或備註搜尋，再比對縮圖、遊戲時長和本機儲存時間。可篩選同一工作階段或版本。想再次穿過某扇門，請先收藏出發房間的記錄。",
        "用 − 和 + 切換欄位，F7 儲存、F8 直接讀取。右 Alt 加主鍵盤 1–7 指定儲存，右 Ctrl 加 0–9 直接讀取。自動存檔依序寫入 8、9、0，寫滿後新檔進入 0，較早的記錄移入歷史。預設共保留 10 份，也可選 3、30、100 或無限。手動存檔和收藏另計。",
        "清理只會移除符合篩選條件、已歸檔且未收藏的自動存檔。只寫備註無法防止清理。分享時請傳送「匯出」產生的 .rqz，私人備註會留在本機。匯入後到收藏中手動讀取。備份請退出遊戲，複製整個 saves/states/，包括 history/ 和 exports/。"
      ],
      "heading": "八幅家主肖像的修復",
      "drag": "拖曳分隔線或使用方向鍵比較。選取上方的圖片連結可放大查看。",
      "original": "原版",
      "linkText": "閱讀完整玩家指南",
      "credits": "高畫質包部分細節素材來自",
      "plates": [
        [
          "金鑰匙畫室",
          "從階梯下望向亞蕾克西亞的紫裙肖像。將分隔線從花瓶移向臉頰，看看瓶身花紋、墜飾和耳邊的髮絲。四組場景皆為遊戲實機截圖，兩側取景與裁切範圍相同。"
        ],
        [
          "八幅完整油畫",
          "每幅畫作從 192 × 256 提升至 768 × 1024 像素。找找茶具、戒指和燭臺，留意陰影中的輪廓。畫框與壁紙的銜接位置維持原樣。右側取自 v1.2.0 貼圖，部分細節為推測性補繪。"
        ],
        [
          "銀鑰匙會議室",
          "長桌上方的畫和另外五幅畫共用一張 128 × 128 的原版貼圖。左半幅參考了水平翻轉的卡拉瓦喬畫作，右半幅沿用遊戲中的構圖。試著比對白衣人物的側臉和暗處的人群。"
        ],
        [
          "大廳群像",
          "先看白裙的皺褶，再看左上方映在天空前的細枝。畫框、牆面和大廳的光線可以作為參照。"
        ],
        [
          "臥室小畫",
          "燭臺旁的小畫中，原本連成一片的帽簷和臉頰有了清楚的輪廓。再看看衣袖在手肘處的皺褶。"
        ]
      ]
    },
    "en": {
      "title": "Modern saves and history",
      "saves": [
        "In Story mode, open Options → Modern saves, switch it on and save your settings. It’s off on a fresh install. Once enabled, entering a room triggers an autosave by default. Manual saves also capture the moment you entered. Save after a fight and you’ll still return to the entrance. Snapshots cost no ink ribbons. The crossbow uses the firing mode you had when you entered the room. Switching modes and pressing F7 in that room still saves the entry mode. Older snapshots load in single-shot mode. Snapshots with burst mode enabled require v1.0.69 or later. Back up your saves and any custom snapshot folder before updating. Older snapshots still load. Snapshots that carry enemy sounds over from another room use format 3 and require v1.0.99 or later. Typewriter saves are unchanged.",
        "Press F2 while you control your character, or pause and choose Session → Load modern save. Search by room name, number or note. Compare thumbnails, play time and local timestamps, or filter by session or build. To retry a doorway transition, mark the room you left as a favorite.",
        "Cycle slots with − and +. F7 saves and F8 loads directly. Use Right Alt with the top-row keys 1–7 to save, or Right Ctrl with 0–9 to load. Autosaves fill 8, 9, then 0. After that the newest goes to 0 and older entries move into history. Keep 3, 10 (default), 30, 100 or unlimited autosaves. Manual saves and favorites are extra.",
        "Clear archives removes only non-favorite autosaves in the filtered archives. Notes alone won’t protect them. Share the exported .rqz to keep notes private. Imported entries appear in Favorites for manual loading. For a full snapshot backup, quit the game and copy all of saves/states/, including history/ and exports/."
      ],
      "heading": "Restoring the eight family portraits",
      "drag": "Drag the divider or use the arrow keys. Open either image link above for a closer look.",
      "original": "Original",
      "linkText": "Read the player guide",
      "credits": "Selected HD pack details by",
      "plates": [
        [
          "Gold Key gallery",
          "From the foot of the steps, look up at Alexia in purple. Slide from the vase to her face to see the floral pattern, pendant and strands of hair by her ear. All four room comparisons use matching crops of in-game captures from the same camera position."
        ],
        [
          "Eight portraits",
          "These eight complete canvases come directly from the textures. Each went from 192 × 256 to 768 × 1024 pixels. Look for the teacup and china plate above, then the sapphire ring and silver candlestick below. The frames still align with the wallpaper. Some details are artistic interpretations."
        ],
        [
          "Silver Key meeting room",
          "The painting above the table shares one 128 × 128 PS2 texture with five others. The left side draws on a mirrored Caravaggio. The right keeps the game’s own composition. Compare the face of the figure in white with the crowd in shadow."
        ],
        [
          "Palace hall",
          "Follow the folds of the white dress, then move up to the fine branches against the sky. The frame and the light falling across the wall give you fixed points of reference."
        ],
        [
          "Bedroom",
          "In the small picture by the candle, the brim of the hat used to blend into the sitter’s face. Slide across the portrait to see the tilt of the head and the creases in the sleeve."
        ]
      ]
    },
    "ja": {
      "title": "モダンセーブと履歴",
      "saves": [
        "ストーリーで「オプション → モダンセーブ」をオンにして設定を保存します。初期設定はオフです。有効にすると入室時に自動保存されます。戦闘後に手動で保存した場合も、ロードすると入室した時点に戻ります。インクリボンは消費しません。 ボウガンの射撃モードも入室時の状態に戻ります。部屋の中で切り替えてから F7 を押しても同じです。旧スナップショットでは単発になり、連射フラグ付きの新しい記録には v1.0.69 以降が必要です。タイプライターのセーブ形式は変わりません。 更新前にセーブと任意の保存先をバックアップしてください。旧スナップショットは読み込めます。別室の敵の音声を引き継ぐ形式 3 のデータには v1.0.99 以降が必要です。",
        "操作中に F2 を押すか、一時停止して「ゲーム管理 → モダンセーブを読む」を選びます。部屋名、番号、メモで検索し、画像、プレイ時間、保存日時を見比べてください。同じセッションやバージョンで絞り込めます。ドアの通過からやり直すには、移動前の部屋をお気に入りに登録します。",
        "− と + でスロットを切り替え、F7 で保存、F8 でロードします。右 Alt と上段の 1～7 で直接保存、右 Ctrl と 0～9 で直接ロードできます。自動保存は 8、9、0 の順に埋まり、以降は最新の記録が 0 に、古い記録が履歴に移ります。保存数は 3、10（初期値）、30、100、無制限から選べます。手動保存とお気に入りは別枠です。",
        "一括削除の対象は、絞り込みに一致する過去の自動保存のうち、お気に入り以外です。メモだけでは削除を防げません。「書き出し」で作る .rqz にメモは含まれません。取り込んだ記録はお気に入りからロードします。バックアップ時はゲームを終了し、history/ と exports/ を含む saves/states/ 全体をコピーします。"
      ],
      "heading": "歴代当主の肖像画8点を修復",
      "drag": "境界線をドラッグするか、矢印キーで比較できます。上のリンクから画像を拡大できます。",
      "original": "原作",
      "linkText": "プレイヤーガイドを読む",
      "credits": "HDパックの一部に素材を提供",
      "plates": [
        [
          "金の鍵の肖像画室",
          "階段の下から紫のドレスのアレクシアを見上げる場面です。花瓶の模様から首飾り、耳元の髪へと境界線を動かしてみてください。4つの部屋では同じアングルのゲーム画面を同じ範囲で切り抜きました。"
        ],
        [
          "8点の肖像画",
          "絵の部分を1点ずつ 192 × 256 から 768 × 1024 ピクセルに拡大しました。茶器、指輪、燭台の輪郭が影の中でどう見えるか比べてみてください。額縁と壁紙の位置はそのままです。右の v1.2.0 のテクスチャには推測で描き足した部分があります。"
        ],
        [
          "銀の鍵の会議室",
          "長机の上の絵は、原版ではほかの5点と同じ128 × 128のテクスチャに収められています。白い服の人物の横顔と、陰になっている人々を見比べてください。"
        ],
        [
          "ホールの群像画",
          "白いドレスのひだから、左上の空に浮かぶ細い枝へと目を移してみてください。"
        ],
        [
          "寝室の小さな絵",
          "燭台のそばの小さな絵に注目。帽子のつばと頬の境目や、袖のしわが見えてきます。"
        ]
      ]
    },
    "ko": {
      "title": "모던 저장과 저장 기록",
      "saves": [
        "스토리 모드에서 설정 → 모던 저장을 켜고 설정을 저장하세요. 처음 설치하면 꺼져 있습니다. 켜면 기본적으로 방에 들어갈 때 자동 저장됩니다. 전투가 끝난 뒤 수동으로 저장해도 불러오면 방에 들어온 시점으로 돌아갑니다. 잉크 리본은 소모하지 않습니다. 업데이트 전 저장 파일과 사용자 지정 폴더를 백업하세요. 이전 스냅샷도 읽을 수 있습니다. 다른 방의 적 효과음을 이어받는 형식 3 스냅샷은 v1.0.99 이상이 필요합니다.",
        "캐릭터를 조작할 수 있을 때 F2를 누르거나 일시 정지 후 게임 관리 → 모던 저장 불러오기를 선택하세요. 방 이름, 번호나 메모로 검색하고 미리 보기, 플레이 시간과 저장 시각을 비교하세요. 같은 세션이나 버전으로 좁힐 수도 있습니다. 문을 다시 통과하려면 출발한 방의 기록을 즐겨찾기에 추가하세요.",
        "−와 +로 슬롯을 바꾸고 F7로 저장하거나 F8로 불러오세요. 오른쪽 Alt와 상단 숫자 키 1~7로 바로 저장하고 오른쪽 Ctrl과 0~9로 불러옵니다. 자동 저장은 8, 9, 0번을 차례로 채운 뒤 최신 기록을 0번에 두고 이전 기록은 보관합니다. 보관 개수는 3개, 10개(기본값), 30개, 100개 또는 무제한입니다. 수동 저장과 즐겨찾기는 별도입니다.",
        "정리할 때는 검색 조건에 맞는 이전 자동 저장 중 즐겨찾기가 아닌 기록만 삭제합니다. 메모만 쓰면 보호되지 않습니다. 내보낸 .rqz 파일에는 메모가 없습니다. 가져온 기록은 즐겨찾기에서 직접 불러오세요. 백업하려면 게임을 종료하고 history/와 exports/를 포함한 saves/states/ 폴더 전체를 복사하세요."
      ],
      "heading": "역대 가주 초상화 여덟 점 복원",
      "drag": "경계선을 끌거나 방향키로 비교하세요. 위쪽 링크를 누르면 큰 그림을 볼 수 있습니다.",
      "original": "원본",
      "linkText": "플레이어 가이드 보기",
      "credits": "HD 팩 일부 세부 소재 제공",
      "plates": [
        [
          "금 열쇠 초상화실",
          "계단 아래에서 보라색 드레스를 입은 알렉시아를 올려다본 장면입니다. 꽃병 무늬와 목걸이, 귀 옆의 머리카락을 비교해 보세요. 네 방 모두 같은 구도에서 촬영한 게임 화면을 같은 범위로 잘랐습니다."
        ],
        [
          "초상화 여덟 점",
          "각 그림의 해상도를 192 × 256에서 768 × 1024픽셀로 높였습니다. 그늘 속 찻잔과 반지, 촛대의 윤곽을 비교해 보세요. 액자와 벽지가 맞닿는 위치는 그대로입니다. 오른쪽 v1.2.0 텍스처에는 추정해 그린 세부 묘사가 있습니다."
        ],
        [
          "은 열쇠 회의실",
          "긴 탁자 위 그림은 원작에서 다른 다섯 점과 128 × 128 텍스처 한 장을 공유합니다. 흰옷을 입은 인물의 옆얼굴과 그늘 속 사람들을 비교해 보세요."
        ],
        [
          "홀의 군상화",
          "흰 드레스의 주름과 하늘을 배경으로 뻗은 왼쪽 위의 잔가지를 살펴보세요."
        ],
        [
          "침실의 작은 그림",
          "촛대 옆 작은 그림에서 모자챙과 뺨의 경계, 소매의 주름을 비교해 보세요."
        ]
      ]
    },
    "ar": {
      "title": "الحفظ الحديث وسجل الحفظ",
      "saves": [
        "في طور القصة، افتح «الإعدادات» ثم «الحفظ الحديث»، وفعّل الميزة واحفظ الإعدادات. تكون معطّلة عند التثبيت الأول. بعد تفعيلها تُحفظ حالتك تلقائيًا عند دخول الغرفة. حتى إذا حفظت يدويًا بعد القتال، تعود عند التحميل إلى لحظة الدخول. لا تُستهلك أشرطة الحبر. انسخ ملفات الحفظ ومجلد اللقطات قبل التحديث. تعمل اللقطات القديمة. اللقطات التي تحتفظ بأصوات الأعداء من غرفة أخرى تستخدم التنسيق 3 وتتطلب الإصدار v1.0.99 أو أحدث.",
        "اضغط F2 أثناء التحكم بالشخصية، أو أوقف اللعب مؤقتًا واختر «تحميل حفظ حديث» من «إدارة الجلسة». ابحث باسم الغرفة أو رقمها أو بملاحظة. قارن الصور ومدة اللعب ووقت الحفظ المحلي، أو اعرض سجلات الجلسة أو الإصدار نفسه. لتكرار المرور من باب، أضف سجل الغرفة التي غادرتها إلى المفضلة.",
        "تنقّل بين الخانات بمفتاحَي − و+، واحفظ بمفتاح F7 وحمّل بمفتاح F8. استخدم Alt الأيمن مع الأرقام العلوية 1 إلى 7 للحفظ، وCtrl الأيمن مع 0 إلى 9 للتحميل. تمتلئ الخانات 8 ثم 9 ثم 0. بعدها توضع أحدث نسخة في 0 وتُنقل الأقدم إلى السجل. الحد الافتراضي 10 نسخ تلقائية، ويمكن اختيار 3 أو 30 أو 100 أو بلا حد. لا تُحتسب النسخ اليدوية والمفضلة.",
        "يمسح التنظيف فقط النسخ التلقائية المؤرشفة المطابقة للتصفية خارج المفضلة. الملاحظة وحدها لا تحمي النسخة. شارك ملف ‎.rqz‎ الذي صدّرته لتبقى ملاحظاتك خاصة. حمّل النسخة المستوردة يدويًا من المفضلة. للنسخ الاحتياطي، اخرج من اللعبة وانسخ مجلد ‎saves/states/‎ كاملًا بما فيه ‎history/‎ و‎exports/‎."
      ],
      "heading": "ترميم ثماني لوحات لرؤساء العائلة",
      "drag": "اسحب الفاصل أو استخدم مفاتيح الأسهم للمقارنة. افتح الروابط أعلاه لتكبير الصور.",
      "original": "الأصل",
      "linkText": "قراءة دليل اللاعب",
      "credits": "مصادر بعض تفاصيل حزمة الدقة العالية",
      "plates": [
        [
          "مرسم المفتاح الذهبي",
          "لقطتان من داخل اللعبة بالزاوية والاقتصاص نفسيهما. تأمّل خصل الشعر والقلادة وزخارف المزهرية."
        ],
        [
          "اللوحات الثماني",
          "ارتفعت دقة كل لوحة من ‎192 × 256‎ إلى ‎768 × 1024‎ بكسل. تتبّع حواف طقم الشاي والخاتم والشمعدان في الظل. بقي الإطار بمحاذاة ورق الجدران. أُعيد رسم بعض التفاصيل في خامات v1.2.0 على اليمين وفق تقدير الفنان."
        ],
        [
          "قاعة اجتماعات المفتاح الفضي",
          "قارن ملامح الوجوه وثنيات الملابس في اللوحة فوق الطاولة الطويلة."
        ],
        [
          "اللوحة الجماعية في البهو",
          "لاحظ ثنيات الفستان الأبيض والأغصان الرفيعة على خلفية السماء."
        ],
        [
          "لوحة غرفة النوم الصغيرة",
          "تأمّل الوجه والكمّين في اللوحة الصغيرة بجوار الشمعدان."
        ]
      ]
    },
    "cs": {
      "title": "Moderní ukládání a historie",
      "saves": [
        "V příběhu zapni v nabídce Nastavení → Moderní ukládání tuto funkci a nastavení ulož. Po instalaci je vypnutá. Po zapnutí se hra automaticky ukládá při vstupu do místnosti. I ruční uložení po souboji tě při načtení vrátí k okamžiku vstupu. Inkoustové pásky se nespotřebují. Zálohujte uložené pozice a vlastní složky. Starší snímky fungují dál. Snímky se zvuky nepřátel z jiné místnosti používají formát 3 a vyžadují v1.0.99 nebo novější.",
        "Při ovládání postavy stiskni F2 nebo v pauze vyber Správa hry → Načíst moderní pozici. Hledej podle názvu či čísla místnosti nebo poznámky. Porovnej náhledy, herní čas a místní čas uložení. Můžeš omezit výběr na stejnou relaci či verzi. Chceš-li znovu projít dveřmi, přidej do oblíbených místnost, ze které jsi vyšel.",
        "Pozici vyber pomocí − a +, ulož klávesou F7 a načti klávesou F8. Pravý Alt s čísly 1–7 v horní řadě ukládá přímo, pravý Ctrl s 0–9 načítá. Automatické pozice se plní v pořadí 8, 9, 0. Pak je nejnovější vždy v 0 a starší přecházejí do historie. Limit je 3, 10 (výchozí), 30, 100 nebo bez omezení. Ruční a oblíbené pozice se nepočítají.",
        "Vyčištění archivu smaže jen vyfiltrované automatické pozice v archivu mimo oblíbené. Samotná poznámka je neochrání. Sdílej exportovaný soubor .rqz bez soukromých poznámek. Importovanou pozici načti z oblíbených. Pro zálohu ukonči hru a zkopíruj celou složku saves/states/ včetně history/ a exports/."
      ],
      "heading": "Obnova osmi rodinných portrétů",
      "drag": "Přetáhněte předěl nebo použijte šipky. Odkazy nad obrázkem otevřou větší verzi.",
      "original": "Původní",
      "linkText": "Přejít na příručku hráče",
      "credits": "Část detailů v balíčku HD pochází od",
      "plates": [
        [
          "Ateliér se zlatým klíčem",
          "Záběry ze hry mají stejný úhel i výřez. Prohlédněte si prameny vlasů, náhrdelník a vzor na váze."
        ],
        [
          "Osm portrétů",
          "Rozlišení každého obrazu vzrostlo ze 192 × 256 na 768 × 1024 pixelů. Sledujte obrysy čajové soupravy, prstenu a svícnu ve stínu. Rám a tapeta na sebe stále navazují. Některé detaily na texturách v1.2.0 vpravo jsou domyšlené."
        ],
        [
          "Zasedací síň se stříbrným klíčem",
          "Porovnejte tváře a záhyby oděvů na obraze nad dlouhým stolem."
        ],
        [
          "Skupinový portrét v hale",
          "Všimněte si záhybů bílých šatů a tenkých větví na pozadí oblohy."
        ],
        [
          "Obrázek v ložnici",
          "Prohlédněte si tvář a rukávy na obrázku vedle svícnu."
        ]
      ]
    },
    "de": {
      "title": "Moderne Spielstände und Speicherverlauf",
      "saves": [
        "Öffne im Storymodus Optionen → Moderne Spielstände, aktiviere die Funktion und speichere die Einstellungen. Bei einer Neuinstallation ist sie aus. Nach dem Einschalten speicherst du automatisch beim Betreten eines Raums. Auch wenn du erst nach einem Kampf manuell speicherst, kehrst du beim Laden zum Eingang zurück. Du verbrauchst keine Farbbänder. Vor dem Update Spielstände und eigene Snapshot-Ordner sichern. Alte Snapshots bleiben lesbar. Snapshots mit Gegnergeräuschen aus einem anderen Raum verwenden Format 3 und erfordern v1.0.99 oder neuer.",
        "Drücke F2, während du die Figur steuerst, oder wähle im Pausenmenü Sitzung → Modernen Spielstand laden. Suche nach Raumname, Nummer oder Notiz. Vergleiche Vorschaubilder, Spielzeit und lokale Speicherzeit oder filtere nach Sitzung und Version. Willst du erneut durch eine Tür gehen, markiere den Ausgangsraum als Favoriten.",
        "Wechsle mit − und + den Platz. F7 speichert, F8 lädt. Mit der rechten Alt-Taste und der oberen Zahlenreihe 1–7 speicherst du direkt, mit der rechten Strg-Taste und 0–9 lädst du. Automatische Spielstände belegen zuerst 8, 9 und 0. Danach liegt der neueste auf 0, ältere wandern ins Archiv. Zur Wahl stehen 3, 10 (Standard), 30, 100 oder unbegrenzt viele. Favoriten und manuelle Spielstände zählen extra.",
        "Beim Aufräumen werden nur gefilterte automatische Spielstände im Archiv gelöscht, die keine Favoriten sind. Eine Notiz allein schützt sie nicht. Gib die exportierte .rqz-Datei weiter, damit deine Notizen privat bleiben. Importe lädst du aus den Favoriten. Beende das Spiel für ein Backup und kopiere den gesamten Ordner saves/states/ samt history/ und exports/."
      ],
      "heading": "Acht Familienporträts restauriert",
      "drag": "Ziehe die Trennlinie oder nutze die Pfeiltasten. Die Links oben öffnen die Bilder in voller Größe.",
      "original": "Original",
      "linkText": "Zum Spielhandbuch",
      "credits": "Einzelne Details im HD-Paket stammen von",
      "plates": [
        [
          "Atelier · Goldschlüssel",
          "Beide Spielaufnahmen zeigen denselben Ausschnitt aus derselben Perspektive. Achte auf die Haarsträhnen, die Halskette und das Muster der Vase."
        ],
        [
          "Acht Porträts",
          "Die Bildfläche jedes Gemäldes wuchs von 192 × 256 auf 768 × 1024 Pixel. Folge den Umrissen von Teeservice, Ring und Leuchter bis in den Schatten. Rahmen und Tapete schließen weiterhin bündig aneinander an. Einige Details der Texturen aus v1.2.0 rechts sind frei ergänzt."
        ],
        [
          "Sitzungssaal · Silberschlüssel",
          "Vergleiche die Gesichter und die Stofffalten im Gemälde über dem langen Tisch."
        ],
        [
          "Gruppenbild in der Halle",
          "Achte auf die Falten des weißen Kleids und die feinen Zweige vor dem Himmel."
        ],
        [
          "Kleines Bild im Schlafzimmer",
          "Sieh dir das Gesicht und die Ärmel auf dem kleinen Bild neben dem Kerzenleuchter an."
        ]
      ]
    },
    "es": {
      "title": "Guardado moderno e historial de partidas",
      "saves": [
        "En el modo Historia, activa Opciones → Guardado moderno y guarda los ajustes. La función viene desactivada. Al activarla, la partida se guarda automáticamente al entrar en una sala. Aunque guardes a mano tras un combate, al cargar volverás al momento de entrar. No se gastan cintas de tinta. Haz una copia de tus partidas y de la carpeta de instantáneas. Las antiguas siguen funcionando. Las que conservan sonidos enemigos de otra sala usan el formato 3 y requieren la v1.0.99 o posterior.",
        "Pulsa F2 mientras controlas al personaje o pon el juego en pausa y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las miniaturas, el tiempo de juego y la hora local de guardado, o filtra por sesión y versión. Para volver a cruzar una puerta, añade a favoritas la partida de la sala de origen.",
        "Cambia de ranura con − y +. F7 guarda y F8 carga. Usa Alt derecho con los números superiores 1–7 para guardar directamente y Ctrl derecho con 0–9 para cargar. Los autoguardados llenan las ranuras 8, 9 y 0 por orden. Después, el más reciente va a la 0 y los anteriores pasan al historial. Puedes conservar 3, 10 (por defecto), 30, 100 o todos. Las partidas manuales y favoritas van aparte.",
        "La limpieza solo elimina los autoguardados archivados que coincidan con el filtro y no sean favoritos. Una nota por sí sola no los protege. Comparte el archivo .rqz exportado, que omite las notas privadas. Carga las partidas importadas desde Favoritas. Para hacer una copia, cierra el juego y copia toda la carpeta saves/states/, incluidas history/ y exports/."
      ],
      "heading": "Restauración de ocho retratos familiares",
      "drag": "Arrastra la línea o usa las flechas. Abre los enlaces de arriba para ver las imágenes ampliadas.",
      "original": "Original",
      "linkText": "Leer la guía de juego",
      "credits": "Algunos detalles del paquete HD proceden de",
      "plates": [
        [
          "Estudio · Llave de oro",
          "Las dos capturas del juego tienen el mismo ángulo y recorte. Fíjate en los mechones de pelo, el collar y los motivos del jarrón."
        ],
        [
          "Ocho retratos",
          "Cada lienzo pasa de 192 × 256 a 768 × 1024 píxeles. Sigue el contorno del juego de té, el anillo y el candelabro hasta la zona de sombra. El marco sigue encajando con el papel de la pared. Algunos detalles de las texturas v1.2.0 de la derecha son interpretaciones artísticas."
        ],
        [
          "Sala de reuniones · Llave de plata",
          "Compara los rostros y los pliegues de la ropa en el cuadro sobre la mesa larga."
        ],
        [
          "Retrato de grupo del vestíbulo",
          "Fíjate en los pliegues del vestido blanco y las ramitas que se recortan contra el cielo."
        ],
        [
          "Cuadro del dormitorio",
          "Observa el rostro y las mangas en el pequeño cuadro junto al candelabro."
        ]
      ]
    },
    "es-419": {
      "title": "Guardado moderno e historial de partidas",
      "saves": [
        "En el modo Historia, activa Opciones → Guardado moderno y guarda la configuración. La función viene desactivada. Al activarla, el juego guarda la partida al entrar en una sala. Aunque guardes manualmente después de un combate, al cargar volverás al momento de entrar. No se gastan cintas de tinta. Respalda tus partidas y la carpeta de capturas de estado. Las anteriores siguen funcionando. Las que guardan sonidos enemigos de otra sala usan el formato 3 y necesitan la v1.0.99 o posterior.",
        "Presiona F2 mientras controlas al personaje o pausa el juego y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las imágenes, el tiempo de juego y la hora local de guardado o filtra por sesión y versión. Para volver a cruzar una puerta, agrega a favoritas la partida de la sala de donde saliste.",
        "Cambia de espacio con − y +. F7 guarda y F8 carga. Usa Alt derecho con los números de la fila superior 1–7 para guardar y Ctrl derecho con 0–9 para cargar directamente. Los autoguardados llenan los espacios 8, 9 y 0 en orden. Después, el más reciente va al 0 y los anteriores pasan al historial. Puedes conservar 3, 10 (predeterminado), 30, 100 o todos. Las partidas manuales y favoritas se cuentan aparte.",
        "La limpieza solo borra los autoguardados archivados que coinciden con el filtro y no están en favoritos. Una nota por sí sola no los protege. Comparte el archivo .rqz exportado para mantener tus notas privadas. Carga las partidas importadas desde Favoritas. Para crear un respaldo, cierra el juego y copia la carpeta saves/states/ completa, incluidas history/ y exports/."
      ],
      "heading": "Restauración de ocho retratos familiares",
      "drag": "Mueve la línea con el mouse o las flechas. Abre los enlaces de arriba para ver las imágenes ampliadas.",
      "original": "Original",
      "linkText": "Leer la guía de juego",
      "credits": "Algunos detalles del paquete HD proceden de",
      "plates": [
        [
          "Estudio · Llave de oro",
          "Las dos capturas del juego tienen el mismo ángulo y recorte. Observa los mechones de cabello, el collar y el diseño del florero."
        ],
        [
          "Ocho retratos",
          "Cada lienzo pasa de 192 × 256 a 768 × 1024 pixeles. Sigue el contorno del juego de té, el anillo y el candelabro hasta la zona de sombra. El marco sigue encajando con el papel de la pared. Algunos detalles de las texturas v1.2.0 de la derecha son interpretaciones artísticas."
        ],
        [
          "Sala de reuniones · Llave de plata",
          "Compara los rostros y los pliegues de la ropa en el cuadro sobre la mesa larga."
        ],
        [
          "Retrato grupal del vestíbulo",
          "Fíjate en los pliegues del vestido blanco y las ramas finas que se distinguen contra el cielo."
        ],
        [
          "Cuadro de la habitación",
          "Observa el rostro y las mangas en el pequeño cuadro junto al candelabro."
        ]
      ]
    },
    "fr": {
      "title": "Sauvegardes modernes et historique",
      "saves": [
        "En mode Histoire, ouvrez Options → Sauvegardes modernes, activez la fonction puis enregistrez les réglages. Elle est désactivée à l’installation. Une fois activée, le jeu sauvegarde automatiquement à l’entrée de chaque salle. Même une sauvegarde manuelle après un combat vous ramène à l’instant où vous êtes entré. Aucun ruban encreur n’est consommé. Sauvegardez vos fichiers et dossiers personnalisés avant la mise à jour. Les anciens instantanés restent lisibles. Ceux qui conservent les sons ennemis d’une autre pièce utilisent le format 3 et exigent la v1.0.99 ou ultérieure.",
        "Appuyez sur F2 quand vous contrôlez le personnage, ou faites pause puis choisissez Session → Charger (moderne). Cherchez par nom ou numéro de salle, ou par note. Comparez les aperçus, la durée de jeu et l’heure locale, ou filtrez par session et par version. Pour repasser une porte, ajoutez la salle de départ aux favoris.",
        "Changez d’emplacement avec − et +. F7 sauvegarde, F8 charge. Utilisez Alt droit avec les chiffres 1 à 7 du haut du clavier pour sauvegarder directement, Ctrl droit avec 0 à 9 pour charger. Les sauvegardes automatiques remplissent les emplacements 8, 9 puis 0. Ensuite, la plus récente va en 0 et les anciennes rejoignent l’historique. Conservez-en 3, 10 par défaut, 30, 100 ou autant que vous voulez. Les sauvegardes manuelles et les favoris sont à part.",
        "Le nettoyage ne supprime que les sauvegardes automatiques archivées qui correspondent aux filtres et ne sont pas dans les favoris. Une note seule ne les protège pas. Partagez le fichier .rqz exporté pour garder vos notes privées. Chargez les imports depuis les favoris. Pour tout sauvegarder, quittez le jeu et copiez le dossier saves/states/ avec history/ et exports/."
      ],
      "heading": "Restauration de huit portraits de famille",
      "drag": "Faites glisser le curseur ou utilisez les flèches. Les liens ci-dessus ouvrent les images en grand.",
      "original": "Original",
      "linkText": "Lire le guide de jeu",
      "credits": "Certains détails du pack HD proviennent de",
      "plates": [
        [
          "Atelier · Clé d’or",
          "Les deux captures du jeu ont le même angle de vue et le même cadrage. Observez les mèches de cheveux, le collier et les motifs du vase."
        ],
        [
          "Huit portraits",
          "Chaque toile passe de 192 × 256 à 768 × 1024 pixels. Suivez les contours du service à thé, de la bague et du chandelier jusque dans l’ombre. Le cadre reste aligné sur le papier peint. Certains détails des textures v1.2.0 à droite relèvent de l’interprétation."
        ],
        [
          "Salle de réunion · Clé d’argent",
          "Comparez les visages et les plis des vêtements dans le tableau au-dessus de la longue table."
        ],
        [
          "Portrait de groupe du hall",
          "Repérez les plis de la robe blanche et les fines branches qui se détachent sur le ciel."
        ],
        [
          "Petit tableau de la chambre",
          "Observez le visage et les manches dans le petit tableau à côté du chandelier."
        ]
      ]
    },
    "it": {
      "title": "Salvataggi moderni e cronologia",
      "saves": [
        "In modalità Storia, apri Opzioni → Salvataggi moderni, attiva la funzione e salva le impostazioni. Alla prima installazione è disattivata. Una volta attiva, il gioco salva automaticamente all’ingresso di ogni stanza. Anche se salvi a mano dopo uno scontro, al caricamento tornerai al momento dell’ingresso. Non consumi nastri d’inchiostro. Fai una copia dei salvataggi e delle cartelle personalizzate. Le vecchie istantanee restano leggibili. Quelle con suoni dei nemici di un’altra stanza usano il formato 3 e richiedono la v1.0.99 o successiva.",
        "Premi F2 quando controlli il personaggio oppure metti in pausa e scegli Sessione → Carica salvataggio moderno. Cerca per nome o numero della stanza o per nota. Confronta le anteprime, il tempo di gioco e l’ora locale o filtra per sessione e versione. Per riattraversare una porta, aggiungi ai preferiti il salvataggio della stanza di partenza.",
        "Cambia slot con − e +. F7 salva e F8 carica. Usa Alt destro con i numeri 1–7 della fila superiore per salvare direttamente, Ctrl destro con 0–9 per caricare. I salvataggi automatici riempiono gli slot 8, 9 e 0 in ordine. Poi il più recente va nello 0 e i precedenti passano alla cronologia. Puoi tenerne 3, 10 (predefinito), 30, 100 o quanti ne vuoi. I preferiti e i salvataggi manuali sono esclusi dal conteggio.",
        "La pulizia rimuove solo i salvataggi automatici archiviati che corrispondono ai filtri e non sono tra i preferiti. Una nota da sola non li protegge. Condividi il file .rqz esportato per tenere private le note. Carica i salvataggi importati dai preferiti. Per il backup, chiudi il gioco e copia tutta la cartella saves/states/, incluse history/ ed exports/."
      ],
      "heading": "Il restauro degli otto ritratti di famiglia",
      "drag": "Trascina la linea o usa le frecce. I link in alto aprono le immagini a piena risoluzione.",
      "original": "Originale",
      "linkText": "Leggi la guida di gioco",
      "credits": "Alcuni dettagli del pacchetto HD provengono da",
      "plates": [
        [
          "Atelier · Chiave d’oro",
          "Le due immagini di gioco hanno la stessa angolazione e lo stesso ritaglio. Osserva le ciocche di capelli, la collana e i motivi sul vaso."
        ],
        [
          "Otto ritratti",
          "Ogni tela passa da 192 × 256 a 768 × 1024 pixel. Segui nell’ombra i contorni del servizio da tè, dell’anello e del candeliere. Cornice e carta da parati restano allineate. Alcuni particolari delle texture v1.2.0 a destra sono interpretazioni artistiche."
        ],
        [
          "Sala riunioni · Chiave d’argento",
          "Confronta i volti e le pieghe degli abiti nel dipinto sopra il lungo tavolo."
        ],
        [
          "Ritratto di gruppo nell’atrio",
          "Nota le pieghe dell’abito bianco e i rami sottili che si stagliano contro il cielo."
        ],
        [
          "Quadretto in camera da letto",
          "Osserva il viso e le maniche nel quadretto accanto al candelabro."
        ]
      ]
    },
    "pl": {
      "title": "Nowoczesne zapisy i historia",
      "saves": [
        "W trybie fabularnym otwórz Opcje → Nowoczesne zapisy, włącz tę funkcję i zapisz ustawienia. Po instalacji jest wyłączona. Gdy ją włączysz, gra automatycznie zapisze stan przy wejściu do pomieszczenia. Nawet ręczny zapis po walce przywróci po wczytaniu moment wejścia. Nie zużywasz taśmy do maszyny. Zrób kopię zapisów i własnych folderów. Starsze migawki nadal działają. Migawki z dźwiękami wrogów z innego pomieszczenia używają formatu 3 i wymagają v1.0.99 lub nowszej.",
        "Podczas sterowania postacią naciśnij F2 albo wstrzymaj grę i wybierz Sesja → Wczytaj nowoczesny zapis. Szukaj po nazwie lub numerze pomieszczenia albo treści notatki. Porównaj miniatury, czas gry i lokalny czas zapisu lub filtruj według sesji i wersji. Aby przejść przez drzwi ponownie, dodaj do ulubionych zapis z poprzedniego pomieszczenia.",
        "Zmieniaj miejsce klawiszami − i +. F7 zapisuje, F8 wczytuje. Prawy Alt z cyframi 1–7 w górnym rzędzie zapisuje bezpośrednio, prawy Ctrl z 0–9 wczytuje. Autozapisy zajmują kolejno miejsca 8, 9 i 0. Potem najnowszy trafia do 0, a starsze do historii. Możesz zachować 3, 10 (domyślnie), 30, 100 lub dowolną liczbę autozapisów. Ręczne zapisy i ulubione liczą się osobno.",
        "Czyszczenie usuwa tylko archiwalne autozapisy pasujące do filtrów i nienależące do ulubionych. Sama notatka ich nie chroni. Udostępnij wyeksportowany plik .rqz bez prywatnych notatek. Zaimportowany zapis wczytasz z ulubionych. Aby utworzyć kopię, zamknij grę i skopiuj cały folder saves/states/ wraz z history/ i exports/."
      ],
      "heading": "Renowacja ośmiu portretów rodzinnych",
      "drag": "Przeciągnij suwak lub użyj strzałek. Odnośniki powyżej otwierają obrazy w pełnym rozmiarze.",
      "original": "Oryginał",
      "linkText": "Przeczytaj poradnik gracza",
      "credits": "Autorzy niektórych detali z pakietu HD",
      "plates": [
        [
          "Pracownia · Złoty klucz",
          "Oba ujęcia z gry mają ten sam kąt kamery i identyczny kadr. Przyjrzyj się pasmom włosów, naszyjnikowi i wzorom na wazonie."
        ],
        [
          "Osiem portretów",
          "Rozdzielczość każdego płótna wzrosła ze 192 × 256 do 768 × 1024 pikseli. Przyjrzyj się krawędziom serwisu do herbaty, pierścienia i świecznika w cieniu. Rama i tapeta nadal do siebie pasują. Część szczegółów tekstur v1.2.0 po prawej to interpretacja artystyczna."
        ],
        [
          "Sala obrad · Srebrny klucz",
          "Porównaj twarze i fałdy ubrań na obrazie nad długim stołem."
        ],
        [
          "Portret grupowy w holu",
          "Zwróć uwagę na fałdy białej sukni i cienkie gałązki na tle nieba."
        ],
        [
          "Obrazek w sypialni",
          "Przyjrzyj się twarzy i rękawom na obrazku obok świecznika."
        ]
      ]
    },
    "pt-BR": {
      "title": "Salvamento moderno e histórico",
      "saves": [
        "No modo História, abra Opções → Salvamento moderno, ative o recurso e salve as configurações. Ele vem desativado. Depois de ativado, o jogo salva automaticamente ao entrar em cada sala. Mesmo se você salvar manualmente após um combate, ao carregar voltará ao momento da entrada. Não há consumo de fitas de tinta. Faça backup dos seus dados e das pastas personalizadas. Os estados antigos continuam compatíveis. Os que guardam sons de inimigos de outra sala usam o formato 3 e exigem a v1.0.99 ou posterior.",
        "Pressione F2 enquanto controla o personagem ou pause o jogo e escolha Sessão → Carregar salvamento moderno. Busque pelo nome ou número da sala ou por uma nota. Compare as miniaturas, o tempo de jogo e o horário local ou filtre por sessão e versão. Para atravessar uma porta de novo, adicione aos favoritos o salvamento da sala de origem.",
        "Alterne entre os espaços com − e +. F7 salva e F8 carrega. Use Alt direito com os números 1–7 da fileira superior para salvar diretamente e Ctrl direito com 0–9 para carregar. Os salvamentos automáticos ocupam os espaços 8, 9 e 0 nessa ordem. Depois, o mais recente vai para o 0 e os anteriores vão para o histórico. Guarde 3, 10 (padrão), 30, 100 ou quantos quiser. Favoritos e salvamentos manuais ficam fora da conta.",
        "A limpeza remove apenas os salvamentos automáticos arquivados que correspondem aos filtros e não estão nos favoritos. Uma nota sozinha não os protege. Compartilhe o arquivo .rqz exportado para manter suas notas privadas. Carregue os arquivos importados pelos favoritos. Para fazer backup, feche o jogo e copie toda a pasta saves/states/, incluindo history/ e exports/."
      ],
      "heading": "Restauração dos oito retratos de família",
      "drag": "Arraste a linha ou use as setas. Os links acima abrem as imagens em tamanho real.",
      "original": "Original",
      "linkText": "Ler o guia do jogador",
      "credits": "Alguns detalhes do pacote HD vêm de",
      "plates": [
        [
          "Ateliê · Chave de ouro",
          "As duas capturas do jogo têm o mesmo ângulo e o mesmo recorte. Repare nos fios de cabelo, no colar e nos desenhos do vaso."
        ],
        [
          "Oito retratos",
          "Cada pintura passou de 192 × 256 para 768 × 1024 pixels. Acompanhe os contornos do jogo de chá, do anel e do castiçal na sombra. A moldura continua alinhada ao papel de parede. Alguns detalhes das texturas v1.2.0 à direita são interpretações artísticas."
        ],
        [
          "Sala de reuniões · Chave de prata",
          "Compare os rostos e as dobras das roupas no quadro acima da mesa comprida."
        ],
        [
          "Retrato de grupo no saguão",
          "Repare nas dobras do vestido branco e nos galhos finos contra o céu."
        ],
        [
          "Quadro do quarto",
          "Observe o rosto e as mangas no pequeno quadro ao lado do castiçal."
        ]
      ]
    },
    "pt-PT": {
      "title": "Gravações modernas e histórico",
      "saves": [
        "No modo História, ativa as gravações modernas nas Opções e guarda as definições. Esta função vem desativada. Depois de a ativares, o jogo guarda o progresso à entrada de cada sala. Mesmo que graves manualmente depois de um combate, ao carregar voltas ao momento da entrada. Não gastas fitas de tinta. Faz uma cópia dos dados e das pastas personalizadas. Os estados antigos continuam a funcionar. Os que guardam sons de inimigos de outra sala usam o formato 3 e exigem a v1.0.99 ou posterior.",
        "Prime F2 enquanto controlas a personagem ou faz uma pausa e escolhe a opção de carregar uma gravação moderna em Sessão. Pesquisa pelo nome ou número da sala ou por uma nota. Compara as miniaturas, o tempo de jogo e a hora local ou filtra por sessão e versão. Para voltares a passar por uma porta, adiciona às favoritas a gravação da sala de onde saíste.",
        "Muda de espaço com − e +. F7 grava e F8 carrega. Usa Alt direito com os números 1–7 da fila superior para gravar diretamente e Ctrl direito com 0–9 para carregar. As gravações automáticas ocupam os espaços 8, 9 e 0 por esta ordem. Depois, a mais recente fica no 0 e as anteriores passam para o histórico. Podes guardar 3, 10 (predefinição), 30, 100 ou todas. As gravações manuais e favoritas ficam de fora da contagem.",
        "A limpeza só elimina as gravações automáticas arquivadas que correspondem aos filtros e não estão nas favoritas. Uma nota por si só não as protege. Partilha o ficheiro .rqz exportado para manteres as notas privadas. Carrega as gravações importadas a partir das favoritas. Para fazeres uma cópia de segurança, fecha o jogo e copia toda a pasta saves/states/, incluindo history/ e exports/."
      ],
      "heading": "Restauro dos oito retratos de família",
      "drag": "Arrasta a linha ou usa as setas. As ligações acima abrem as imagens em tamanho real.",
      "original": "Original",
      "linkText": "Ler o guia do jogador",
      "credits": "Alguns detalhes do pacote HD vêm de",
      "plates": [
        [
          "Ateliê · Chave de ouro",
          "As duas capturas do jogo têm o mesmo ângulo e o mesmo enquadramento. Repara nos fios de cabelo, no colar e nos motivos da jarra."
        ],
        [
          "Oito retratos",
          "Cada pintura passou de 192 × 256 para 768 × 1024 píxeis. Segue os contornos do jogo de chá, do anel e do castiçal na sombra. A moldura continua alinhada com o papel de parede. Alguns detalhes das texturas v1.2.0 à direita são interpretações artísticas."
        ],
        [
          "Sala de reuniões · Chave de prata",
          "Compara os rostos e as pregas da roupa no quadro sobre a mesa comprida."
        ],
        [
          "Retrato de grupo no átrio",
          "Repara nas pregas do vestido branco e nos ramos finos que se destacam contra o céu."
        ],
        [
          "Quadro do quarto",
          "Observa o rosto e as mangas no pequeno quadro ao lado do castiçal."
        ]
      ]
    },
    "ru": {
      "title": "Современные сохранения и история",
      "saves": [
        "В сюжетном режиме откройте «Настройки → Современные сохранения», включите функцию и сохраните настройки. При первой установке она выключена. После включения игра автоматически сохраняется при входе в комнату. Даже если сохраниться вручную после боя, загрузка вернёт вас к моменту входа. Ленты не расходуются. Сделайте копию сохранений и своих папок. Старые снимки работают. Для снимков формата 3 со звуками врагов из другой комнаты нужна v1.0.99 или новее.",
        "Когда вы управляете персонажем, нажмите F2 или на паузе выберите «Сеанс → Загрузить новое сохранение». Ищите по названию или номеру комнаты либо по заметке. Сравните снимки, игровое время и местное время записи. Можно отобрать записи одного сеанса или версии. Чтобы снова пройти через дверь, добавьте в избранное запись из комнаты, откуда вы вышли.",
        "Меняйте слот клавишами − и +. F7 сохраняет, F8 загружает. Правый Alt с цифрами 1–7 верхнего ряда сохраняет в указанный слот, правый Ctrl с 0–9 загружает его. Сначала заполняются слоты 8, 9 и 0. Затем новая запись попадает в 0, а более старые уходят в историю. Можно хранить 3, 10 (по умолчанию), 30, 100 автосохранений или снять ограничение. Ручные записи и избранное учитываются отдельно.",
        "Очистка удаляет из архива только подходящие под фильтры автосохранения вне избранного. Заметка сама по себе не защищает от удаления. Делитесь экспортированным файлом .rqz без личных заметок. Импортированные записи загружайте из избранного. Для резервной копии закройте игру и скопируйте всю папку saves/states/ вместе с history/ и exports/."
      ],
      "heading": "Реставрация восьми семейных портретов",
      "drag": "Перетащите разделитель или нажимайте стрелки. Ссылки сверху открывают изображения в полном размере.",
      "original": "Оригинал",
      "linkText": "Открыть руководство игрока",
      "credits": "Отдельные детали HD-пакета заимствованы у",
      "plates": [
        [
          "Мастерская · Золотой ключ",
          "Оба игровых снимка сделаны с одной точки и одинаково обрезаны. Рассмотрите пряди волос, ожерелье и узор на вазе."
        ],
        [
          "Восемь портретов",
          "Разрешение каждого полотна выросло со 192 × 256 до 768 × 1024 пикселей. Проследите, как уходят в тень контуры чайного сервиза, кольца и подсвечника. Стык рамы и обоев остался на месте. Некоторые детали текстур v1.2.0 справа дорисованы по предположению художника."
        ],
        [
          "Зал заседаний · Серебряный ключ",
          "Сравните лица и складки одежды на картине над длинным столом."
        ],
        [
          "Групповой портрет в холле",
          "Обратите внимание на складки белого платья и тонкие ветви на фоне неба."
        ],
        [
          "Картина в спальне",
          "Рассмотрите лицо и рукава на небольшой картине рядом с подсвечником."
        ]
      ]
    },
    "tr": {
      "title": "Modern kayıtlar ve kayıt geçmişi",
      "saves": [
        "Hikâye modunda Ayarlar → Modern kayıtlar bölümünü aç, özelliği etkinleştir ve ayarları kaydet. İlk kurulumda kapalıdır. Bu özellik açıkken oyun odaya girdiğin anda otomatik olarak kaydedilir. Çatışmadan sonra elle kaydetsen bile yüklediğinde odaya girdiğin ana dönersin. Mürekkep şeridi harcamazsın. Kayıtları ve özel klasörleri yedekleyin. Eski kayıtlar açılır. Başka bir odadan düşman sesleri taşıyan biçim 3 anlık kayıtları için v1.0.99 veya üzeri gerekir.",
        "Karakteri kontrol ederken F2’ye bas veya oyunu duraklatıp Oturum → Modern kaydı yükle seçeneğini kullan. Oda adı, numarası veya notla ara. Önizlemeleri, oyun süresini ve yerel kayıt saatini karşılaştır ya da oturuma ve sürüme göre filtrele. Bir kapıdan tekrar geçmek için çıktığın odanın kaydını favorilere ekle.",
        "− ve + ile yuva değiştir. F7 kaydeder, F8 yükler. Doğrudan kaydetmek için sağ Alt ile üst sıradaki 1–7 tuşlarını, yüklemek için sağ Ctrl ile 0–9 tuşlarını kullan. Otomatik kayıtlar sırayla 8, 9 ve 0’ı doldurur. Sonra en yeni kayıt 0’a, eskiler geçmişe gider. 3, 10 (varsayılan), 30, 100 veya sınırsız otomatik kayıt tutabilirsin. Elle kaydettiklerin ve favorilerin ayrı sayılır.",
        "Temizlik yalnızca filtreye uyan, favorilere eklenmemiş eski otomatik kayıtları arşivden siler. Tek başına not eklemek kaydı korumaz. Notlarını gizli tutmak için dışa aktardığın .rqz dosyasını paylaş. İçe aktardığın kayıtları favorilerden yükle. Yedeklemek için oyundan çık ve history/ ile exports/ dâhil tüm saves/states/ klasörünü kopyala."
      ],
      "heading": "Sekiz aile portresinin onarımı",
      "drag": "Ayırıcıyı sürükleyin veya ok tuşlarını kullanın. Üstteki bağlantılar görselleri tam boyutta açar.",
      "original": "Özgün",
      "linkText": "Oyuncu rehberini aç",
      "credits": "HD paketindeki bazı ayrıntıların kaynakları",
      "plates": [
        [
          "Atölye · Altın anahtar",
          "İki oyun görüntüsü de aynı açıdan alındı ve aynı şekilde kırpıldı. Saç tellerine, kolyeye ve vazonun desenlerine bakın."
        ],
        [
          "Sekiz portre",
          "Her tuvalin çözünürlüğü 192 × 256 pikselden 768 × 1024 piksele çıktı. Çay takımının, yüzüğün ve şamdanın gölgede kalan hatlarını inceleyin. Çerçeveyle duvar kâğıdının birleştiği yer aynı kaldı. Sağdaki v1.2.0 dokularında bazı ayrıntılar yorum katılarak çizildi."
        ],
        [
          "Toplantı odası · Gümüş anahtar",
          "Uzun masanın üzerindeki tabloda yüzleri ve giysilerin kıvrımlarını karşılaştırın."
        ],
        [
          "Holdeki grup portresi",
          "Beyaz elbisenin kıvrımlarına ve gökyüzünün önünde beliren ince dallara dikkat edin."
        ],
        [
          "Yatak odasındaki küçük tablo",
          "Şamdanın yanındaki küçük tabloda yüze ve giysinin kollarına bakın."
        ]
      ]
    },
    "uk": {
      "title": "Сучасні збереження та історія",
      "saves": [
        "У сюжетному режимі відкрийте «Налаштування → Сучасні збереження», увімкніть функцію й збережіть налаштування. Після встановлення вона вимкнена. Коли ви її ввімкнете, гра автоматично зберігатиметься при вході до кімнати. Навіть якщо зберегти гру вручну після бою, завантаження поверне вас до моменту входу. Стрічки не витрачаються. Зробіть копію збережень і власних папок. Старі знімки працюють. Знімки формату 3 зі звуками ворогів з іншої кімнати потребують v1.0.99 або новішої версії.",
        "Коли керуєте персонажем, натисніть F2 або на паузі виберіть «Сеанс → Завантажити сучасне збереження». Шукайте за назвою чи номером кімнати або нотаткою. Порівняйте знімки, тривалість гри й місцевий час запису або відфільтруйте записи за сеансом чи версією. Щоб знову пройти крізь двері, додайте до обраного запис із кімнати, з якої вийшли.",
        "Змінюйте слот клавішами − і +. F7 зберігає, F8 завантажує. Правий Alt із цифрами 1–7 верхнього ряду зберігає у вибраний слот, правий Ctrl із 0–9 завантажує з нього. Спершу заповнюються слоти 8, 9 і 0. Потім найновіший запис потрапляє до 0, а старіші переходять до історії. Можна зберігати 3, 10 (типово), 30, 100 автозбережень або зняти обмеження. Ручні записи й обране рахуються окремо.",
        "Очищення вилучає з архіву лише ті автозбереження, що відповідають фільтрам і не належать до обраного. Сама нотатка не захищає запис. Діліться експортованим файлом .rqz без приватних нотаток. Імпортовані записи завантажуйте з обраного. Для резервної копії закрийте гру та скопіюйте всю папку saves/states/ разом із history/ та exports/."
      ],
      "heading": "Відновлення восьми родинних портретів",
      "drag": "Перетягуйте роздільник або натискайте стрілки. Посилання вгорі відкривають повнорозмірні зображення.",
      "original": "Оригінал",
      "linkText": "Відкрити посібник гравця",
      "credits": "Джерела окремих деталей HD-пакета",
      "plates": [
        [
          "Майстерня · Золотий ключ",
          "Обидва знімки з гри зроблено з одного ракурсу й однаково обрізано. Роздивіться пасма волосся, намисто й візерунок на вазі."
        ],
        [
          "Вісім портретів",
          "Роздільність кожного полотна зросла зі 192 × 256 до 768 × 1024 пікселів. Простежте, як у тіні змінюються обриси чайного сервізу, каблучки та свічника. Рама й шпалери стикуються як раніше. Деякі деталі текстур v1.2.0 праворуч домальовано на розсуд художника."
        ],
        [
          "Зала засідань · Срібний ключ",
          "Порівняйте обличчя та складки одягу на картині над довгим столом."
        ],
        [
          "Груповий портрет у холі",
          "Зверніть увагу на складки білої сукні й тонкі гілки на тлі неба."
        ],
        [
          "Картина в спальні",
          "Роздивіться обличчя та рукави на невеликій картині поруч зі свічником."
        ]
      ]
    }
  };
  const make = (tag, text, className) => {
    const node = document.createElement(tag);
    if (text) node.textContent = text;
    if (className) node.className = className;
    return node;
  };
  const ltr = node => {
    node.dir = 'ltr';
    return node;
  };
  const section = (id, number, title) => {
    const host = document.getElementById(id);
    const heading = make('h2', title);
    heading.id = id + '-title';
    host.setAttribute('aria-labelledby', heading.id);
    host.replaceChildren(ltr(make('div', number, 'kicker')), heading);
    return host;
  };
  let selected = 0;
  const positions = gallery.map(() => 50);
  return function renderSpotlight(language) {
    const locale = Object.prototype.hasOwnProperty.call(content, language) ? language : 'en';
    const {title, saves, heading, drag, original, linkText, credits, plates} = content[locale];
    const host = section('portraits', '02A / PS2 × HD · v1.2.0', heading);
    const controls = make('div', '', 'switch');
    controls.setAttribute('role', 'group');
    controls.setAttribute('aria-label', heading);
    const plate = make('figure', '', 'rx-plate');
    plate.id = 'rx-portrait-plate';
    const buttons = plates.map(([label], i) => {
      const button = make('button', label);
      button.type = 'button';
      button.setAttribute('aria-controls', plate.id);
      button.onclick = () => show(i);
      return button;
    });
    controls.append(...buttons);
    host.append(controls, plate);

    function show(index) {
      selected = index;
      buttons.forEach((button, i) => button.setAttribute('aria-pressed', String(i === index)));
      const [before, after, width, height, source] = gallery[index];
      const [name, description] = plates[index];
      const hd = 'HD · v1.2.0';
      const sd = original + ' · PS2';
      const area = ltr(make('div', '', 'compare'));
      area.style.aspectRatio = width + '/' + height;
      const photo = (url, tag, style) => {
        const image = make('img', '', style);
        image.width = width;
        image.height = height;
        image.alt = name + ' · ' + tag;
        image.loading = 'lazy';
        image.decoding = 'async';
        image.src = url;
        return image;
      };
      const slider = make('input');
      slider.type = 'range';
      slider.min = '0';
      slider.max = '100';
      slider.setAttribute('aria-label', name + ' · ' + drag);
      slider.setAttribute('aria-describedby', 'rx-portrait-copy');
      const set = value => {
        positions[index] = value;
        slider.value = String(value);
        slider.setAttribute('aria-valuetext', 'PS2 ' + value + '% · HD ' + (100 - value) + '%');
        area.style.setProperty('--at', value + '%');
      };
      slider.oninput = () => set(slider.valueAsNumber);
      set(positions[index]);
      slider.setAttribute('aria-orientation', 'horizontal');
      const hdImage = photo(after, hd);
      const sdImage = photo(before, sd, 'before');
      const seam = make('span', '', 'seam');
      seam.setAttribute('aria-hidden', 'true');
      area.append(hdImage, sdImage, seam, slider);
      const links = ltr(make('div', '', 'rx-sources'));
      for (const [url, label] of [[before, sd], [after, hd]]) {
        const a = make('a', label + ' ↗');
        a.href = url;
        a.target = '_blank';
        a.rel = 'noopener noreferrer';
        links.append(a);
      }
      const frame = make('div', '', 'rx-frame');
      frame.append(links, area);
      const caption = make('figcaption');
      const blurb = make('p', description);
      blurb.id = 'rx-portrait-copy';
      blurb.setAttribute('aria-live', 'polite');
      caption.append(ltr(make('small', [index + 1, gallery.length].map(n => String(n).padStart(2, '0')).join(' / '))), make('h3', name),
        ltr(make('small', source)), blurb, make('p', '↔  ' + drag, 'rx-hint'));
      plate.replaceChildren(frame, caption);
    }
    show(selected);
    const note = make('p', '', 'rx-credit');
    note.append(document.createTextNode(credits + '  '), ltr(make('bdi', 'JuanchoTexHD / JuanchoTex HD · RE-ENHANCE')));
    host.append(note);

    const historyPanel = section('history', '02B / F2 · F7 · F8', title);
    const list = make('div', '', 'rx-history');
    const symbols = ['01 / PS2', '02 / F2', '03 / 8 → 9 → 0', '04 / .rqz'];
    saves.forEach((paragraph, index) => {
      const item = make('div');
      item.append(ltr(make('small', symbols[index])), make('p', paragraph));
      list.append(item);
    });
    const link = make('a', linkText + ' ↗', 'outline');
    link.href = 'https://github.com/alexpad308/recvx-native/blob/main/docs/README.' + locale + '.md';
    const row = make('div', '', 'row');
    row.append(link);
    historyPanel.append(list, row);
  };
})();