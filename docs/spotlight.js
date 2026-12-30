'use strict';

// The room pair is from the first HD pack. The remaining plates are texture crops.
window.renderSpotlight = (() => {
  const gallery = [
    ['room-original.webp', 'room-hd.webp', 1920, 1080, 'v1.0.0', 'RM1040'],
    ['portraits-before.webp', 'portraits-after.webp', 1920, 1280, 'v1.2.0', '192 × 256 → 768 × 1024'],
    ['detail-before.webp', 'detail-after.webp', 1024, 1024, 'v1.2.0', 'RM1040 / RM9250']
  ];
  const content = {
    "zh-CN": {
      "title": "现代存档与历史",
      "saves": [
        "剧情模式下，在「增强设置 → 现代存档」开启总开关并保存。新装默认关闭，开启后进房会自动保存。手动保存也记录进房时刻。即使打完一场战斗才按保存，读档时仍会回到入口。快照不耗色带，重要进度可另用打字机保存。",
        "角色可操作时按 F2，或暂停后选「游戏管理 → 读取现代存档」。输入房间名、编号或备注搜索，再对照缩略图、游戏时长和本地保存时间。可筛选同一会话或同一版本。想重走某扇门，请先收藏出发房间的记录。",
        "用 − 和 + 换槽，F7 保存、F8 直读。右 Alt 加主键盘 1–7 指定保存，右 Ctrl 加 0–9 直接读取。自动槽依次写入 8、9、0，写满后新档进入 0，较早的记录转入历史。默认共保留 10 份自动档，也可选 3、30、100 或无限。手动档和收藏另计。",
        "清理仅移除筛选范围内已归档且未收藏的自动档。只写备注无法防止清理。分享时请发送「导出」生成的 .rqz，私人备注不会随包发送。导入后到收藏中手动读取。备份请退出游戏，复制整个 saves/states/，包括 history/ 和 exports/。"
      ],
      "text": [
        "八幅家主肖像的修复",
        "画室实拍",
        "八幅画芯",
        "手部与裂口",
        "拖动分界线，或用方向键对比。点击上方图名可查看大图。",
        "原盘",
        "查看完整玩家指南",
        "高清包部分细节素材来自",
        "先看右侧父亲怀里的两个婴儿。两张画面均来自 RM1040 的实机回放，镜头、时刻相同。左侧为美版 PS2 原盘，右侧为首版高清包 v1.0.0。另两组直接对比原盘与 v1.2.0 的贴图。",
        "每幅画芯从 192 × 256 提升至 768 × 1024。找找茶具、戒指和烛台，观察精修后轮廓与暗部的变化。画框和与墙纸衔接的边缘沿用原来的布局。右侧来自 v1.2.0 贴图，部分细节为推测性补绘。",
        "从左上看起，父亲的手托住双婴，右上的白手套环握银烛台，拇指压在前方。左下的老人从信背扣住纸边。右下破损版也用了同一份烛台修稿，原有斜向裂口依旧可见。以上均为贴图局部。"
      ]
    },
    "zh-TW": {
      "title": "現代存檔與歷史",
      "saves": [
        "劇情模式下，在「增強設定 → 現代存檔」開啟功能並儲存設定。新安裝時預設關閉，啟用後進房就會自動儲存。手動存檔也會記錄進房時的狀態。即使打完一場戰鬥才存檔，讀取時仍會回到入口。快照不耗色帶，重要進度可另用打字機儲存。",
        "可以操控角色時按 F2，或暫停後選「遊戲管理 → 讀取現代存檔」。依房間名稱、編號或備註搜尋，再比對縮圖、遊戲時長和本機儲存時間。可篩選同一工作階段或版本。想再次穿過某扇門，請先收藏出發房間的記錄。",
        "用 − 和 + 切換欄位，F7 儲存、F8 直接讀取。右 Alt 加主鍵盤 1–7 指定儲存，右 Ctrl 加 0–9 直接讀取。自動存檔依序寫入 8、9、0，寫滿後新檔進入 0，較早的記錄移入歷史。預設共保留 10 份，也可選 3、30、100 或無限。手動存檔和收藏另計。",
        "清理只會移除符合篩選條件、已歸檔且未收藏的自動存檔。只寫備註無法防止清理。分享時請傳送「匯出」產生的 .rqz，私人備註會留在本機。匯入後到收藏中手動讀取。備份請退出遊戲，複製整個 saves/states/，包括 history/ 和 exports/。"
      ],
      "text": [
        "八幅家主肖像的修復",
        "畫室實機畫面",
        "八幅畫作",
        "手部與裂痕",
        "拖曳分隔線或使用方向鍵比較。選取上方的圖片連結可放大查看。",
        "原版",
        "閱讀完整玩家指南",
        "高畫質包部分細節素材來自",
        "先看右側父親懷裡的兩個嬰兒。兩張實機截圖均來自 RM1040 同一時刻、相同角度的重播。左側是美版 PS2 原始貼圖，右側是首版高畫質包 v1.0.0。另兩組直接比較原版與 v1.2.0 的貼圖。",
        "每幅畫作從 192 × 256 提升至 768 × 1024 像素。找找茶具、戒指和燭臺，留意陰影中的輪廓。畫框與壁紙的銜接位置維持原樣。右側取自 v1.2.0 貼圖，部分細節為推測性補繪。",
        "左上是父親托住雙嬰的手，右上白手套握住銀燭臺，拇指壓在前方。左下的老人從信紙背面扣住紙邊。右下破損版沿用同一份燭臺修稿，原有斜向裂痕依然清晰。四張皆是局部貼圖。"
      ]
    },
    "en": {
      "title": "Modern saves and history",
      "saves": [
        "In Story mode, open Options → Modern saves, switch it on and save your settings. It’s off on a fresh install. Once enabled, entering a room triggers an autosave by default. Manual saves also capture the moment you entered. Save after a fight and you’ll still return to the entrance. Snapshots cost no ink ribbons.",
        "Press F2 while you control your character, or pause and choose Session → Load modern save. Search by room name, number or note. Compare thumbnails, play time and local timestamps, or filter by session or build. To retry a doorway transition, mark the room you left as a favorite.",
        "Cycle slots with − and +. F7 saves and F8 loads directly. Use Right Alt with the top-row keys 1–7 to save, or Right Ctrl with 0–9 to load. Autosaves fill 8, 9, then 0. After that the newest goes to 0 and older entries move into history. Keep 3, 10 (default), 30, 100 or unlimited autosaves. Manual saves and favorites are extra.",
        "Clear archives removes only non-favorite autosaves in the filtered archives. Notes alone won’t protect them. Share the exported .rqz to keep notes private. Imported entries appear in Favorites for manual loading. For a full snapshot backup, quit the game and copy all of saves/states/, including history/ and exports/."
      ],
      "text": [
        "Restoring the eight family portraits",
        "In the gallery",
        "Eight portraits",
        "Hands and torn canvas",
        "Drag the divider or use the arrow keys. Open either image link above for a closer look.",
        "Original",
        "Read the player guide",
        "Selected HD pack details by",
        "Look at the father holding two infants on the right. Both gameplay captures show the same moment and camera angle in RM1040. The US PS2 textures are on the left, the first HD pack (v1.0.0) on the right. The other two views compare the original textures with v1.2.0 directly.",
        "Each painting went from 192 × 256 to 768 × 1024 pixels. Follow the edges of the tea set, ring and candlestick into the shadows. The frame and wallpaper still line up. Some details in the v1.2.0 textures are artists’ interpretations.",
        "Top left, the father cradles the twins. Top right, a white glove grips the silver candlestick, thumb in front. Below, fingers curl around the letter from behind. The damaged copy at bottom right uses the same restored candlestick and keeps the diagonal tear. All four are texture crops."
      ]
    },
    "ja": {
      "title": "モダンセーブと履歴",
      "saves": [
        "ストーリーで「オプション → モダンセーブ」をオンにして設定を保存します。初期設定はオフです。有効にすると入室時に自動保存されます。戦闘後に手動で保存した場合も、ロードすると入室した時点に戻ります。インクリボンは消費しません。",
        "操作中に F2 を押すか、一時停止して「ゲーム管理 → モダンセーブを読む」を選びます。部屋名、番号、メモで検索し、画像、プレイ時間、保存日時を見比べてください。同じセッションやバージョンで絞り込めます。ドアの通過からやり直すには、移動前の部屋をお気に入りに登録します。",
        "− と + でスロットを切り替え、F7 で保存、F8 でロードします。右 Alt と上段の 1～7 で直接保存、右 Ctrl と 0～9 で直接ロードできます。自動保存は 8、9、0 の順に埋まり、以降は最新の記録が 0 に、古い記録が履歴に移ります。保存数は 3、10（初期値）、30、100、無制限から選べます。手動保存とお気に入りは別枠です。",
        "一括削除の対象は、絞り込みに一致する過去の自動保存のうち、お気に入り以外です。メモだけでは削除を防げません。「書き出し」で作る .rqz にメモは含まれません。取り込んだ記録はお気に入りからロードします。バックアップ時はゲームを終了し、history/ と exports/ を含む saves/states/ 全体をコピーします。"
      ],
      "text": [
        "歴代当主の肖像画8点を修復",
        "肖像画室の実機映像",
        "8点の肖像画",
        "手元と破れ目",
        "境界線をドラッグするか、矢印キーで比較できます。上のリンクから画像を拡大できます。",
        "原作",
        "プレイヤーガイドを読む",
        "HDパックの一部に素材を提供",
        "右にいる父親が抱く二人の赤ん坊に注目してください。どちらも RM1040 のリプレイを同じ時点、同じカメラで撮影しました。左は北米版 PS2 のオリジナル、右は初版の HD パック v1.0.0 です。ほかの2組では原作と v1.2.0 のテクスチャを直接比較できます。",
        "絵の部分を1点ずつ 192 × 256 から 768 × 1024 ピクセルに拡大しました。茶器、指輪、燭台の輪郭が影の中でどう見えるか比べてみてください。額縁と壁紙の位置はそのままです。右の v1.2.0 のテクスチャには推測で描き足した部分があります。",
        "左上は二人の赤ん坊を支える父親の手。右上の白い手袋は銀の燭台を握り、親指が手前に見えます。左下の老人は手紙の裏から紙の端をつまんでいます。右下の破損した絵にも同じ修正版を使い、斜めの裂け目を残しました。いずれもテクスチャの一部です。"
      ]
    },
    "ko": {
      "title": "모던 저장과 저장 기록",
      "saves": [
        "스토리 모드에서 설정 → 모던 저장을 켜고 설정을 저장하세요. 처음 설치하면 꺼져 있습니다. 켜면 기본적으로 방에 들어갈 때 자동 저장됩니다. 전투가 끝난 뒤 수동으로 저장해도 불러오면 방에 들어온 시점으로 돌아갑니다. 잉크 리본은 소모하지 않습니다.",
        "캐릭터를 조작할 수 있을 때 F2를 누르거나 일시 정지 후 게임 관리 → 모던 저장 불러오기를 선택하세요. 방 이름, 번호나 메모로 검색하고 미리 보기, 플레이 시간과 저장 시각을 비교하세요. 같은 세션이나 버전으로 좁힐 수도 있습니다. 문을 다시 통과하려면 출발한 방의 기록을 즐겨찾기에 추가하세요.",
        "−와 +로 슬롯을 바꾸고 F7로 저장하거나 F8로 불러오세요. 오른쪽 Alt와 상단 숫자 키 1~7로 바로 저장하고 오른쪽 Ctrl과 0~9로 불러옵니다. 자동 저장은 8, 9, 0번을 차례로 채운 뒤 최신 기록을 0번에 두고 이전 기록은 보관합니다. 보관 개수는 3개, 10개(기본값), 30개, 100개 또는 무제한입니다. 수동 저장과 즐겨찾기는 별도입니다.",
        "정리할 때는 검색 조건에 맞는 이전 자동 저장 중 즐겨찾기가 아닌 기록만 삭제합니다. 메모만 쓰면 보호되지 않습니다. 내보낸 .rqz 파일에는 메모가 없습니다. 가져온 기록은 즐겨찾기에서 직접 불러오세요. 백업하려면 게임을 종료하고 history/와 exports/를 포함한 saves/states/ 폴더 전체를 복사하세요."
      ],
      "text": [
        "역대 가주 초상화 여덟 점 복원",
        "초상화실 게임 화면",
        "초상화 여덟 점",
        "손과 찢어진 캔버스",
        "경계선을 끌거나 방향키로 비교하세요. 위쪽 링크를 누르면 큰 그림을 볼 수 있습니다.",
        "원본",
        "플레이어 가이드 보기",
        "HD 팩 일부 세부 소재 제공",
        "오른쪽에서 아버지가 안고 있는 두 아기를 살펴보세요. 두 게임 화면 모두 RM1040 리플레이의 같은 시점, 같은 각도에서 촬영했습니다. 왼쪽은 북미 PS2 원본, 오른쪽은 첫 HD 팩 v1.0.0입니다. 나머지 두 항목에서는 원본과 v1.2.0 텍스처를 직접 비교합니다.",
        "각 그림의 해상도를 192 × 256에서 768 × 1024픽셀로 높였습니다. 그늘 속 찻잔과 반지, 촛대의 윤곽을 비교해 보세요. 액자와 벽지가 맞닿는 위치는 그대로입니다. 오른쪽 v1.2.0 텍스처에는 추정해 그린 세부 묘사가 있습니다.",
        "왼쪽 위는 두 아이를 받치는 아버지의 손입니다. 오른쪽 위는 흰 장갑을 낀 손으로 은촛대를 잡고 엄지는 앞에 두었습니다. 왼쪽 아래 노인은 편지 뒤에서 종이 끝을 잡고 있습니다. 오른쪽 아래도 같은 촛대 복원본을 썼고 사선으로 찢어진 자국은 남겼습니다. 네 장 모두 텍스처를 확대한 그림입니다."
      ]
    },
    "ar": {
      "title": "الحفظ الحديث وسجل الحفظ",
      "saves": [
        "في طور القصة، افتح «الإعدادات» ثم «الحفظ الحديث»، وفعّل الميزة واحفظ الإعدادات. تكون معطّلة عند التثبيت الأول. بعد تفعيلها تُحفظ حالتك تلقائيًا عند دخول الغرفة. حتى إذا حفظت يدويًا بعد القتال، تعود عند التحميل إلى لحظة الدخول. لا تُستهلك أشرطة الحبر.",
        "اضغط F2 أثناء التحكم بالشخصية، أو أوقف اللعب مؤقتًا واختر «تحميل حفظ حديث» من «إدارة الجلسة». ابحث باسم الغرفة أو رقمها أو بملاحظة. قارن الصور ومدة اللعب ووقت الحفظ المحلي، أو اعرض سجلات الجلسة أو الإصدار نفسه. لتكرار المرور من باب، أضف سجل الغرفة التي غادرتها إلى المفضلة.",
        "تنقّل بين الخانات بمفتاحَي − و+، واحفظ بمفتاح F7 وحمّل بمفتاح F8. استخدم Alt الأيمن مع الأرقام العلوية 1 إلى 7 للحفظ، وCtrl الأيمن مع 0 إلى 9 للتحميل. تمتلئ الخانات 8 ثم 9 ثم 0. بعدها توضع أحدث نسخة في 0 وتُنقل الأقدم إلى السجل. الحد الافتراضي 10 نسخ تلقائية، ويمكن اختيار 3 أو 30 أو 100 أو بلا حد. لا تُحتسب النسخ اليدوية والمفضلة.",
        "يمسح التنظيف فقط النسخ التلقائية المؤرشفة المطابقة للتصفية خارج المفضلة. الملاحظة وحدها لا تحمي النسخة. شارك ملف ‎.rqz‎ الذي صدّرته لتبقى ملاحظاتك خاصة. حمّل النسخة المستوردة يدويًا من المفضلة. للنسخ الاحتياطي، اخرج من اللعبة وانسخ مجلد ‎saves/states/‎ كاملًا بما فيه ‎history/‎ و‎exports/‎."
      ],
      "text": [
        "ترميم ثماني لوحات لرؤساء العائلة",
        "لقطات من القاعة",
        "اللوحات الثماني",
        "الأيدي والتمزّق",
        "اسحب الفاصل أو استخدم مفاتيح الأسهم للمقارنة. افتح الروابط أعلاه لتكبير الصور.",
        "الأصل",
        "قراءة دليل اللاعب",
        "مصادر بعض تفاصيل حزمة الدقة العالية",
        "انظر إلى الأب الذي يحمل رضيعين على اليمين. التُقطت الصورتان من إعادة اللعب في الغرفة RM1040 في اللحظة نفسها وبزاوية الكاميرا نفسها. على اليسار النسخة الأمريكية الأصلية لجهاز PS2 وعلى اليمين حزمة الدقة العالية الأولى v1.0.0. تقارن المجموعتان الأخريان الخامات الأصلية بخامات v1.2.0 مباشرة.",
        "ارتفعت دقة كل لوحة من ‎192 × 256‎ إلى ‎768 × 1024‎ بكسل. تتبّع حواف طقم الشاي والخاتم والشمعدان في الظل. بقي الإطار بمحاذاة ورق الجدران. أُعيد رسم بعض التفاصيل في خامات v1.2.0 على اليمين وفق تقدير الفنان.",
        "في أعلى اليسار يسند الأب الطفلين. وفي أعلى اليمين يقبض قفاز أبيض على الشمعدان الفضي والإبهام في المقدمة. في أسفل اليسار يمسك العجوز بحافة الرسالة من خلفها. استخدمت اللوحة التالفة أسفل اليمين الترميم نفسه للشمعدان مع إبقاء التمزّق المائل. الصور الأربع مقاطع من الخامات."
      ]
    },
    "cs": {
      "title": "Moderní ukládání a historie",
      "saves": [
        "V příběhu zapni v nabídce Nastavení → Moderní ukládání tuto funkci a nastavení ulož. Po instalaci je vypnutá. Po zapnutí se hra automaticky ukládá při vstupu do místnosti. I ruční uložení po souboji tě při načtení vrátí k okamžiku vstupu. Inkoustové pásky se nespotřebují.",
        "Při ovládání postavy stiskni F2 nebo v pauze vyber Správa hry → Načíst moderní pozici. Hledej podle názvu či čísla místnosti nebo poznámky. Porovnej náhledy, herní čas a místní čas uložení. Můžeš omezit výběr na stejnou relaci či verzi. Chceš-li znovu projít dveřmi, přidej do oblíbených místnost, ze které jsi vyšel.",
        "Pozici vyber pomocí − a +, ulož klávesou F7 a načti klávesou F8. Pravý Alt s čísly 1–7 v horní řadě ukládá přímo, pravý Ctrl s 0–9 načítá. Automatické pozice se plní v pořadí 8, 9, 0. Pak je nejnovější vždy v 0 a starší přecházejí do historie. Limit je 3, 10 (výchozí), 30, 100 nebo bez omezení. Ruční a oblíbené pozice se nepočítají.",
        "Vyčištění archivu smaže jen vyfiltrované automatické pozice v archivu mimo oblíbené. Samotná poznámka je neochrání. Sdílej exportovaný soubor .rqz bez soukromých poznámek. Importovanou pozici načti z oblíbených. Pro zálohu ukonči hru a zkopíruj celou složku saves/states/ včetně history/ a exports/."
      ],
      "text": [
        "Obnova osmi rodinných portrétů",
        "Záběr z galerie",
        "Osm portrétů",
        "Ruce a trhlina",
        "Přetáhněte předěl nebo použijte šipky. Odkazy nad obrázkem otevřou větší verzi.",
        "Původní",
        "Přejít na příručku hráče",
        "Část detailů v balíčku HD pochází od",
        "Vpravo si všimněte otce se dvěma dětmi v náručí. Oba záběry ze hry ukazují stejný okamžik v místnosti RM1040 ze stejného úhlu. Vlevo je americký originál pro PS2, vpravo první HD balíček v1.0.0. Další dvě dvojice porovnávají přímo původní textury s verzí v1.2.0.",
        "Rozlišení každého obrazu vzrostlo ze 192 × 256 na 768 × 1024 pixelů. Sledujte obrysy čajové soupravy, prstenu a svícnu ve stínu. Rám a tapeta na sebe stále navazují. Některé detaily na texturách v1.2.0 vpravo jsou domyšlené.",
        "Vlevo nahoře otec drží obě děti. Vpravo nahoře svírá bílá rukavice stříbrný svícen s palcem vpředu. Vlevo dole stařec zezadu přidržuje okraj dopisu. Na poškozeném obraze vpravo dole je stejný obnovený svícen i původní šikmá trhlina. Jde o výřezy textur."
      ]
    },
    "de": {
      "title": "Moderne Spielstände und Speicherverlauf",
      "saves": [
        "Öffne im Storymodus Optionen → Moderne Spielstände, aktiviere die Funktion und speichere die Einstellungen. Bei einer Neuinstallation ist sie aus. Nach dem Einschalten speicherst du automatisch beim Betreten eines Raums. Auch wenn du erst nach einem Kampf manuell speicherst, kehrst du beim Laden zum Eingang zurück. Du verbrauchst keine Farbbänder.",
        "Drücke F2, während du die Figur steuerst, oder wähle im Pausenmenü Sitzung → Modernen Spielstand laden. Suche nach Raumname, Nummer oder Notiz. Vergleiche Vorschaubilder, Spielzeit und lokale Speicherzeit oder filtere nach Sitzung und Version. Willst du erneut durch eine Tür gehen, markiere den Ausgangsraum als Favoriten.",
        "Wechsle mit − und + den Platz. F7 speichert, F8 lädt. Mit der rechten Alt-Taste und der oberen Zahlenreihe 1–7 speicherst du direkt, mit der rechten Strg-Taste und 0–9 lädst du. Automatische Spielstände belegen zuerst 8, 9 und 0. Danach liegt der neueste auf 0, ältere wandern ins Archiv. Zur Wahl stehen 3, 10 (Standard), 30, 100 oder unbegrenzt viele. Favoriten und manuelle Spielstände zählen extra.",
        "Beim Aufräumen werden nur gefilterte automatische Spielstände im Archiv gelöscht, die keine Favoriten sind. Eine Notiz allein schützt sie nicht. Gib die exportierte .rqz-Datei weiter, damit deine Notizen privat bleiben. Importe lädst du aus den Favoriten. Beende das Spiel für ein Backup und kopiere den gesamten Ordner saves/states/ samt history/ und exports/."
      ],
      "text": [
        "Acht Familienporträts restauriert",
        "Im Porträtsaal",
        "Acht Porträts",
        "Hände und Riss",
        "Ziehe die Trennlinie oder nutze die Pfeiltasten. Die Links oben öffnen die Bilder in voller Größe.",
        "Original",
        "Zum Spielhandbuch",
        "Einzelne Details im HD-Paket stammen von",
        "Rechts hält der Vater zwei Babys im Arm. Beide Spielaufnahmen zeigen denselben Moment in Raum RM1040 aus demselben Blickwinkel. Links siehst du das US-Original für PS2, rechts das erste HD-Paket v1.0.0. Die beiden weiteren Ansichten vergleichen die Originaltexturen direkt mit v1.2.0.",
        "Die Bildfläche jedes Gemäldes wuchs von 192 × 256 auf 768 × 1024 Pixel. Folge den Umrissen von Teeservice, Ring und Leuchter bis in den Schatten. Rahmen und Tapete schließen weiterhin bündig aneinander an. Einige Details der Texturen aus v1.2.0 rechts sind frei ergänzt.",
        "Oben links stützt der Vater die beiden Babys. Oben rechts umfasst die weiß behandschuhte Hand den silbernen Leuchter, den Daumen nach vorn. Unten links greift der Alte von hinten um den Briefrand. Die beschädigte Fassung rechts unten übernimmt den restaurierten Leuchter samt ursprünglichem Schrägriss. Alle vier Bilder sind Texturausschnitte."
      ]
    },
    "es": {
      "title": "Guardado moderno e historial de partidas",
      "saves": [
        "En el modo Historia, activa Opciones → Guardado moderno y guarda los ajustes. La función viene desactivada. Al activarla, la partida se guarda automáticamente al entrar en una sala. Aunque guardes a mano tras un combate, al cargar volverás al momento de entrar. No se gastan cintas de tinta.",
        "Pulsa F2 mientras controlas al personaje o pon el juego en pausa y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las miniaturas, el tiempo de juego y la hora local de guardado, o filtra por sesión y versión. Para volver a cruzar una puerta, añade a favoritas la partida de la sala de origen.",
        "Cambia de ranura con − y +. F7 guarda y F8 carga. Usa Alt derecho con los números superiores 1–7 para guardar directamente y Ctrl derecho con 0–9 para cargar. Los autoguardados llenan las ranuras 8, 9 y 0 por orden. Después, el más reciente va a la 0 y los anteriores pasan al historial. Puedes conservar 3, 10 (por defecto), 30, 100 o todos. Las partidas manuales y favoritas van aparte.",
        "La limpieza solo elimina los autoguardados archivados que coincidan con el filtro y no sean favoritos. Una nota por sí sola no los protege. Comparte el archivo .rqz exportado, que omite las notas privadas. Carga las partidas importadas desde Favoritas. Para hacer una copia, cierra el juego y copia toda la carpeta saves/states/, incluidas history/ y exports/."
      ],
      "text": [
        "Restauración de ocho retratos familiares",
        "Captura de la galería",
        "Ocho retratos",
        "Manos y desgarro",
        "Arrastra la línea o usa las flechas. Abre los enlaces de arriba para ver las imágenes ampliadas.",
        "Original",
        "Leer la guía de juego",
        "Algunos detalles del paquete HD proceden de",
        "Fíjate en los dos bebés que sostiene el padre a la derecha. Las capturas muestran el mismo instante de la partida en RM1040 desde el mismo ángulo. A la izquierda está el original estadounidense de PS2 y a la derecha el primer paquete HD, v1.0.0. Las otras dos vistas comparan directamente las texturas originales con las de v1.2.0.",
        "Cada lienzo pasa de 192 × 256 a 768 × 1024 píxeles. Sigue el contorno del juego de té, el anillo y el candelabro hasta la zona de sombra. El marco sigue encajando con el papel de la pared. Algunos detalles de las texturas v1.2.0 de la derecha son interpretaciones artísticas.",
        "Arriba a la izquierda, el padre sostiene a los dos bebés. A la derecha, el guante blanco rodea el candelabro de plata con el pulgar por delante. Abajo, el anciano sujeta el borde de la carta desde atrás. La versión dañada de la derecha conserva el corte diagonal sobre el candelabro restaurado. Son cuatro recortes de texturas."
      ]
    },
    "es-419": {
      "title": "Guardado moderno e historial de partidas",
      "saves": [
        "En el modo Historia, activa Opciones → Guardado moderno y guarda la configuración. La función viene desactivada. Al activarla, el juego guarda la partida al entrar en una sala. Aunque guardes manualmente después de un combate, al cargar volverás al momento de entrar. No se gastan cintas de tinta.",
        "Presiona F2 mientras controlas al personaje o pausa el juego y elige Sesión → Cargar guardado moderno. Busca por nombre de sala, número o nota. Compara las imágenes, el tiempo de juego y la hora local de guardado o filtra por sesión y versión. Para volver a cruzar una puerta, agrega a favoritas la partida de la sala de donde saliste.",
        "Cambia de espacio con − y +. F7 guarda y F8 carga. Usa Alt derecho con los números de la fila superior 1–7 para guardar y Ctrl derecho con 0–9 para cargar directamente. Los autoguardados llenan los espacios 8, 9 y 0 en orden. Después, el más reciente va al 0 y los anteriores pasan al historial. Puedes conservar 3, 10 (predeterminado), 30, 100 o todos. Las partidas manuales y favoritas se cuentan aparte.",
        "La limpieza solo borra los autoguardados archivados que coinciden con el filtro y no están en favoritos. Una nota por sí sola no los protege. Comparte el archivo .rqz exportado para mantener tus notas privadas. Carga las partidas importadas desde Favoritas. Para crear un respaldo, cierra el juego y copia la carpeta saves/states/ completa, incluidas history/ y exports/."
      ],
      "text": [
        "Restauración de ocho retratos familiares",
        "Captura de la galería",
        "Ocho retratos",
        "Manos y desgarro",
        "Mueve la línea con el mouse o las flechas. Abre los enlaces de arriba para ver las imágenes ampliadas.",
        "Original",
        "Leer la guía de juego",
        "Algunos detalles del paquete HD proceden de",
        "Observa a los dos bebés que sostiene el padre a la derecha. Las capturas muestran el mismo instante de la partida en RM1040 desde el mismo ángulo. A la izquierda está el original estadounidense de PS2 y a la derecha el primer paquete HD, v1.0.0. Las otras dos vistas comparan directamente las texturas originales con las de v1.2.0.",
        "Cada lienzo pasa de 192 × 256 a 768 × 1024 pixeles. Sigue el contorno del juego de té, el anillo y el candelabro hasta la zona de sombra. El marco sigue encajando con el papel de la pared. Algunos detalles de las texturas v1.2.0 de la derecha son interpretaciones artísticas.",
        "Arriba a la izquierda, el padre sostiene a los dos bebés. A la derecha, el guante blanco rodea el candelabro de plata con el pulgar por delante. Abajo, el anciano sujeta el borde de la carta desde atrás. La versión dañada de la derecha conserva el corte diagonal sobre el candelabro restaurado. Son cuatro recortes de texturas."
      ]
    },
    "fr": {
      "title": "Sauvegardes modernes et historique",
      "saves": [
        "En mode Histoire, ouvrez Options → Sauvegardes modernes, activez la fonction puis enregistrez les réglages. Elle est désactivée à l’installation. Une fois activée, le jeu sauvegarde automatiquement à l’entrée de chaque salle. Même une sauvegarde manuelle après un combat vous ramène à l’instant où vous êtes entré. Aucun ruban encreur n’est consommé.",
        "Appuyez sur F2 quand vous contrôlez le personnage, ou faites pause puis choisissez Session → Charger (moderne). Cherchez par nom ou numéro de salle, ou par note. Comparez les aperçus, la durée de jeu et l’heure locale, ou filtrez par session et par version. Pour repasser une porte, ajoutez la salle de départ aux favoris.",
        "Changez d’emplacement avec − et +. F7 sauvegarde, F8 charge. Utilisez Alt droit avec les chiffres 1 à 7 du haut du clavier pour sauvegarder directement, Ctrl droit avec 0 à 9 pour charger. Les sauvegardes automatiques remplissent les emplacements 8, 9 puis 0. Ensuite, la plus récente va en 0 et les anciennes rejoignent l’historique. Conservez-en 3, 10 par défaut, 30, 100 ou autant que vous voulez. Les sauvegardes manuelles et les favoris sont à part.",
        "Le nettoyage ne supprime que les sauvegardes automatiques archivées qui correspondent aux filtres et ne sont pas dans les favoris. Une note seule ne les protège pas. Partagez le fichier .rqz exporté pour garder vos notes privées. Chargez les imports depuis les favoris. Pour tout sauvegarder, quittez le jeu et copiez le dossier saves/states/ avec history/ et exports/."
      ],
      "text": [
        "Restauration de huit portraits de famille",
        "La galerie en jeu",
        "Huit portraits",
        "Mains et déchirure",
        "Faites glisser le curseur ou utilisez les flèches. Les liens ci-dessus ouvrent les images en grand.",
        "Original",
        "Lire le guide de jeu",
        "Certains détails du pack HD proviennent de",
        "À droite, observez les deux bébés dans les bras du père. Les deux captures en jeu montrent le même instant dans la salle RM1040, sous le même angle. À gauche, la version américaine sur PS2. À droite, le premier pack HD v1.0.0. Les deux autres vues comparent directement les textures d’origine à celles de la v1.2.0.",
        "Chaque toile passe de 192 × 256 à 768 × 1024 pixels. Suivez les contours du service à thé, de la bague et du chandelier jusque dans l’ombre. Le cadre reste aligné sur le papier peint. Certains détails des textures v1.2.0 à droite relèvent de l’interprétation.",
        "En haut à gauche, le père soutient les deux bébés. À droite, le gant blanc entoure le chandelier d’argent, pouce en avant. En bas à gauche, le vieil homme pince le bord de la lettre par derrière. La toile abîmée à droite reprend le chandelier restauré et conserve sa déchirure en diagonale. Les quatre images sont des extraits de textures."
      ]
    },
    "it": {
      "title": "Salvataggi moderni e cronologia",
      "saves": [
        "In modalità Storia, apri Opzioni → Salvataggi moderni, attiva la funzione e salva le impostazioni. Alla prima installazione è disattivata. Una volta attiva, il gioco salva automaticamente all’ingresso di ogni stanza. Anche se salvi a mano dopo uno scontro, al caricamento tornerai al momento dell’ingresso. Non consumi nastri d’inchiostro.",
        "Premi F2 quando controlli il personaggio oppure metti in pausa e scegli Sessione → Carica salvataggio moderno. Cerca per nome o numero della stanza o per nota. Confronta le anteprime, il tempo di gioco e l’ora locale o filtra per sessione e versione. Per riattraversare una porta, aggiungi ai preferiti il salvataggio della stanza di partenza.",
        "Cambia slot con − e +. F7 salva e F8 carica. Usa Alt destro con i numeri 1–7 della fila superiore per salvare direttamente, Ctrl destro con 0–9 per caricare. I salvataggi automatici riempiono gli slot 8, 9 e 0 in ordine. Poi il più recente va nello 0 e i precedenti passano alla cronologia. Puoi tenerne 3, 10 (predefinito), 30, 100 o quanti ne vuoi. I preferiti e i salvataggi manuali sono esclusi dal conteggio.",
        "La pulizia rimuove solo i salvataggi automatici archiviati che corrispondono ai filtri e non sono tra i preferiti. Una nota da sola non li protegge. Condividi il file .rqz esportato per tenere private le note. Carica i salvataggi importati dai preferiti. Per il backup, chiudi il gioco e copia tutta la cartella saves/states/, incluse history/ ed exports/."
      ],
      "text": [
        "Il restauro degli otto ritratti di famiglia",
        "Galleria in gioco",
        "Otto ritratti",
        "Mani e strappo",
        "Trascina la linea o usa le frecce. I link in alto aprono le immagini a piena risoluzione.",
        "Originale",
        "Leggi la guida di gioco",
        "Alcuni dettagli del pacchetto HD provengono da",
        "Guarda i due neonati in braccio al padre sulla destra. Entrambe le schermate mostrano lo stesso istante di gioco in RM1040 dalla stessa angolazione. A sinistra trovi la versione originale americana per PS2, a destra il primo pacchetto HD v1.0.0. Le altre due viste confrontano direttamente le texture originali con quelle della v1.2.0.",
        "Ogni tela passa da 192 × 256 a 768 × 1024 pixel. Segui nell’ombra i contorni del servizio da tè, dell’anello e del candeliere. Cornice e carta da parati restano allineate. Alcuni particolari delle texture v1.2.0 a destra sono interpretazioni artistiche.",
        "In alto a sinistra il padre sorregge entrambi i neonati. A destra il guanto bianco stringe il candeliere d’argento con il pollice davanti. In basso a sinistra il vecchio afferra da dietro il bordo della lettera. La tela danneggiata a destra riprende il candeliere restaurato e conserva lo strappo diagonale. Sono quattro ritagli delle texture."
      ]
    },
    "pl": {
      "title": "Nowoczesne zapisy i historia",
      "saves": [
        "W trybie fabularnym otwórz Opcje → Nowoczesne zapisy, włącz tę funkcję i zapisz ustawienia. Po instalacji jest wyłączona. Gdy ją włączysz, gra automatycznie zapisze stan przy wejściu do pomieszczenia. Nawet ręczny zapis po walce przywróci po wczytaniu moment wejścia. Nie zużywasz taśmy do maszyny.",
        "Podczas sterowania postacią naciśnij F2 albo wstrzymaj grę i wybierz Sesja → Wczytaj nowoczesny zapis. Szukaj po nazwie lub numerze pomieszczenia albo treści notatki. Porównaj miniatury, czas gry i lokalny czas zapisu lub filtruj według sesji i wersji. Aby przejść przez drzwi ponownie, dodaj do ulubionych zapis z poprzedniego pomieszczenia.",
        "Zmieniaj miejsce klawiszami − i +. F7 zapisuje, F8 wczytuje. Prawy Alt z cyframi 1–7 w górnym rzędzie zapisuje bezpośrednio, prawy Ctrl z 0–9 wczytuje. Autozapisy zajmują kolejno miejsca 8, 9 i 0. Potem najnowszy trafia do 0, a starsze do historii. Możesz zachować 3, 10 (domyślnie), 30, 100 lub dowolną liczbę autozapisów. Ręczne zapisy i ulubione liczą się osobno.",
        "Czyszczenie usuwa tylko archiwalne autozapisy pasujące do filtrów i nienależące do ulubionych. Sama notatka ich nie chroni. Udostępnij wyeksportowany plik .rqz bez prywatnych notatek. Zaimportowany zapis wczytasz z ulubionych. Aby utworzyć kopię, zamknij grę i skopiuj cały folder saves/states/ wraz z history/ i exports/."
      ],
      "text": [
        "Renowacja ośmiu portretów rodzinnych",
        "Galeria w grze",
        "Osiem portretów",
        "Dłonie i rozdarcie",
        "Przeciągnij suwak lub użyj strzałek. Odnośniki powyżej otwierają obrazy w pełnym rozmiarze.",
        "Oryginał",
        "Przeczytaj poradnik gracza",
        "Autorzy niektórych detali z pakietu HD",
        "Spójrz na ojca trzymającego dwoje niemowląt po prawej. Oba zrzuty z gry przedstawiają ten sam moment w sali RM1040 z tego samego ujęcia. Z lewej jest amerykański oryginał z PS2, z prawej pierwszy pakiet HD v1.0.0. Pozostałe widoki porównują bezpośrednio oryginalne tekstury z wersją v1.2.0.",
        "Rozdzielczość każdego płótna wzrosła ze 192 × 256 do 768 × 1024 pikseli. Przyjrzyj się krawędziom serwisu do herbaty, pierścienia i świecznika w cieniu. Rama i tapeta nadal do siebie pasują. Część szczegółów tekstur v1.2.0 po prawej to interpretacja artystyczna.",
        "U góry z lewej ojciec podtrzymuje oboje dzieci. Po prawej dłoń w białej rękawiczce obejmuje srebrny świecznik, kciuk jest z przodu. Na dole z lewej starzec chwyta brzeg listu od tyłu. Na uszkodzonej wersji po prawej widać ten sam odnowiony świecznik i zachowane ukośne rozdarcie. Wszystkie kadry to wycinki tekstur."
      ]
    },
    "pt-BR": {
      "title": "Salvamento moderno e histórico",
      "saves": [
        "No modo História, abra Opções → Salvamento moderno, ative o recurso e salve as configurações. Ele vem desativado. Depois de ativado, o jogo salva automaticamente ao entrar em cada sala. Mesmo se você salvar manualmente após um combate, ao carregar voltará ao momento da entrada. Não há consumo de fitas de tinta.",
        "Pressione F2 enquanto controla o personagem ou pause o jogo e escolha Sessão → Carregar salvamento moderno. Busque pelo nome ou número da sala ou por uma nota. Compare as miniaturas, o tempo de jogo e o horário local ou filtre por sessão e versão. Para atravessar uma porta de novo, adicione aos favoritos o salvamento da sala de origem.",
        "Alterne entre os espaços com − e +. F7 salva e F8 carrega. Use Alt direito com os números 1–7 da fileira superior para salvar diretamente e Ctrl direito com 0–9 para carregar. Os salvamentos automáticos ocupam os espaços 8, 9 e 0 nessa ordem. Depois, o mais recente vai para o 0 e os anteriores vão para o histórico. Guarde 3, 10 (padrão), 30, 100 ou quantos quiser. Favoritos e salvamentos manuais ficam fora da conta.",
        "A limpeza remove apenas os salvamentos automáticos arquivados que correspondem aos filtros e não estão nos favoritos. Uma nota sozinha não os protege. Compartilhe o arquivo .rqz exportado para manter suas notas privadas. Carregue os arquivos importados pelos favoritos. Para fazer backup, feche o jogo e copie toda a pasta saves/states/, incluindo history/ e exports/."
      ],
      "text": [
        "Restauração dos oito retratos de família",
        "Galeria no jogo",
        "Oito retratos",
        "Mãos e rasgo na tela",
        "Arraste a linha ou use as setas. Os links acima abrem as imagens em tamanho real.",
        "Original",
        "Ler o guia do jogador",
        "Alguns detalhes do pacote HD vêm de",
        "Observe o pai segurando dois bebês à direita. As capturas mostram o mesmo instante do jogo na sala RM1040, com a câmera no mesmo ângulo. À esquerda está a versão original americana de PS2 e à direita o primeiro pacote HD, v1.0.0. As outras duas opções comparam diretamente as texturas originais com as da v1.2.0.",
        "Cada pintura passou de 192 × 256 para 768 × 1024 pixels. Acompanhe os contornos do jogo de chá, do anel e do castiçal na sombra. A moldura continua alinhada ao papel de parede. Alguns detalhes das texturas v1.2.0 à direita são interpretações artísticas.",
        "No alto à esquerda, o pai ampara os dois bebês. À direita, a mão de luva branca segura o castiçal de prata com o polegar na frente. Embaixo à esquerda, o idoso pega por trás a borda da carta. A versão danificada à direita usa o mesmo castiçal restaurado e mantém o rasgo diagonal. São quatro recortes de texturas."
      ]
    },
    "pt-PT": {
      "title": "Gravações modernas e histórico",
      "saves": [
        "No modo História, ativa as gravações modernas nas Opções e guarda as definições. Esta função vem desativada. Depois de a ativares, o jogo guarda o progresso à entrada de cada sala. Mesmo que graves manualmente depois de um combate, ao carregar voltas ao momento da entrada. Não gastas fitas de tinta.",
        "Prime F2 enquanto controlas a personagem ou faz uma pausa e escolhe a opção de carregar uma gravação moderna em Sessão. Pesquisa pelo nome ou número da sala ou por uma nota. Compara as miniaturas, o tempo de jogo e a hora local ou filtra por sessão e versão. Para voltares a passar por uma porta, adiciona às favoritas a gravação da sala de onde saíste.",
        "Muda de espaço com − e +. F7 grava e F8 carrega. Usa Alt direito com os números 1–7 da fila superior para gravar diretamente e Ctrl direito com 0–9 para carregar. As gravações automáticas ocupam os espaços 8, 9 e 0 por esta ordem. Depois, a mais recente fica no 0 e as anteriores passam para o histórico. Podes guardar 3, 10 (predefinição), 30, 100 ou todas. As gravações manuais e favoritas ficam de fora da contagem.",
        "A limpeza só elimina as gravações automáticas arquivadas que correspondem aos filtros e não estão nas favoritas. Uma nota por si só não as protege. Partilha o ficheiro .rqz exportado para manteres as notas privadas. Carrega as gravações importadas a partir das favoritas. Para fazeres uma cópia de segurança, fecha o jogo e copia toda a pasta saves/states/, incluindo history/ e exports/."
      ],
      "text": [
        "Restauro dos oito retratos de família",
        "Galeria no jogo",
        "Oito retratos",
        "Mãos e rasgo na tela",
        "Arrasta a linha ou usa as setas. As ligações acima abrem as imagens em tamanho real.",
        "Original",
        "Ler o guia do jogador",
        "Alguns detalhes do pacote HD vêm de",
        "Observa o pai a segurar dois bebés à direita. As capturas mostram o mesmo instante do jogo na sala RM1040, com a câmara no mesmo ângulo. À esquerda está a versão original americana de PS2 e à direita o primeiro pacote HD, v1.0.0. As outras duas opções comparam diretamente as texturas originais com as da v1.2.0.",
        "Cada pintura passou de 192 × 256 para 768 × 1024 píxeis. Segue os contornos do jogo de chá, do anel e do castiçal na sombra. A moldura continua alinhada com o papel de parede. Alguns detalhes das texturas v1.2.0 à direita são interpretações artísticas.",
        "Em cima à esquerda, o pai ampara os dois bebés. À direita, a mão de luva branca segura o castiçal de prata com o polegar na frente. Em baixo à esquerda, o idoso segura a margem da carta por trás. A versão danificada à direita usa o mesmo castiçal restaurado e mantém o rasgo diagonal. São quatro recortes de texturas."
      ]
    },
    "ru": {
      "title": "Современные сохранения и история",
      "saves": [
        "В сюжетном режиме откройте «Настройки → Современные сохранения», включите функцию и сохраните настройки. При первой установке она выключена. После включения игра автоматически сохраняется при входе в комнату. Даже если сохраниться вручную после боя, загрузка вернёт вас к моменту входа. Ленты не расходуются.",
        "Когда вы управляете персонажем, нажмите F2 или на паузе выберите «Сеанс → Загрузить новое сохранение». Ищите по названию или номеру комнаты либо по заметке. Сравните снимки, игровое время и местное время записи. Можно отобрать записи одного сеанса или версии. Чтобы снова пройти через дверь, добавьте в избранное запись из комнаты, откуда вы вышли.",
        "Меняйте слот клавишами − и +. F7 сохраняет, F8 загружает. Правый Alt с цифрами 1–7 верхнего ряда сохраняет в указанный слот, правый Ctrl с 0–9 загружает его. Сначала заполняются слоты 8, 9 и 0. Затем новая запись попадает в 0, а более старые уходят в историю. Можно хранить 3, 10 (по умолчанию), 30, 100 автосохранений или снять ограничение. Ручные записи и избранное учитываются отдельно.",
        "Очистка удаляет из архива только подходящие под фильтры автосохранения вне избранного. Заметка сама по себе не защищает от удаления. Делитесь экспортированным файлом .rqz без личных заметок. Импортированные записи загружайте из избранного. Для резервной копии закройте игру и скопируйте всю папку saves/states/ вместе с history/ и exports/."
      ],
      "text": [
        "Реставрация восьми семейных портретов",
        "Галерея в игре",
        "Восемь портретов",
        "Руки и разрыв холста",
        "Перетащите разделитель или нажимайте стрелки. Ссылки сверху открывают изображения в полном размере.",
        "Оригинал",
        "Открыть руководство игрока",
        "Отдельные детали HD-пакета заимствованы у",
        "Посмотрите на отца с двумя младенцами справа. Оба игровых кадра сняты в один и тот же момент с одной точки в зале RM1040. Слева — оригинал американской версии для PS2, справа — первый HD-пакет v1.0.0. Две другие пары позволяют напрямую сравнить исходные текстуры с версией v1.2.0.",
        "Разрешение каждого полотна выросло со 192 × 256 до 768 × 1024 пикселей. Проследите, как уходят в тень контуры чайного сервиза, кольца и подсвечника. Стык рамы и обоев остался на месте. Некоторые детали текстур v1.2.0 справа дорисованы по предположению художника.",
        "Слева вверху отец поддерживает двух младенцев. Справа рука в белой перчатке обхватывает серебряный подсвечник, большой палец виден спереди. Внизу слева старик держит письмо за край с обратной стороны. На повреждённой копии справа видны тот же подсвечник и исходный косой разрыв. Все четыре изображения — фрагменты текстур."
      ]
    },
    "tr": {
      "title": "Modern kayıtlar ve kayıt geçmişi",
      "saves": [
        "Hikâye modunda Ayarlar → Modern kayıtlar bölümünü aç, özelliği etkinleştir ve ayarları kaydet. İlk kurulumda kapalıdır. Bu özellik açıkken oyun odaya girdiğin anda otomatik olarak kaydedilir. Çatışmadan sonra elle kaydetsen bile yüklediğinde odaya girdiğin ana dönersin. Mürekkep şeridi harcamazsın.",
        "Karakteri kontrol ederken F2’ye bas veya oyunu duraklatıp Oturum → Modern kaydı yükle seçeneğini kullan. Oda adı, numarası veya notla ara. Önizlemeleri, oyun süresini ve yerel kayıt saatini karşılaştır ya da oturuma ve sürüme göre filtrele. Bir kapıdan tekrar geçmek için çıktığın odanın kaydını favorilere ekle.",
        "− ve + ile yuva değiştir. F7 kaydeder, F8 yükler. Doğrudan kaydetmek için sağ Alt ile üst sıradaki 1–7 tuşlarını, yüklemek için sağ Ctrl ile 0–9 tuşlarını kullan. Otomatik kayıtlar sırayla 8, 9 ve 0’ı doldurur. Sonra en yeni kayıt 0’a, eskiler geçmişe gider. 3, 10 (varsayılan), 30, 100 veya sınırsız otomatik kayıt tutabilirsin. Elle kaydettiklerin ve favorilerin ayrı sayılır.",
        "Temizlik yalnızca filtreye uyan, favorilere eklenmemiş eski otomatik kayıtları arşivden siler. Tek başına not eklemek kaydı korumaz. Notlarını gizli tutmak için dışa aktardığın .rqz dosyasını paylaş. İçe aktardığın kayıtları favorilerden yükle. Yedeklemek için oyundan çık ve history/ ile exports/ dâhil tüm saves/states/ klasörünü kopyala."
      ],
      "text": [
        "Sekiz aile portresinin onarımı",
        "Oyunda galeri",
        "Sekiz portre",
        "Eller ve yırtık tuval",
        "Ayırıcıyı sürükleyin veya ok tuşlarını kullanın. Üstteki bağlantılar görselleri tam boyutta açar.",
        "Özgün",
        "Oyuncu rehberini aç",
        "HD paketindeki bazı ayrıntıların kaynakları",
        "Sağda iki bebeği kucağında tutan babaya bakın. Her iki oyun görüntüsü de RM1040 salonunda aynı anda ve aynı kamera açısından alındı. Solda PS2’nin ABD sürümü, sağda ilk HD paketi v1.0.0 var. Diğer iki görünümde özgün dokular ile v1.2.0 dokuları doğrudan karşılaştırılıyor.",
        "Her tuvalin çözünürlüğü 192 × 256 pikselden 768 × 1024 piksele çıktı. Çay takımının, yüzüğün ve şamdanın gölgede kalan hatlarını inceleyin. Çerçeveyle duvar kâğıdının birleştiği yer aynı kaldı. Sağdaki v1.2.0 dokularında bazı ayrıntılar yorum katılarak çizildi.",
        "Sol üstte baba iki bebeği tutuyor. Sağ üstte beyaz eldivenli el, başparmak önde kalacak şekilde gümüş şamdanı kavrıyor. Sol altta yaşlı adam mektubun kenarını arkadan tutuyor. Sağ alttaki hasarlı tabloda aynı onarılmış şamdan kullanıldı ve çapraz yırtık korundu. Dört görsel de doku kesitidir."
      ]
    },
    "uk": {
      "title": "Сучасні збереження та історія",
      "saves": [
        "У сюжетному режимі відкрийте «Налаштування → Сучасні збереження», увімкніть функцію й збережіть налаштування. Після встановлення вона вимкнена. Коли ви її ввімкнете, гра автоматично зберігатиметься при вході до кімнати. Навіть якщо зберегти гру вручну після бою, завантаження поверне вас до моменту входу. Стрічки не витрачаються.",
        "Коли керуєте персонажем, натисніть F2 або на паузі виберіть «Сеанс → Завантажити сучасне збереження». Шукайте за назвою чи номером кімнати або нотаткою. Порівняйте знімки, тривалість гри й місцевий час запису або відфільтруйте записи за сеансом чи версією. Щоб знову пройти крізь двері, додайте до обраного запис із кімнати, з якої вийшли.",
        "Змінюйте слот клавішами − і +. F7 зберігає, F8 завантажує. Правий Alt із цифрами 1–7 верхнього ряду зберігає у вибраний слот, правий Ctrl із 0–9 завантажує з нього. Спершу заповнюються слоти 8, 9 і 0. Потім найновіший запис потрапляє до 0, а старіші переходять до історії. Можна зберігати 3, 10 (типово), 30, 100 автозбережень або зняти обмеження. Ручні записи й обране рахуються окремо.",
        "Очищення вилучає з архіву лише ті автозбереження, що відповідають фільтрам і не належать до обраного. Сама нотатка не захищає запис. Діліться експортованим файлом .rqz без приватних нотаток. Імпортовані записи завантажуйте з обраного. Для резервної копії закрийте гру та скопіюйте всю папку saves/states/ разом із history/ та exports/."
      ],
      "text": [
        "Відновлення восьми родинних портретів",
        "Галерея у грі",
        "Вісім портретів",
        "Руки та розрив полотна",
        "Перетягуйте роздільник або натискайте стрілки. Посилання вгорі відкривають повнорозмірні зображення.",
        "Оригінал",
        "Відкрити посібник гравця",
        "Джерела окремих деталей HD-пакета",
        "Праворуч погляньте на батька з двома немовлятами. Обидва кадри з гри показують ту саму мить у залі RM1040 з однакового ракурсу. Ліворуч оригінал американського видання для PS2, праворуч перший HD-пакет v1.0.0. Інші дві пари дають змогу безпосередньо порівняти вихідні текстури з версією v1.2.0.",
        "Роздільність кожного полотна зросла зі 192 × 256 до 768 × 1024 пікселів. Простежте, як у тіні змінюються обриси чайного сервізу, каблучки та свічника. Рама й шпалери стикуються як раніше. Деякі деталі текстур v1.2.0 праворуч домальовано на розсуд художника.",
        "Угорі ліворуч батько підтримує двох немовлят. Праворуч рука в білій рукавичці охоплює срібний свічник, великий палець видно спереду. Унизу ліворуч старий тримає листа за край зі звороту. У пошкодженій версії праворуч використано той самий відновлений свічник і збережено косий розрив. Усі чотири зображення є фрагментами текстур."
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
  const positions = [50, 50, 50];
  return function renderSpotlight(language) {
    const locale = Object.prototype.hasOwnProperty.call(content, language) ? language : 'en';
    const {text, title, saves} = content[locale];
    const [heading, scene, canvas, hands, drag, original, linkText, credits] = text;
    const host = section('portraits', '02A / HD · RM1040', heading);
    const controls = make('div', '', 'switch');
    controls.setAttribute('role', 'group');
    controls.setAttribute('aria-label', heading);
    const plate = make('figure', '', 'rx-plate');
    plate.id = 'rx-portrait-plate';
    const names = [scene, canvas, hands];
    const buttons = names.map((label, i) => {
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
      const [before, after, width, height, version, source] = gallery[index];
      const hd = 'HD · ' + version;
      const sd = original + ' · PS2';
      const area = ltr(make('div', '', 'compare'));
      area.style.aspectRatio = width + '/' + height;
      const photo = (url, tag, style) => {
        const image = make('img', '', style);
        image.width = width;
        image.height = height;
        image.alt = names[index] + ' · ' + tag;
        image.loading = 'lazy';
        image.decoding = 'async';
        image.src = url;
        return image;
      };
      const slider = make('input');
      slider.type = 'range';
      slider.min = '0';
      slider.max = '100';
      slider.setAttribute('aria-label', names[index] + ' · ' + drag);
      slider.setAttribute('aria-describedby', 'rx-portrait-copy');
      const set = value => {
        positions[index] = value;
        slider.value = String(value);
        slider.setAttribute('aria-valuetext', 'PS2 ' + value + '% · HD ' + (100 - value) + '%');
        area.style.setProperty('--at', value + '%');
      };
      slider.oninput = () => set(slider.valueAsNumber);
      set(positions[index]);
      area.append(photo(after, hd), photo(before, sd, 'before'), make('span', '', 'seam'), slider);
      const links = ltr(make('div', '', 'rx-sources'));
      for (const [url, name] of [[before, sd], [after, hd]]) {
        const a = make('a', name + ' ↗');
        a.href = url;
        a.target = '_blank';
        a.rel = 'noopener noreferrer';
        links.append(a);
      }
      const frame = make('div', '', 'rx-frame');
      frame.append(links, area);
      const caption = make('figcaption');
      const blurb = make('p', text[8 + index]);
      blurb.id = 'rx-portrait-copy';
      blurb.setAttribute('aria-live', 'polite');
      caption.append(ltr(make('small', '0' + (index + 1) + ' / 03')), make('h3', names[index]),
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