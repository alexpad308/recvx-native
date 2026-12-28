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
    "notes": "Fixed errors that could occur when the gas or self-destruct timer expired, a display issue with the English security monitor prompt and stray text on empty inventory pages. You can now assign separate shortcuts to copies of the same weapon. Keep your v1.0.18 text pack.",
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
        "Keep the original ZIP names. Import text v1.0.18 for translations, or both ui and textures for widescreen, in the launcher."
      ]
    ],
    "legacy": "Previous version",
    "movement": "In Classic mode, the left stick and numpad 8, 5, 4 and 6 move you relative to the screen. The D-pad and WASD keep the original tank controls."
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
    "notes": "修复毒气和自爆倒计时结束时可能出现的报错、英文监视器选项的显示问题和空白道具页上的多余文字。快捷装备可以分别登记同款武器。已有的 v1.0.18 文字包可继续使用。",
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
        "保留 ZIP 原名，在启动器中补装 text v1.0.18 获取译文和字幕。16:9 需要同时导入 ui 和 textures。"
      ]
    ],
    "legacy": "旧版",
    "movement": "经典模式下，左摇杆和数字小键盘 8、5、4、6 可按画面方向移动，十字键和 WASD 仍按角色朝向操作。"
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
    "notes": "修正毒氣與自爆倒數結束時可能發生的錯誤、英文版監視器選項顯示異常，以及空白道具頁上多出的文字。快捷裝備可分別登錄同款武器。原有的 v1.0.18 文字包可繼續使用。",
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
        "請保留 ZIP 原名。用啟動器補裝 text v1.0.18 取得譯文和字幕，16:9 需同時匯入 ui 與 textures。"
      ]
    ],
    "legacy": "舊版",
    "movement": "經典模式下，可用左搖桿或數字鍵盤的 8、5、4、6 依畫面方向移動。方向鍵和 WASD 仍以角色面向為準。"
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
    "notes": "毒ガスや自爆のカウントダウン終了時に発生することがあるエラー、英語版の監視モニターの選択肢の表示、空のアイテム欄に文字が残る不具合を修正しました。同じ種類の武器も個別にショートカットに登録できます。テキストパックは v1.0.18 を引き続き使えます。",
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
        "ZIP の元の名前を保ち、ランチャーで翻訳には text v1.0.18、ワイド画面には ui と textures の両方を追加してください。"
      ]
    ],
    "legacy": "旧バージョン",
    "movement": "クラシック操作では、左スティックとテンキーの 8・5・4・6 で画面の上下左右に移動できます。方向キーと WASD は従来のラジコン操作です。"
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
    "notes": "독가스 또는 자폭 카운트다운이 끝날 때 발생할 수 있는 오류와 영어판 감시 모니터 선택지 표시 문제, 빈 소지품 화면에 글자가 남는 현상을 수정했습니다. 같은 종류의 무기도 각각 단축키에 등록할 수 있습니다. v1.0.18 텍스트 팩은 그대로 사용하세요.",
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
        "ZIP 이름은 그대로 두세요. 런처에서 번역용 text v1.0.18를 추가하고 와이드 화면은 ui와 textures를 모두 추가하세요."
      ]
    ],
    "legacy": "이전 버전",
    "movement": "클래식 모드에서 왼쪽 스틱과 숫자 키패드의 8, 5, 4, 6으로 화면 기준 이동이 가능합니다. 방향키와 WASD는 기존처럼 캐릭터가 바라보는 방향을 기준으로 합니다."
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
    "notes": "عالجنا أخطاء قد تحدث عند انتهاء العد التنازلي للغاز أو التدمير الذاتي، وصححنا عرض خيارات شاشة المراقبة بالإنجليزية وأزلنا النص الزائد من صفحات الجرد الفارغة. يمكنك تخصيص اختصار مستقل لكل نسخة من السلاح نفسه. تظل حزمة النصوص v1.0.18 متوافقة.",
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
        "احتفظ بأسماء ملفات ZIP. أضف text v1.0.18 للترجمة وحزمتَي ui وtextures معًا للشاشة العريضة من المشغّل."
      ]
    ],
    "legacy": "إصدار سابق",
    "movement": "في النمط الكلاسيكي تتحرك الشخصية وفق اتجاهات الشاشة بالعصا اليسرى أو مفاتيح 8 و5 و4 و6 على لوحة الأرقام. وتظل أزرار الاتجاهات ومفاتيح WASD مرتبطة باتجاه الشخصية."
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
    "notes": "Fehler beim Ablauf des Gas- oder Selbstzerstörungs-Countdowns, die englische Abfrage am Überwachungsmonitor und überflüssiger Text auf leeren Inventarseiten wurden korrigiert. Gleiche Waffen lassen sich nun getrennt der Schnellauswahl zuweisen. Das Textpaket v1.0.18 bleibt kompatibel.",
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
        "Behalte die ZIP-Namen bei. Füge im Launcher text v1.0.18 für Übersetzungen bzw. ui und textures zusammen für Breitbild hinzu."
      ]
    ],
    "legacy": "Ältere Version",
    "movement": "Im klassischen Modus bewegst du dich mit dem linken Stick oder den Tasten 8, 5, 4 und 6 des Ziffernblocks in Bildschirmrichtung. Steuerkreuz und WASD richten sich weiter nach der Blickrichtung der Figur."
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
    "notes": "Correction des erreurs possibles à la fin du compte à rebours du gaz ou de l’autodestruction, de l’affichage des choix en anglais sur le moniteur de surveillance et du texte parasite dans l’inventaire vide. Chaque exemplaire d’une arme peut avoir son propre raccourci. Le pack de textes v1.0.18 reste compatible.",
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
        "Conservez les noms des ZIP. Dans le lanceur, ajoutez text v1.0.18 pour la traduction et les deux packs ui et textures pour le 16:9."
      ]
    ],
    "legacy": "Ancienne version",
    "movement": "En mode classique, le stick gauche et les touches 8, 5, 4 et 6 du pavé numérique suivent les directions à l’écran. La croix directionnelle et WASD conservent les commandes d’origine."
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
    "notes": "Se han corregido posibles errores al terminar la cuenta atrás del gas o de la autodestrucción, el texto en inglés del monitor de seguridad y los textos sobrantes en páginas vacías del inventario. Puedes asignar un acceso rápido distinto a cada copia de un arma. El paquete de textos v1.0.18 sigue siendo compatible.",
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
        "Conserva los nombres de los ZIP. Añade text v1.0.18 para traducir el juego y tanto ui como textures para el formato panorámico desde el lanzador."
      ]
    ],
    "legacy": "Versión anterior",
    "movement": "En el modo clásico, el stick izquierdo y las teclas 8, 5, 4 y 6 del teclado numérico mueven al personaje según la pantalla. La cruceta y WASD mantienen los controles originales."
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
    "notes": "Se corrigieron errores que podían ocurrir al terminar la cuenta regresiva del gas o de la autodestrucción, un problema con las opciones en inglés del monitor de seguridad y texto sobrante en páginas vacías del inventario. Puedes asignar accesos directos distintos a armas del mismo tipo. El paquete de texto v1.0.18 sigue siendo compatible.",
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
        "Conserva los nombres de los ZIP. En el iniciador agrega text v1.0.18 para la traducción, y ui junto con textures para la pantalla ancha."
      ]
    ],
    "legacy": "Versión anterior",
    "movement": "En el modo clásico, mueve al personaje según la pantalla con la palanca izquierda o las teclas 8, 5, 4 y 6 del teclado numérico. La cruceta y WASD conservan los controles originales."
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
    "notes": "Corretti i possibili errori allo scadere del conto alla rovescia del gas o dell’autodistruzione, le opzioni in inglese sul monitor di sorveglianza e il testo in eccesso nelle pagine vuote dell’inventario. Puoi assegnare una scorciatoia diversa a ogni esemplare della stessa arma. Il pacchetto di testi v1.0.18 resta compatibile.",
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
        "Mantieni i nomi degli ZIP. Nel programma di avvio aggiungi text v1.0.18 per la traduzione e sia ui sia textures per il formato panoramico."
      ]
    ],
    "legacy": "Versione precedente",
    "movement": "In modalità classica la levetta sinistra e i tasti 8, 5, 4 e 6 del tastierino numerico seguono le direzioni sullo schermo. La croce direzionale e WASD mantengono i comandi originali."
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
    "notes": "Corrigimos falhas que podiam ocorrer no fim da contagem regressiva do gás ou da autodestruição, a exibição das opções em inglês no monitor de segurança e textos indevidos em páginas vazias do inventário. Cada arma do mesmo modelo pode ter um atalho próprio. O pacote de textos v1.0.18 continua compatível.",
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
        "Mantenha os nomes dos ZIPs. No inicializador, adicione text v1.0.18 para a tradução e os dois pacotes ui e textures para 16:9."
      ]
    ],
    "legacy": "Versão anterior",
    "movement": "No modo clássico, use o analógico esquerdo ou as teclas 8, 5, 4 e 6 do teclado numérico para seguir as direções da tela. O direcional e WASD mantêm os controles originais."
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
    "notes": "Corrigimos erros que podiam ocorrer no fim da contagem decrescente do gás ou da autodestruição, a apresentação das opções em inglês no monitor de vigilância e texto a mais em páginas vazias do inventário. Podes atribuir atalhos diferentes a armas do mesmo modelo. O pacote de texto v1.0.18 continua compatível.",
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
        "Mantém os nomes dos ZIP. No programa de arranque, adiciona text v1.0.18 para a tradução e os pacotes ui e textures para 16:9."
      ]
    ],
    "legacy": "Versão anterior",
    "movement": "No modo clássico, usa o manípulo esquerdo ou as teclas 8, 5, 4 e 6 do teclado numérico para te moveres segundo as direções do ecrã. Os botões direcionais e WASD mantêm os controlos originais."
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
    "notes": "Opravili jsme chyby při vypršení odpočtu plynu nebo autodestrukce, zobrazení anglické nabídky bezpečnostního monitoru a přebytečný text na prázdných stránkách inventáře. Každé zbrani stejného typu lze přiřadit vlastní zkratku. Textový balíček v1.0.18 zůstává kompatibilní.",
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
        "Ponechte názvy ZIP beze změn. Ve spouštěči přidejte text v1.0.18 pro překlad a oba balíčky ui a textures pro 16:9."
      ]
    ],
    "legacy": "Starší verze",
    "movement": "V klasickém režimu se levou páčkou a klávesami 8, 5, 4 a 6 na numerické klávesnici pohybujete podle obrazu. Směrový kříž a WASD zachovávají původní ovládání podle natočení postavy."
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
    "notes": "Usunięto błędy występujące po zakończeniu odliczania gazu lub samozniszczenia, poprawiono angielski tekst na monitorze ochrony i usunięto zbędne napisy z pustych stron ekwipunku. Każdemu egzemplarzowi tej samej broni można przypisać osobny skrót. Pakiet tekstowy v1.0.18 nadal działa.",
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
        "Zachowaj nazwy plików ZIP. W programie uruchamiającym dodaj text v1.0.18 dla tłumaczeń oraz oba pakiety ui i textures dla 16:9."
      ]
    ],
    "legacy": "Starsza wersja",
    "movement": "W trybie klasycznym lewy drążek i klawisze 8, 5, 4 i 6 na klawiaturze numerycznej pozwalają poruszać się względem ekranu. Krzyżak i WASD zachowują oryginalne sterowanie."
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
    "notes": "Исправлены возможные ошибки при завершении отсчёта до выпуска газа или самоуничтожения, отображение английского текста на мониторе охраны и лишние надписи на пустых страницах инвентаря. Каждому экземпляру одного оружия можно назначить отдельную клавишу. Пакет текстов v1.0.18 по-прежнему подходит.",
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
        "Сохраните имена ZIP. В программе запуска добавьте text v1.0.18 для перевода, а для 16:9 оба пакета ui и textures."
      ]
    ],
    "legacy": "Предыдущая версия",
    "movement": "В классическом режиме левый стик и клавиши 8, 5, 4 и 6 на цифровом блоке задают направление относительно экрана. Крестовина и WASD сохраняют исходное управление относительно персонажа."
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
    "notes": "Виправлено можливі помилки після завершення відліку до випуску газу або самознищення, відображення англомовних опцій на моніторі охорони та зайві написи на порожніх сторінках інвентарю. Кожному екземпляру однакової зброї можна призначити окрему клавішу. Текстовий пакет v1.0.18 залишається сумісним.",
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
        "Збережіть назви ZIP. У програмі запуску додайте text v1.0.18 для перекладу, а для 16:9 обидва пакети ui й textures."
      ]
    ],
    "legacy": "Попередня версія",
    "movement": "У класичному режимі лівий стік і клавіші 8, 5, 4 та 6 цифрового блока задають напрямок руху відносно екрана. Хрестовина й WASD зберігають керування відносно персонажа."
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
    "notes": "Gaz veya kendini imha geri sayımı sona erdiğinde oluşabilen hatalar, güvenlik monitöründeki İngilizce seçeneklerin görünümü ve boş envanter sayfalarındaki fazladan yazılar düzeltildi. Aynı türdeki silahlara ayrı kısayollar atayabilirsiniz. v1.0.18 metin paketini kullanmaya devam edebilirsiniz.",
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
        "ZIP adlarını koruyun. Başlatıcıda çeviri için text v1.0.18, geniş ekran için hem ui hem de textures paketini ekleyin."
      ]
    ],
    "legacy": "Önceki sürüm",
    "movement": "Klasik modda sol çubukla veya sayısal tuş takımındaki 8, 5, 4 ve 6 tuşlarıyla ekrana göre hareket edebilirsiniz. Yön tuşları ve WASD karakterin baktığı yönü temel alır."
  }
};
