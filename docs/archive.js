"use strict";
const pairs = [1,2,3].map(n=>({sd:'cg'+n+'-ps2.webp',hd:'cg'+n+'-hd.webp'}));
const stills = [
  {type:'game',src:'claire-courtyard.webp'}, {type:'cg',src:pairs[0].hd}, {type:'game',src:'rockfort-alley.webp'},
  {type:'cg',src:'helicopter.webp'}, {type:'game',src:'live3.webp'}, {type:'game',src:'live2.webp'},
  {type:'game',src:'stairway-aim.webp'}, {type:'cg',src:pairs[1].hd}, {type:'game',src:'live4.webp'},
  {type:'cg',src:pairs[2].hd}, {type:'game',src:'live5.webp'}, {type:'game',src:'office.webp'},
  {type:'game',src:'mirror.webp'}, {type:'cg',src:'cg4-hd.webp'}, {type:'cg',src:'snowcat.webp'},
  {type:'cg',src:'staircase.webp'}, {type:'game',src:'fire.webp'}, {type:'cg',src:'claire-stairs.webp'}
];
const archiveUI = {
  "en": {
    "media": "Gallery",
    "downloads": "Downloads",
    "tools": "Player tools",
    "alt": "Gitee mirror",
    "release": "Release notes",
    "watch": "Watch the introduction",
    "count": "GitHub · installer downloads",
    "split": "Save both parts and both verification files from Gitee in one folder. Run Verify-SHA256.cmd. After SHA-256 OK, extract .001 with 7-Zip.",
    "notes": "Fixed error 78 when viewing the training facility monitor, using the airport bridge’s hydraulic panel or returning to the area with two dogs. Shots now register more reliably as zombies rise, aiming drops dead targets, F2 opens a visual save history and the HD pack restores eight family portraits.",
    "search": "Search help",
    "empty": "No matches",
    "credits": "About & credits",
    "compare": "Compare",
    "photos": "Screenshots",
    "all": "All",
    "game": "Gameplay",
    "cg": "Cinematics",
    "original": "Original",
    "keyboard": "Keyboard & mouse",
    "close": "Close",
    "prev": "Previous",
    "next": "Next",
    "menu": "Menu",
    "keys": "Search controls",
    "video": "Video",
    "privacy": [
      "Allow Umami to count visits and clicks",
      "Umami processes IP and browser information to estimate unique visitors. This site reports language, referring site, version and actions. Files and search terms remain on your device. Turn this off at any time.",
      "Umami privacy policy"
    ],
    "faq": [
      [
        "The game won’t start",
        "Check the installer, install Visual C++ v14 x64 and use a writable folder. Recommended Windows 10/11 x64, Direct3D 11 feature level 11_0 and Visual C++ v14 x64. Allow 20 GB plus temporary space for conversion."
      ],
      [
        "My disc image isn’t recognised",
        "Only a US PS2 ISO (SLUS-20184) is required. Do not select a ZIP or an image from another region."
      ],
      [
        "Missing translations or widescreen",
        "Keep the original ZIP names. Import text v1.0.53 for translations, or both ui and textures for widescreen, in the launcher."
      ]
    ],
    "movement": "The over-the-shoulder camera pulls in near walls and can switch shoulders when aiming in tight spaces. Choose a controller and invert each mouse or stick axis independently."
  },
  "zh-CN": {
    "media": "画面展示",
    "downloads": "下载中心",
    "tools": "玩家工具",
    "alt": "国内下载 · Gitee",
    "release": "版本说明",
    "watch": "观看项目介绍",
    "count": "GitHub 安装器下载次数",
    "split": "把 Gitee 的两个分卷和两份校验文件放在同一目录。运行 Verify-SHA256.cmd，确认显示 SHA-256 OK 后，用 7-Zip 打开 .001 解压。",
    "notes": "修正查看训练所监控、操作机场铁桥油压面板及折返双犬区域时可能出现的错误 78，改善丧尸起身时的命中判定和击杀后的目标切换。现代存档增加截图和 F2 历史列表，高清包精修了八幅家主肖像。",
    "search": "搜索常见问题",
    "empty": "没有匹配的内容",
    "credits": "关于与致谢",
    "compare": "画面对比",
    "photos": "截图",
    "all": "全部",
    "game": "实机画面",
    "cg": "CG 影片",
    "original": "原版",
    "keyboard": "键盘鼠标",
    "close": "关闭",
    "prev": "上一张",
    "next": "下一张",
    "menu": "菜单",
    "keys": "搜索操作",
    "video": "视频",
    "privacy": [
      "允许 Umami 统计访问和点击",
      "Umami 处理 IP 地址和浏览器信息以估算独立访客。本站发送语言、来源网站、版本和操作名称。文件和搜索内容留在本机，可随时关闭统计。",
      "Umami 隐私政策"
    ],
    "faq": [
      [
        "游戏无法启动怎么办？",
        "先校验安装器，安装 Visual C++ v14 x64，并选择可写入的安装目录。 建议 Windows 10/11 x64、Direct3D 11 功能级别 11_0、Visual C++ v14 x64。预留 20 GB 及临时转换空间。"
      ],
      [
        "安装器不识别镜像怎么办？",
        "安装只需美版 PS2 ISO（SLUS-20184）。请勿选择压缩包或其他地区版本。"
      ],
      [
        "为什么没有中文字幕或宽屏？",
        "保留 ZIP 原名，在启动器中补装 text v1.0.53 获取译文和字幕。16:9 需要同时导入 ui 和 textures。"
      ]
    ],
    "movement": "越肩镜头在墙角会收拢，窄道举枪时可自动换肩。可指定手柄，分别反转鼠标和摇杆的横纵轴。"
  },
  "zh-TW": {
    "media": "遊戲畫面",
    "downloads": "下載中心",
    "tools": "玩家工具",
    "alt": "Gitee 分卷下載",
    "release": "版本說明",
    "watch": "觀看專案介紹",
    "count": "GitHub 安裝程式下載次數",
    "split": "將 Gitee 的兩個分割檔和兩個驗證檔放在同一個資料夾。執行 Verify-SHA256.cmd，確認顯示 SHA-256 OK 後，用 7-Zip 開啟 .001 解壓縮。",
    "notes": "修正查看訓練所監視器、操作機場鐵橋油壓面板及折返雙犬區域時可能發生的錯誤 78，改善殭屍起身時的命中判定與擊殺後的目標切換。現代存檔新增截圖與 F2 歷史清單，高清包精修了八幅家主肖像。",
    "search": "搜尋常見問題",
    "empty": "找不到相符的內容",
    "credits": "關於與致謝",
    "compare": "畫面比較",
    "photos": "截圖",
    "all": "全部",
    "game": "遊戲實況",
    "cg": "CG 影片",
    "original": "原版",
    "keyboard": "鍵盤與滑鼠",
    "close": "關閉",
    "prev": "上一張",
    "next": "下一張",
    "menu": "選單",
    "keys": "搜尋操作",
    "video": "影片",
    "privacy": [
      "允許 Umami 統計瀏覽與點擊",
      "Umami 會處理 IP 位址與瀏覽器資訊來估算訪客數。本站傳送語言、來源網站、版本與操作名稱。檔案和搜尋內容留在本機，隨時可關閉統計。",
      "Umami 隱私權政策"
    ],
    "faq": [
      [
        "遊戲無法啟動怎麼辦？",
        "先驗證安裝程式，安裝 Visual C++ v14 x64，並選擇可寫入的安裝資料夾。 建議使用 Windows 10 或 11 x64、支援 Direct3D 11 功能等級 11_0 的顯示卡及 Visual C++ v14 x64。請預留 20 GB，另需轉換用的暫存空間。"
      ],
      [
        "安裝程式無法辨識映像檔？",
        "只需美版 PS2 ISO（SLUS-20184）。請勿選擇壓縮檔或其他地區的版本。"
      ],
      [
        "為何沒有中文字幕或寬螢幕？",
        "請保留 ZIP 原名。用啟動器補裝 text v1.0.53 取得譯文和字幕，16:9 需同時匯入 ui 與 textures。"
      ]
    ],
    "movement": "越肩鏡頭在牆角會拉近，在狹窄通道瞄準時可自動換肩。可指定控制器，並分別反轉滑鼠與搖桿的水平及垂直軸。"
  },
  "ja": {
    "media": "ギャラリー",
    "downloads": "ダウンロード",
    "tools": "プレイヤーツール",
    "alt": "Gitee 分割版",
    "release": "リリースノート",
    "watch": "紹介動画を見る",
    "count": "GitHub でのインストーラーのダウンロード数",
    "split": "Gitee の分割ファイル 2 点と検証用ファイル 2 点を同じフォルダーに保存します。Verify-SHA256.cmd で SHA-256 OK と表示されたら、7-Zip で .001 を開いて展開します。",
    "notes": "訓練所のモニター、空港の鉄橋の油圧パネル、犬が2匹いるエリアへの再入場で発生することがあったエラー78を修正。起き上がるゾンビへの命中判定と倒した敵からの照準切り替えを改善し、F2で開く画像付きセーブ履歴と、歴代当主の肖像画8点を修復したHDパックを追加しました。",
    "search": "よくある質問を検索",
    "empty": "該当する項目はありません",
    "credits": "プロジェクトと謝辞",
    "compare": "比較",
    "photos": "スクリーンショット",
    "all": "すべて",
    "game": "プレイ画面",
    "cg": "ムービー",
    "original": "オリジナル",
    "keyboard": "キーボードとマウス",
    "close": "閉じる",
    "prev": "前へ",
    "next": "次へ",
    "menu": "メニュー",
    "keys": "操作を検索",
    "video": "動画",
    "privacy": [
      "Umami によるアクセスとクリックの集計を許可",
      "Umami は IP アドレスとブラウザー情報から訪問者数を推定します。言語、参照元サイト、バージョン、操作名を送信します。ファイルと検索語は端末内に留まります。集計はいつでもオフにできます。",
      "Umami のプライバシーポリシー"
    ],
    "faq": [
      [
        "ゲームが起動しない",
        "インストーラーを検証し、Visual C++ v14 x64 を導入して、書き込み可能なフォルダーにインストールしてください。 推奨環境は Windows 10/11 x64、Direct3D 11 機能レベル 11_0、Visual C++ v14 x64。空き容量 20 GB と変換用の一時領域が必要です。"
      ],
      [
        "ディスクイメージを認識しない",
        "必須なのは北米 PS2 版の ISO（SLUS-20184）のみです。ZIP や他地域版は選べません。"
      ],
      [
        "日本語字幕やワイド画面が表示されない",
        "ZIP の元の名前を保ち、ランチャーで翻訳には text v1.0.53、ワイド画面には ui と textures の両方を追加してください。"
      ]
    ],
    "movement": "肩越しカメラは壁際で近づき、狭い場所で構えると自動で左右を切り替えます。コントローラーを指定でき、マウスとスティックの各軸を個別に反転できます。"
  },
  "ko": {
    "media": "갤러리",
    "downloads": "다운로드",
    "tools": "플레이어 도구",
    "alt": "Gitee 분할 파일",
    "release": "릴리스 노트",
    "watch": "소개 영상 보기",
    "count": "GitHub 설치 파일 다운로드 수",
    "split": "Gitee 분할 파일 두 개와 검증 파일 두 개를 한 폴더에 저장하세요. Verify-SHA256.cmd를 실행해 SHA-256 OK를 확인한 후 7-Zip으로 .001의 압축을 푸세요.",
    "notes": "훈련소 모니터를 보거나 공항 철교의 유압 패널을 조작할 때, 개 두 마리가 있는 구역으로 돌아갈 때 발생하던 오류 78을 수정했습니다. 일어나는 좀비의 피격 판정과 사망한 적에서 다른 표적으로 전환하는 동작을 개선하고 F2로 여는 스크린샷 포함 저장 기록과 역대 가주 초상화 8점을 복원한 HD 팩을 추가했습니다.",
    "search": "도움말 검색",
    "empty": "검색 결과가 없습니다",
    "credits": "프로젝트 소개 및 감사의 말",
    "compare": "비교",
    "photos": "스크린샷",
    "all": "전체",
    "game": "게임 화면",
    "cg": "시네마틱",
    "original": "원본",
    "keyboard": "키보드 및 마우스",
    "close": "닫기",
    "prev": "이전",
    "next": "다음",
    "menu": "메뉴",
    "keys": "조작 검색",
    "video": "영상",
    "privacy": [
      "Umami 방문 및 클릭 통계 허용",
      "Umami는 IP 주소와 브라우저 정보로 방문자 수를 추정합니다. 언어, 유입 사이트, 버전과 동작 이름을 전송합니다. 파일과 검색어는 기기에만 남습니다. 언제든 끌 수 있습니다.",
      "Umami 개인정보 처리방침"
    ],
    "faq": [
      [
        "게임이 실행되지 않아요",
        "설치 파일을 확인하고 Visual C++ v14 x64를 설치한 뒤 쓰기 가능한 폴더를 선택하세요. Windows 10 또는 11 x64, Direct3D 11 기능 수준 11_0을 지원하는 그래픽 카드, Visual C++ v14 x64를 권장합니다. 20 GB의 여유 공간 외에 변환용 임시 공간이 필요합니다."
      ],
      [
        "디스크 이미지를 인식하지 못해요",
        "북미 PS2 ISO(SLUS-20184)만 필요합니다. ZIP이나 다른 지역 버전은 선택하지 마세요."
      ],
      [
        "자막이나 와이드 화면이 보이지 않아요",
        "ZIP 이름은 그대로 두세요. 런처에서 번역용 text v1.0.53를 추가하고 와이드 화면은 ui와 textures를 모두 추가하세요."
      ]
    ],
    "movement": "어깨 너머 카메라는 벽 가까이에서 당겨지고 좁은 곳에서 조준할 때 자동으로 어깨를 바꿉니다. 컨트롤러를 지정하고 마우스와 스틱의 각 축을 개별적으로 반전할 수 있습니다."
  },
  "ar": {
    "media": "المعرض",
    "downloads": "التنزيلات",
    "tools": "أدوات اللاعب",
    "alt": "التنزيل من Gitee",
    "release": "ملاحظات الإصدار",
    "watch": "شاهد الفيديو التعريفي",
    "count": "مرات تنزيل برنامج التثبيت من GitHub",
    "split": "احفظ الجزأين وملفّي التحقق من Gitee في مجلد واحد. شغّل Verify-SHA256.cmd وعند ظهور SHA-256 OK فك ضغط ‎.001 باستخدام 7-Zip.",
    "notes": "أصلحنا الخطأ 78 الذي قد يظهر عند استخدام شاشة مركز التدريب أو لوحة التحكم الهيدروليكية على جسر المطار أو العودة إلى منطقة الكلبين. تحسّن احتساب الإصابات أثناء نهوض الزومبي وانتقال التصويب عن الأعداء القتلى، وأصبح F2 يفتح سجل الحفظ المصوّر، ورُمّمت ثماني لوحات لرؤساء العائلة في حزمة HD.",
    "search": "البحث في المساعدة",
    "empty": "لا توجد نتائج",
    "credits": "عن المشروع وشكر وتقدير",
    "compare": "مقارنة",
    "photos": "لقطات الشاشة",
    "all": "الكل",
    "game": "أثناء اللعب",
    "cg": "المشاهد السينمائية",
    "original": "الأصل",
    "keyboard": "لوحة المفاتيح والفأرة",
    "close": "إغلاق",
    "prev": "السابق",
    "next": "التالي",
    "menu": "القائمة",
    "keys": "البحث في عناصر التحكم",
    "video": "فيديو",
    "privacy": [
      "السماح لـ Umami بإحصاء الزيارات والنقرات",
      "يستخدم Umami عنوان IP ومعلومات المتصفح لتقدير عدد الزوار. نرسل اللغة والموقع المُحيل والإصدار واسم الإجراء. تبقى الملفات وعبارات البحث على جهازك. يمكنك تعطيل الإحصاء في أي وقت.",
      "سياسة خصوصية Umami"
    ],
    "faq": [
      [
        "اللعبة لا تعمل",
        "تحقق من ملف التثبيت وثبّت Visual C++ v14 x64 واختر مجلدًا قابلًا للكتابة. نوصي باستخدام Windows 10 أو Windows 11 بمعمارية x64 وبطاقة رسوميات تدعم Direct3D 11 بمستوى الميزات 11_0 وحزمة Visual C++ v14 x64. وفّر 20 غيغابايت من المساحة الحرة، إضافة إلى مساحة للملفات المؤقتة أثناء التحويل."
      ],
      [
        "لم يتم التعرّف على صورة القرص",
        "المطلوب فقط ملف ISO لإصدار PS2 الأمريكي (SLUS-20184). لا تختر ملف ZIP أو إصدار منطقة أخرى."
      ],
      [
        "الترجمة أو الشاشة العريضة لا تظهر",
        "احتفظ بأسماء ملفات ZIP. أضف text v1.0.53 للترجمة وحزمتَي ui وtextures معًا للشاشة العريضة من المشغّل."
      ]
    ],
    "movement": "تقترب الكاميرا من الشخصية قرب الجدران وتبدّل الكتف تلقائيًا عند التصويب في الممرات الضيقة. يمكنك اختيار وحدة التحكم وعكس كل محور للفأرة وعصي التحكم على حدة."
  },
  "de": {
    "media": "Galerie",
    "downloads": "Downloads",
    "tools": "Spieler-Tools",
    "alt": "Gitee-Download",
    "release": "Versionshinweise",
    "watch": "Zum Vorstellungsvideo",
    "count": "Installer-Downloads auf GitHub",
    "split": "Speichere beide Teile und beide Prüfdateien von Gitee im selben Ordner. Starte Verify-SHA256.cmd. Wenn SHA-256 OK angezeigt wird, entpacke .001 mit 7-Zip.",
    "notes": "Fehler 78 am Monitor im Trainingszentrum, am Hydraulikpult der Flughafenbrücke und bei der Rückkehr zu den beiden Hunden wurde behoben. Treffer bei aufstehenden Zombies und der Zielwechsel nach einem Abschuss funktionieren zuverlässiger, F2 öffnet den Spielstandverlauf mit Vorschaubildern und das HD-Paket restauriert acht Familienporträts.",
    "search": "Hilfe durchsuchen",
    "empty": "Keine Treffer",
    "credits": "Projekt und Danksagung",
    "compare": "Vergleich",
    "photos": "Screenshots",
    "all": "Alle",
    "game": "Spiel",
    "cg": "Filmsequenzen",
    "original": "Original",
    "keyboard": "Tastatur und Maus",
    "close": "Schließen",
    "prev": "Zurück",
    "next": "Weiter",
    "menu": "Menü",
    "keys": "Steuerung durchsuchen",
    "video": "Video",
    "privacy": [
      "Besuche und Klicks mit Umami zählen",
      "Umami nutzt IP-Adresse und Browserinformationen zur Schätzung der Besucherzahl. Wir senden Sprache, Herkunftswebsite, Version und Aktion. Dateien und Suchbegriffe bleiben lokal. Jederzeit abschaltbar.",
      "Datenschutz bei Umami"
    ],
    "faq": [
      [
        "Das Spiel startet nicht",
        "Prüfe den Installer, installiere Visual C++ v14 x64 und wähle einen beschreibbaren Ordner. Wir empfehlen Windows 10 oder 11 x64, Direct3D 11 mit Featurelevel 11_0 und Visual C++ v14 x64. Plane 20 GB freien Speicherplatz und zusätzlichen Platz für die Konvertierung ein."
      ],
      [
        "Das Disc-Abbild wird nicht erkannt",
        "Nur die US-ISO für PS2 (SLUS-20184) ist erforderlich. Wähle keine ZIP-Datei oder andere Region."
      ],
      [
        "Übersetzung oder Breitbild fehlt",
        "Behalte die ZIP-Namen bei. Füge im Launcher text v1.0.53 für Übersetzungen bzw. ui und textures zusammen für Breitbild hinzu."
      ]
    ],
    "movement": "Die Schulterkamera rückt an Wänden näher heran und kann beim Zielen in engen Gängen die Seite wechseln. Wähle einen Controller und kehre die Achsen von Maus und Sticks einzeln um."
  },
  "fr": {
    "media": "Galerie",
    "downloads": "Téléchargements",
    "tools": "Outils",
    "alt": "Miroir Gitee",
    "release": "Notes de version",
    "watch": "Voir la présentation",
    "count": "Téléchargements de l’installeur sur GitHub",
    "split": "Placez les deux parties et les deux fichiers de vérification de Gitee dans le même dossier. Lancez Verify-SHA256.cmd. Après le message SHA-256 OK, décompressez le fichier .001 avec 7-Zip.",
    "notes": "L’erreur 78 a été corrigée sur le moniteur du centre d’entraînement, au panneau hydraulique du pont de l’aéroport et au retour dans la zone des deux chiens. Les tirs sur les zombies qui se relèvent et le changement de cible après une élimination sont plus fiables, F2 ouvre l’historique illustré des sauvegardes et le pack HD restaure huit portraits de famille.",
    "search": "Rechercher dans l’aide",
    "empty": "Aucun résultat",
    "credits": "À propos et remerciements",
    "compare": "Comparaison",
    "photos": "Captures",
    "all": "Tout",
    "game": "En jeu",
    "cg": "Cinématiques",
    "original": "Original",
    "keyboard": "Clavier et souris",
    "close": "Fermer",
    "prev": "Précédente",
    "next": "Suivante",
    "menu": "Menu",
    "keys": "Chercher une commande",
    "video": "Vidéo",
    "privacy": [
      "Autoriser Umami à compter les visites et les clics",
      "Umami traite l’adresse IP et les informations du navigateur pour estimer le nombre de visiteurs. Le site transmet la langue, le site référent, la version et l’action. Fichiers et recherches restent sur votre appareil. Désactivation possible à tout moment.",
      "Confidentialité chez Umami"
    ],
    "faq": [
      [
        "Le jeu ne démarre pas",
        "Vérifiez l’installeur, installez Visual C++ v14 x64 et choisissez un dossier accessible en écriture. Nous recommandons Windows 10 ou 11 x64, Direct3D 11 avec le niveau de fonctionnalité 11_0 et Visual C++ v14 x64. Prévoyez 20 Go d’espace libre et de l’espace temporaire pour la conversion."
      ],
      [
        "L’image disque n’est pas reconnue",
        "Seule l’ISO PS2 américaine (SLUS-20184) est requise. Ne sélectionnez ni ZIP ni autre région."
      ],
      [
        "Traduction ou écran large indisponible",
        "Conservez les noms des ZIP. Dans le lanceur, ajoutez text v1.0.53 pour la traduction et les deux packs ui et textures pour le 16:9."
      ]
    ],
    "movement": "La caméra à l’épaule se rapproche près des murs et peut changer de côté quand vous visez dans un passage étroit. Choisissez votre manette et inversez chaque axe de la souris et des sticks séparément."
  },
  "es": {
    "media": "Galería",
    "downloads": "Descargas",
    "tools": "Herramientas",
    "alt": "Descarga en Gitee",
    "release": "Notas de la versión",
    "watch": "Ver presentación",
    "count": "Descargas del instalador en GitHub",
    "split": "Guarda las dos partes y los dos archivos de verificación de Gitee en la misma carpeta. Ejecuta Verify-SHA256.cmd. Cuando aparezca SHA-256 OK, extrae el archivo .001 con 7-Zip.",
    "notes": "Se ha corregido el error 78 al consultar el monitor del centro de entrenamiento, usar el panel hidráulico del puente del aeropuerto o volver a la zona de los dos perros. Se han mejorado los impactos en zombis que se levantan y el cambio de objetivo tras una baja, se ha añadido el historial de partidas con capturas en F2 y se han restaurado ocho retratos familiares en el paquete HD.",
    "search": "Buscar en la ayuda",
    "empty": "Sin resultados",
    "credits": "Acerca del proyecto y agradecimientos",
    "compare": "Comparativa",
    "photos": "Capturas",
    "all": "Todo",
    "game": "En el juego",
    "cg": "Cinemáticas",
    "original": "Original",
    "keyboard": "Teclado y ratón",
    "close": "Cerrar",
    "prev": "Anterior",
    "next": "Siguiente",
    "menu": "Menú",
    "keys": "Buscar controles",
    "video": "Vídeo",
    "privacy": [
      "Permitir que Umami cuente visitas y clics",
      "Umami procesa la IP y los datos del navegador para estimar las visitas únicas. Enviamos idioma, sitio de origen, versión y acción. Los archivos y las búsquedas se quedan en tu dispositivo. Puedes desactivarlo cuando quieras.",
      "Privacidad de Umami"
    ],
    "faq": [
      [
        "El juego no arranca",
        "Verifica el instalador, instala Visual C++ v14 x64 y elige una carpeta con permiso de escritura. Se recomienda usar Windows 10/11 x64, Direct3D 11 con nivel de funcionalidad 11_0 y Visual C++ v14 x64. Reserva 20 GB más espacio temporal para la conversión."
      ],
      [
        "No se reconoce la imagen del disco",
        "Solo se requiere la ISO estadounidense de PS2 (SLUS-20184). No elijas un ZIP ni otra región."
      ],
      [
        "Faltan los subtítulos o la pantalla panorámica",
        "Conserva los nombres de los ZIP. Añade text v1.0.53 para traducir el juego y tanto ui como textures para el formato panorámico desde el lanzador."
      ]
    ],
    "movement": "La cámara sobre el hombro se acerca junto a las paredes y puede cambiar de lado al apuntar en pasillos estrechos. Elige el mando e invierte por separado cada eje del ratón y de las palancas."
  },
  "es-419": {
    "media": "Galería",
    "downloads": "Descargas",
    "tools": "Herramientas",
    "alt": "Descargar desde Gitee",
    "release": "Notas de la versión",
    "watch": "Ver presentación",
    "count": "Descargas del instalador en GitHub",
    "split": "Guarda las dos partes y los dos archivos de verificación de Gitee en la misma carpeta. Ejecuta Verify-SHA256.cmd. Cuando veas SHA-256 OK, descomprime el archivo .001 con 7-Zip.",
    "notes": "Corregimos el error 78 al consultar el monitor del centro de entrenamiento, usar el panel hidráulico del puente del aeropuerto o volver a la zona de los dos perros. Mejoramos los impactos en zombis que se levantan y el cambio de objetivo tras una baja, agregamos el historial de partidas con capturas en F2 y restauramos ocho retratos familiares en el paquete HD.",
    "search": "Buscar en la ayuda",
    "empty": "Sin resultados",
    "credits": "Acerca del proyecto y agradecimientos",
    "compare": "Comparar",
    "photos": "Capturas",
    "all": "Todo",
    "game": "Partida",
    "cg": "Cinemáticas",
    "original": "Original",
    "keyboard": "Teclado y mouse",
    "close": "Cerrar",
    "prev": "Anterior",
    "next": "Siguiente",
    "menu": "Menú",
    "keys": "Buscar controles",
    "video": "Video",
    "privacy": [
      "Permitir que Umami registre visitas y clics",
      "Umami usa la IP y datos del navegador para estimar los visitantes únicos. Enviamos el idioma, el sitio de origen, la versión y la acción. Los archivos y las búsquedas quedan en tu dispositivo. Puedes desactivarlo cuando quieras.",
      "Privacidad de Umami"
    ],
    "faq": [
      [
        "El juego no inicia",
        "Verifica el instalador, instala Visual C++ v14 x64 y elige una carpeta con permiso de escritura. Se recomienda usar Windows 10/11 x64, Direct3D 11 con nivel de funcionalidad 11_0 y Visual C++ v14 x64. Reserva 20 GB más espacio temporal para la conversión."
      ],
      [
        "No se reconoce la imagen del disco",
        "Solo necesitas la ISO de PS2 de EE. UU. (SLUS-20184). No selecciones un ZIP ni otra región."
      ],
      [
        "No aparecen los subtítulos o la pantalla ancha",
        "Conserva los nombres de los ZIP. En el iniciador agrega text v1.0.53 para la traducción, y ui junto con textures para la pantalla ancha."
      ]
    ],
    "movement": "La cámara sobre el hombro se acerca junto a las paredes y puede cambiar de lado al apuntar en pasillos angostos. Elige el control e invierte por separado cada eje del mouse y de las palancas."
  },
  "it": {
    "media": "Galleria",
    "downloads": "Download",
    "tools": "Strumenti",
    "alt": "Scarica da Gitee",
    "release": "Note di rilascio",
    "watch": "Guarda la presentazione",
    "count": "Download del programma di installazione su GitHub",
    "split": "Salva le due parti e i due file di verifica di Gitee nella stessa cartella. Esegui Verify-SHA256.cmd e, quando compare SHA-256 OK, estrai il file .001 con 7-Zip.",
    "notes": "Corretto l’errore 78 al monitor del centro di addestramento, al pannello idraulico del ponte dell’aeroporto e al ritorno nell’area dei due cani. Migliorati i colpi sugli zombi che si rialzano e il cambio di bersaglio dopo un’uccisione, aggiunta la cronologia dei salvataggi con anteprime su F2 e restaurati otto ritratti di famiglia nel pacchetto HD.",
    "search": "Cerca nella guida",
    "empty": "Nessun risultato",
    "credits": "Progetto e ringraziamenti",
    "compare": "Confronto",
    "photos": "Immagini",
    "all": "Tutto",
    "game": "In gioco",
    "cg": "Filmati",
    "original": "Originale",
    "keyboard": "Tastiera e mouse",
    "close": "Chiudi",
    "prev": "Precedente",
    "next": "Successiva",
    "menu": "Menu",
    "keys": "Cerca comandi",
    "video": "Video",
    "privacy": [
      "Consenti a Umami di contare visite e clic",
      "Umami usa indirizzo IP e dati del browser per stimare i visitatori unici. Inviamo lingua, sito di provenienza, versione e azione. File e ricerche restano sul dispositivo. Puoi disattivare le statistiche in qualsiasi momento.",
      "Privacy di Umami"
    ],
    "faq": [
      [
        "Il gioco non si avvia",
        "Verifica il programma di installazione, installa Visual C++ v14 x64 e scegli una cartella scrivibile. Consigliamo Windows 10 o 11 x64, Direct3D 11 con livello di funzionalità 11_0 e Visual C++ v14 x64. Prevedi 20 GB liberi e altro spazio temporaneo per la conversione."
      ],
      [
        "L’immagine disco non viene riconosciuta",
        "Serve solo l’ISO PS2 statunitense (SLUS-20184). Non scegliere uno ZIP o un’altra regione."
      ],
      [
        "Mancano sottotitoli o formato panoramico",
        "Mantieni i nomi degli ZIP. Nel programma di avvio aggiungi text v1.0.53 per la traduzione e sia ui sia textures per il formato panoramico."
      ]
    ],
    "movement": "La telecamera sulla spalla si avvicina in prossimità dei muri e può cambiare lato quando miri in spazi stretti. Scegli il controller e inverti separatamente ciascun asse del mouse e delle levette."
  },
  "pt-BR": {
    "media": "Galeria",
    "downloads": "Downloads",
    "tools": "Ferramentas",
    "alt": "Baixar pelo Gitee",
    "release": "Notas da versão",
    "watch": "Assistir à apresentação",
    "count": "Downloads do instalador no GitHub",
    "split": "Salve as duas partes e os dois arquivos de verificação do Gitee na mesma pasta. Execute Verify-SHA256.cmd e, quando aparecer SHA-256 OK, extraia o arquivo .001 com o 7-Zip.",
    "notes": "Corrigimos o erro 78 ao consultar o monitor do centro de treinamento, usar o painel hidráulico da ponte do aeroporto ou voltar à área dos dois cães. Melhoramos os acertos em zumbis que se levantam e a troca de alvo após um abate, incluímos o histórico de salvamentos com imagens em F2 e restauramos oito retratos de família no pacote HD.",
    "search": "Buscar na ajuda",
    "empty": "Nenhum resultado",
    "credits": "Sobre o projeto e agradecimentos",
    "compare": "Comparar",
    "photos": "Capturas",
    "all": "Tudo",
    "game": "No jogo",
    "cg": "Cenas",
    "original": "Original",
    "keyboard": "Teclado e mouse",
    "close": "Fechar",
    "prev": "Anterior",
    "next": "Próxima",
    "menu": "Menu",
    "keys": "Buscar comandos",
    "video": "Vídeo",
    "privacy": [
      "Permitir que o Umami conte visitas e cliques",
      "O Umami usa o IP e os dados do navegador para estimar visitantes únicos. Enviamos idioma, site de origem, versão e ação. Arquivos e buscas ficam no dispositivo. Desative quando quiser.",
      "Privacidade do Umami"
    ],
    "faq": [
      [
        "O jogo não inicia",
        "Verifique o instalador, instale o Visual C++ v14 x64 e escolha uma pasta com permissão de gravação. Recomendamos Windows 10/11 x64, Direct3D 11 com nível de recurso 11_0 e Visual C++ v14 x64. Reserve 20 GB e espaço temporário adicional para a conversão."
      ],
      [
        "A imagem do disco não é reconhecida",
        "Só é necessária a ISO americana de PS2 (SLUS-20184). Não selecione um ZIP ou outra região."
      ],
      [
        "Não aparecem legendas ou tela ampla",
        "Mantenha os nomes dos ZIPs. No inicializador, adicione text v1.0.53 para a tradução e os dois pacotes ui e textures para 16:9."
      ]
    ],
    "movement": "A câmera sobre o ombro se aproxima junto às paredes e pode trocar de lado ao mirar em corredores estreitos. Escolha o controle e inverta cada eixo do mouse e dos analógicos separadamente."
  },
  "pt-PT": {
    "media": "Galeria",
    "downloads": "Transferências",
    "tools": "Ferramentas",
    "alt": "Transferir do Gitee",
    "release": "Notas da versão",
    "watch": "Ver apresentação",
    "count": "Transferências do instalador no GitHub",
    "split": "Guarda as duas partes e os dois ficheiros de verificação do Gitee na mesma pasta. Executa Verify-SHA256.cmd. Quando aparecer SHA-256 OK, extrai o ficheiro .001 com o 7-Zip.",
    "notes": "Foi corrigido o erro 78 ao consultar o monitor do centro de treino, usar o painel hidráulico da ponte do aeroporto ou voltar à zona dos dois cães. Melhorámos os acertos em zombies que se levantam e a mudança de alvo após um abate, adicionámos o histórico de gravações com imagens em F2 e restaurámos oito retratos de família no pacote HD.",
    "search": "Pesquisar na ajuda",
    "empty": "Sem resultados",
    "credits": "Sobre o projeto e agradecimentos",
    "compare": "Comparar",
    "photos": "Capturas",
    "all": "Tudo",
    "game": "Em jogo",
    "cg": "Cinemáticas",
    "original": "Original",
    "keyboard": "Teclado e rato",
    "close": "Fechar",
    "prev": "Anterior",
    "next": "Seguinte",
    "menu": "Menu",
    "keys": "Pesquisar comandos",
    "video": "Vídeo",
    "privacy": [
      "Permitir ao Umami contar visitas e cliques",
      "O Umami usa o IP e dados do navegador para estimar visitantes únicos. Enviamos o idioma, o site de origem, a versão e a ação. Os ficheiros e as pesquisas ficam no dispositivo. Podes desativar a qualquer momento.",
      "Privacidade do Umami"
    ],
    "faq": [
      [
        "O jogo não arranca",
        "Verifica o instalador, instala o Visual C++ v14 x64 e escolhe uma pasta com permissão de escrita. Recomendamos Windows 10/11 x64, Direct3D 11 com nível de funcionalidade 11_0 e Visual C++ v14 x64. Reserva 20 GB e espaço temporário adicional para a conversão."
      ],
      [
        "A imagem do disco não é reconhecida",
        "Só precisas da ISO americana da PS2 (SLUS-20184). Não escolhas um ZIP nem outra região."
      ],
      [
        "Faltam legendas ou ecrã panorâmico",
        "Mantém os nomes dos ZIP. No programa de arranque, adiciona text v1.0.53 para a tradução e os pacotes ui e textures para 16:9."
      ]
    ],
    "movement": "A câmara sobre o ombro aproxima-se junto às paredes e pode mudar de lado ao apontar em corredores estreitos. Escolhe o comando e inverte cada eixo do rato e dos manípulos separadamente."
  },
  "cs": {
    "media": "Galerie",
    "downloads": "Ke stažení",
    "tools": "Nástroje",
    "alt": "Stáhnout z Gitee",
    "release": "Poznámky k vydání",
    "watch": "Přehrát úvodní video",
    "count": "Počet stažení instalátoru z GitHubu",
    "split": "Obě části a oba ověřovací soubory z Gitee uložte do stejné složky. Spusťte Verify-SHA256.cmd. Po zobrazení SHA-256 OK rozbalte soubor .001 pomocí 7-Zipu.",
    "notes": "Opravili jsme chybu 78 u monitoru ve výcvikovém středisku, u hydraulického panelu na letištním mostě a při návratu do oblasti se dvěma psy. Zlepšili jsme zásahy vstávajících zombií a přepínání cílů po zabití, přidali historii uložených pozic s náhledy pod F2 a v HD balíčku obnovili osm rodových portrétů.",
    "search": "Hledat v nápovědě",
    "empty": "Žádné výsledky",
    "credits": "O projektu a poděkování",
    "compare": "Porovnání",
    "photos": "Snímky",
    "all": "Vše",
    "game": "Ze hry",
    "cg": "Filmové scény",
    "original": "Originál",
    "keyboard": "Klávesnice a myš",
    "close": "Zavřít",
    "prev": "Předchozí",
    "next": "Další",
    "menu": "Nabídka",
    "keys": "Hledat ovládání",
    "video": "Video",
    "privacy": [
      "Povolit službě Umami počítat návštěvy a kliknutí",
      "Umami odhaduje počet návštěvníků z IP adresy a údajů prohlížeče. Posíláme jazyk, odkazující web, verzi a akci. Soubory i hledané výrazy zůstávají v zařízení. Měření lze kdykoli vypnout.",
      "Ochrana soukromí u Umami"
    ],
    "faq": [
      [
        "Hra se nespustí",
        "Ověřte instalátor, nainstalujte Visual C++ v14 x64 a zvolte složku s právem zápisu. Doporučujeme Windows 10 nebo 11 x64, Direct3D 11 s úrovní funkcí 11_0 a Visual C++ v14 x64. Vyhraďte si 20 GB volného místa a další dočasný prostor pro převod."
      ],
      [
        "Obraz disku se nenačetl",
        "Stačí americký obraz ISO pro PS2 (SLUS-20184). Nevybírejte ZIP ani jiný region."
      ],
      [
        "Chybí překlad nebo širokoúhlý obraz",
        "Ponechte názvy ZIP beze změn. Ve spouštěči přidejte text v1.0.53 pro překlad a oba balíčky ui a textures pro 16:9."
      ]
    ],
    "movement": "Kamera přes rameno se u stěn přiblíží a při míření v úzkých prostorách může změnit stranu. Můžete vybrat ovladač a obrátit každou osu myši i páček zvlášť."
  },
  "pl": {
    "media": "Galeria",
    "downloads": "Pobieranie",
    "tools": "Narzędzia",
    "alt": "Pobierz z Gitee",
    "release": "Informacje o wydaniu",
    "watch": "Obejrzyj prezentację",
    "count": "Pobrania instalatora z GitHub",
    "split": "Zapisz obie części i oba pliki weryfikacyjne z Gitee w jednym folderze. Uruchom Verify-SHA256.cmd. Po wyświetleniu SHA-256 OK wypakuj plik .001 programem 7-Zip.",
    "notes": "Naprawiono błąd 78 przy monitorze w ośrodku szkoleniowym, przy panelu hydraulicznym mostu na lotnisku i po powrocie do strefy z dwoma psami. Poprawiono trafienia we wstające zombie i zmianę celu po zabiciu wroga, dodano historię zapisów z podglądem pod F2 i odnowiono osiem portretów rodzinnych w pakiecie HD.",
    "search": "Szukaj w pomocy",
    "empty": "Brak wyników",
    "credits": "O projekcie i podziękowania",
    "compare": "Porównanie",
    "photos": "Zrzuty ekranu",
    "all": "Wszystkie",
    "game": "Rozgrywka",
    "cg": "Przerywniki",
    "original": "Oryginał",
    "keyboard": "Klawiatura i mysz",
    "close": "Zamknij",
    "prev": "Poprzedni",
    "next": "Następny",
    "menu": "Menu",
    "keys": "Szukaj akcji",
    "video": "Film",
    "privacy": [
      "Pozwól Umami zliczać wizyty i kliknięcia",
      "Umami przetwarza adres IP i dane przeglądarki, by oszacować liczbę osób. Wysyłamy język, witrynę odsyłającą, wersję i akcję. Pliki i wyszukiwania pozostają na urządzeniu. Statystyki można wyłączyć w każdej chwili.",
      "Prywatność w Umami"
    ],
    "faq": [
      [
        "Gra się nie uruchamia",
        "Sprawdź instalator, zainstaluj Visual C++ v14 x64 i wybierz folder z prawem zapisu. Zalecamy Windows 10 lub 11 x64, Direct3D 11 z poziomem funkcji 11_0 oraz Visual C++ v14 x64. Przygotuj 20 GB wolnego miejsca i dodatkową przestrzeń na czas konwersji."
      ],
      [
        "Obraz płyty nie jest rozpoznawany",
        "Wymagany jest tylko amerykański obraz ISO na PS2 (SLUS-20184). Nie wybieraj ZIP ani innego regionu."
      ],
      [
        "Brak tłumaczenia lub obrazu panoramicznego",
        "Zachowaj nazwy plików ZIP. W programie uruchamiającym dodaj text v1.0.53 dla tłumaczeń oraz oba pakiety ui i textures dla 16:9."
      ]
    ],
    "movement": "Kamera znad ramienia zbliża się przy ścianach i może zmienić stronę podczas celowania w ciasnych przejściach. Wybierz kontroler i odwróć każdą oś myszy oraz drążków osobno."
  },
  "ru": {
    "media": "Галерея",
    "downloads": "Скачать",
    "tools": "Инструменты",
    "alt": "Зеркало Gitee",
    "release": "О версии",
    "watch": "Смотреть обзор",
    "count": "Загрузки установщика с GitHub",
    "split": "Сохраните обе части и оба файла проверки с Gitee в одной папке. Запустите Verify-SHA256.cmd. После сообщения SHA-256 OK распакуйте файл .001 с помощью 7-Zip.",
    "notes": "Исправлена ошибка 78 при просмотре монитора в учебном центре, работе с гидравликой моста в аэропорту и возвращении в зону с двумя собаками. Улучшены попадания по встающим зомби и смена цели после убийства, по F2 открывается история сохранений со снимками, а в HD-пакете восстановлены восемь семейных портретов.",
    "search": "Поиск в справке",
    "empty": "Ничего не найдено",
    "credits": "О проекте и благодарности",
    "compare": "Сравнение",
    "photos": "Снимки экрана",
    "all": "Все",
    "game": "Игра",
    "cg": "Видеоролики",
    "original": "Оригинал",
    "keyboard": "Клавиатура и мышь",
    "close": "Закрыть",
    "prev": "Назад",
    "next": "Вперёд",
    "menu": "Меню",
    "keys": "Поиск по управлению",
    "video": "Видео",
    "privacy": [
      "Разрешить Umami считать посещения и нажатия",
      "Umami обрабатывает IP-адрес и данные браузера для оценки числа посетителей. Передаются язык, сайт перехода, версия и действие. Файлы и поисковые запросы остаются на устройстве. Сбор статистики можно отключить.",
      "Конфиденциальность Umami"
    ],
    "faq": [
      [
        "Игра не запускается",
        "Проверьте установщик, установите Visual C++ v14 x64 и выберите папку с правом записи. Рекомендуем Windows 10 или 11 x64, видеокарту с поддержкой Direct3D 11 уровня функций 11_0 и Visual C++ v14 x64. Освободите 20 ГБ на диске и оставьте дополнительное место для временных файлов конвертации."
      ],
      [
        "Образ диска не распознан",
        "Требуется только ISO американской версии PS2 (SLUS-20184). Не выбирайте ZIP или другую региональную версию."
      ],
      [
        "Нет перевода или широкоформатного режима",
        "Сохраните имена ZIP. В программе запуска добавьте text v1.0.53 для перевода, а для 16:9 оба пакета ui и textures."
      ]
    ],
    "movement": "У стен камера приближается к персонажу, а при прицеливании в узких проходах может сменить плечо. Можно выбрать геймпад и отдельно инвертировать каждую ось мыши и стиков."
  },
  "uk": {
    "media": "Галерея",
    "downloads": "Завантаження",
    "tools": "Інструменти",
    "alt": "Дзеркало Gitee",
    "release": "Про випуск",
    "watch": "Переглянути огляд",
    "count": "Завантаження інсталятора з GitHub",
    "split": "Збережіть обидві частини й обидва файли перевірки з Gitee в одній папці. Запустіть Verify-SHA256.cmd. Після повідомлення SHA-256 OK розпакуйте файл .001 за допомогою 7-Zip.",
    "notes": "Виправлено помилку 78 під час перегляду монітора в навчальному центрі, роботи з гідравлічною панеллю мосту в аеропорту й повернення до зони з двома собаками. Поліпшено влучання в зомбі, які підводяться, і зміну цілі після вбивства, за F2 відкривається історія збережень зі знімками, а в HD-пакеті відновлено вісім родинних портретів.",
    "search": "Пошук у довідці",
    "empty": "Нічого не знайдено",
    "credits": "Про проєкт і подяки",
    "compare": "Порівняння",
    "photos": "Знімки екрана",
    "all": "Усі",
    "game": "Гра",
    "cg": "Відеоролики",
    "original": "Оригінал",
    "keyboard": "Клавіатура й миша",
    "close": "Закрити",
    "prev": "Назад",
    "next": "Далі",
    "menu": "Меню",
    "keys": "Пошук дій",
    "video": "Відео",
    "privacy": [
      "Дозволити Umami рахувати відвідування й натискання",
      "Umami обробляє IP-адресу й дані браузера для оцінки кількості відвідувачів. Надсилаються мова, сайт переходу, версія та дія. Файли й пошукові запити залишаються на пристрої. Збір статистики можна вимкнути.",
      "Конфіденційність Umami"
    ],
    "faq": [
      [
        "Гра не запускається",
        "Перевірте інсталятор, установіть Visual C++ v14 x64 і виберіть папку з правом запису. Рекомендуємо Windows 10 або 11 x64, відеокарту з підтримкою Direct3D 11 рівня функцій 11_0 і Visual C++ v14 x64. Звільніть 20 ГБ на диску та залиште додаткове місце для тимчасових файлів перетворення."
      ],
      [
        "Образ диска не розпізнано",
        "Потрібен лише ISO американської версії PS2 (SLUS-20184). Не вибирайте ZIP або інший регіон."
      ],
      [
        "Немає перекладу або широкоформатного режиму",
        "Збережіть назви ZIP. У програмі запуску додайте text v1.0.53 для перекладу, а для 16:9 обидва пакети ui й textures."
      ]
    ],
    "movement": "Біля стін камера наближається до персонажа, а під час прицілювання у вузьких проходах може змінити плече. Можна вибрати контролер і окремо інвертувати кожну вісь миші та стіків."
  },
  "tr": {
    "media": "Galeri",
    "downloads": "İndir",
    "tools": "Araçlar",
    "alt": "Gitee’den indir",
    "release": "Sürüm notları",
    "watch": "Tanıtımı izle",
    "count": "GitHub yükleyici indirme sayısı",
    "split": "Gitee’den iki parçayı ve iki doğrulama dosyasını aynı klasöre kaydedin. Verify-SHA256.cmd dosyasını çalıştırın. SHA-256 OK mesajını gördükten sonra .001 dosyasını 7-Zip ile çıkarın.",
    "notes": "Eğitim merkezindeki monitörü incelerken, havaalanı köprüsünün hidrolik panelini kullanırken veya iki köpeğin olduğu bölgeye dönerken görülen 78 numaralı hata düzeltildi. Ayağa kalkan zombilere isabet ve düşman öldükten sonra hedef değiştirme iyileştirildi, F2 ile açılan resimli kayıt geçmişi eklendi ve HD paketinde sekiz aile portresi restore edildi.",
    "search": "Yardımda ara",
    "empty": "Sonuç bulunamadı",
    "credits": "Proje hakkında ve teşekkürler",
    "compare": "Karşılaştır",
    "photos": "Ekran görüntüleri",
    "all": "Tümü",
    "game": "Oyun içi",
    "cg": "Sinematikler",
    "original": "Orijinal",
    "keyboard": "Klavye ve fare",
    "close": "Kapat",
    "prev": "Önceki",
    "next": "Sonraki",
    "menu": "Menü",
    "keys": "Kontrollerde ara",
    "video": "Video",
    "privacy": [
      "Umami ziyaret ve tıklamaları saysın",
      "Umami tekil ziyaretçi sayısını tahmin etmek için IP adresini ve tarayıcı bilgilerini işler. Dil, yönlendiren site, sürüm ve işlem adı gönderilir. Dosyalar ve aramalar cihazda kalır. İstediğiniz zaman kapatabilirsiniz.",
      "Umami gizlilik politikası"
    ],
    "faq": [
      [
        "Oyun açılmıyor",
        "Yükleyiciyi doğrulayın, Visual C++ v14 x64 kurun ve yazılabilir bir klasör seçin. Windows 10/11 x64, Direct3D 11 (özellik düzeyi 11_0) ve Visual C++ v14 x64 önerilir. 20 GB boş alana ek olarak dönüştürme işlemi için geçici alan ayırın."
      ],
      [
        "Disk kalıbı tanınmıyor",
        "Yalnızca ABD PS2 ISO dosyası (SLUS-20184) gereklidir. ZIP veya başka bir bölge seçmeyin."
      ],
      [
        "Çeviri veya geniş ekran görünmüyor",
        "ZIP adlarını koruyun. Başlatıcıda çeviri için text v1.0.53, geniş ekran için hem ui hem de textures paketini ekleyin."
      ]
    ],
    "movement": "Omuz kamerası duvarların yanında yaklaşır ve dar alanlarda nişan alırken taraf değiştirebilir. Kontrol cihazını seçebilir, farenin ve analog çubukların her eksenini ayrı ayrı ters çevirebilirsin."
  }
};
