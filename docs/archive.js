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
    "notes": "Fixed crashes when upgrading the Glock 17 after opening a locker or hitting zombies in water. Warehouse snapshots and retries now restore inherited enemy sounds. Reloading finds ammo in both extra slots. Hold aim and fire through a normal hit to resume shooting.",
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
        "Keep the original ZIP names. Import text v1.0.89 for translations, or both ui and textures for widescreen, in the launcher."
      ]
    ],
    "movement": "C4 is visible on zombies’ backs again. This update improves scanner lighting, explosions behind glass and music fades when skipping doors. Moving the pointer over another category no longer changes pages while you edit settings. Back up your saves and any custom snapshot folder before updating. Older snapshots still load. Snapshots that carry enemy sounds over from another room use format 3 and require v1.0.99 or later. Typewriter saves are unchanged."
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
    "notes": "修正开柜后改造 Glock 17、攻击水中丧尸时可能退出的问题。仓库读档和死亡重试会恢复继承的敌人音效库。装弹能找到扩容背包最后两格的弹药，普通受击后持续按住举枪和开火即可续射。",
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
        "保留 ZIP 原名，在启动器中补装 text v1.0.89 获取译文和字幕。16:9 需要同时导入 ui 和 textures。"
      ]
    ],
    "movement": "丧尸背部的 C4 重新可见。改进了扫描光、玻璃前后的爆炸层次和跳门时的音乐淡出。在增强设置右栏编辑时，鼠标经过左侧分类不再切页。 升级前请备份存档和自定义快照目录。新版兼容旧快照。继承其他房间敌人音效库的快照使用格式 3，需 v1.0.99 或更高版本读取。打字机存档格式不变。"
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
    "notes": "修正開櫃後改造 Glock 17 或攻擊水中喪屍時可能退出的問題。讀取倉庫快照或重試會恢復繼承的敵人音效。裝彈可用擴充背包最後兩格的彈藥。一般受擊後持續按住瞄準和射擊即可續射。",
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
        "請保留 ZIP 原名。用啟動器補裝 text v1.0.89 取得譯文和字幕，16:9 需同時匯入 ui 與 textures。"
      ]
    ],
    "movement": "恢復喪屍背部的 C4，改善掃描光、玻璃前後的爆炸顯示及跳過開門時的音樂淡出。編輯右欄設定時，滑鼠經過左欄不會切頁。 升級前請備份存檔與自訂快照目錄。新版可讀取舊快照。繼承其他房間敵人音效的快照使用格式 3，需 v1.0.99 以上版本。打字機存檔格式不變。"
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
    "notes": "ロッカーを開けてから Glock 17 を改造したときや水中のゾンビを攻撃したときの強制終了を修正。倉庫でのロードや再挑戦で敵の音声を復元し、拡張した最後の2枠の弾も装填できます。",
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
        "ZIP の元の名前を保ち、ランチャーで翻訳には text v1.0.89、ワイド画面には ui と textures の両方を追加してください。"
      ]
    ],
    "movement": "通常の被弾後も構えと射撃を押し続けると射撃を再開します。背中の C4、スキャナーの光、ガラス越しの爆発、ドア演出を飛ばした際の音楽と設定画面の操作を改善しました。 更新前にセーブと任意の保存先をバックアップしてください。旧スナップショットは読み込めます。別室の敵の音声を引き継ぐ形式 3 のデータには v1.0.99 以降が必要です。"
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
    "notes": "사물함을 연 뒤 Glock 17을 개조하거나 물속 좀비를 공격할 때 발생하는 종료 문제를 수정했습니다. 창고에서 불러오거나 재시도하면 적 효과음이 복원됩니다. 확장한 두 칸의 탄약도 장전됩니다.",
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
        "ZIP 이름은 그대로 두세요. 런처에서 번역용 text v1.0.89를 추가하고 와이드 화면은 ui와 textures를 모두 추가하세요."
      ]
    ],
    "movement": "일반 피격 후 조준과 사격을 계속 누르면 사격을 재개합니다. 등 뒤 C4, 스캔 조명, 유리 너머 폭발, 문 연출을 건너뛸 때의 음악과 설정 조작을 개선했습니다. 업데이트 전 저장 파일과 사용자 지정 폴더를 백업하세요. 이전 스냅샷도 읽을 수 있습니다. 다른 방의 적 효과음을 이어받는 형식 3 스냅샷은 v1.0.99 이상이 필요합니다."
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
    "notes": "أصلحنا توقف اللعبة عند تعديل Glock 17 بعد فتح الخزانة أو إصابة الزومبي في الماء. تعود أصوات الأعداء عند تحميل لقطة المستودع أو إعادة المحاولة. يمكن التلقيم من الخانتين الإضافيتين.",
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
        "احتفظ بأسماء ملفات ZIP. أضف text v1.0.89 للترجمة وحزمتَي ui وtextures معًا للشاشة العريضة من المشغّل."
      ]
    ],
    "movement": "استمر بالضغط على التصويب وإطلاق النار لاستئناف الرمي بعد ضربة عادية. حسّنا ظهور متفجرات C4 وضوء المسح والانفجارات خلف الزجاج وتلاشي الموسيقى عند تخطي الأبواب والتنقل في الإعدادات. انسخ ملفات الحفظ ومجلد اللقطات قبل التحديث. تعمل اللقطات القديمة. اللقطات التي تحتفظ بأصوات الأعداء من غرفة أخرى تستخدم التنسيق 3 وتتطلب الإصدار v1.0.99 أو أحدث."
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
    "notes": "Abstürze beim Aufrüsten der Glock 17 nach dem Öffnen des Spinds und bei Treffern auf Zombies im Wasser wurden behoben. Beim Laden im Lager werden Gegnergeräusche wiederhergestellt. Nachladen nutzt beide Zusatzplätze.",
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
        "Behalte die ZIP-Namen bei. Füge im Launcher text v1.0.89 für Übersetzungen bzw. ui und textures zusammen für Breitbild hinzu."
      ]
    ],
    "movement": "Nach normalen Treffern zum Weiterfeuern Zielen und Feuern gedrückt halten. Verbessert wurden C4, Scannerlicht, Explosionen hinter Glas, Musik beim Überspringen von Türen und die Bedienung der Einstellungen. Vor dem Update Spielstände und eigene Snapshot-Ordner sichern. Alte Snapshots bleiben lesbar. Snapshots mit Gegnergeräuschen aus einem anderen Raum verwenden Format 3 und erfordern v1.0.99 oder neuer."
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
    "notes": "Correction des plantages lors de la modification du Glock 17 après ouverture du casier et des tirs sur les zombies dans l’eau. Les sons ennemis sont restaurés au chargement dans l’entrepôt. Le rechargement utilise les deux cases supplémentaires.",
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
        "Conservez les noms des ZIP. Dans le lanceur, ajoutez text v1.0.89 pour la traduction et les deux packs ui et textures pour le 16:9."
      ]
    ],
    "movement": "Maintenez la visée et le tir pour reprendre le feu après un coup ordinaire. Améliorations du C4, du faisceau, des explosions derrière les vitres, du fondu musical des portes passées et de la navigation dans les options. Sauvegardez vos fichiers et dossiers personnalisés avant la mise à jour. Les anciens instantanés restent lisibles. Ceux qui conservent les sons ennemis d’une autre pièce utilisent le format 3 et exigent la v1.0.99 ou ultérieure."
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
    "notes": "Se corrigieron cierres al mejorar la Glock 17 tras abrir la taquilla y al disparar a zombis en el agua. Al cargar en el almacén se recuperan los sonidos enemigos. La recarga usa las dos casillas extra.",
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
        "Conserva los nombres de los ZIP. Añade text v1.0.89 para traducir el juego y tanto ui como textures para el formato panorámico desde el lanzador."
      ]
    ],
    "movement": "Mantén pulsados apuntar y disparar para reanudar el fuego tras un golpe normal. Mejoras en el C4, el escáner, las explosiones tras el cristal, la música al omitir puertas y la navegación por los ajustes. Haz una copia de tus partidas y de la carpeta de instantáneas. Las antiguas siguen funcionando. Las que conservan sonidos enemigos de otra sala usan el formato 3 y requieren la v1.0.99 o posterior."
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
    "notes": "Se corrigieron cierres al mejorar la Glock 17 después de abrir el casillero y al atacar zombis en el agua. Al cargar en el almacén se restauran los sonidos enemigos. La recarga usa los dos espacios extra.",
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
        "Conserva los nombres de los ZIP. En el iniciador agrega text v1.0.89 para la traducción, y ui junto con textures para la pantalla ancha."
      ]
    ],
    "movement": "Mantén presionados apuntar y disparar para seguir disparando tras un golpe normal. Mejoras en el C4, el escáner, las explosiones detrás del vidrio, la música al saltar puertas y la navegación en ajustes. Respalda tus partidas y la carpeta de capturas de estado. Las anteriores siguen funcionando. Las que guardan sonidos enemigos de otra sala usan el formato 3 y necesitan la v1.0.99 o posterior."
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
    "notes": "Corretti gli arresti durante la modifica della Glock 17 dopo aver aperto l’armadietto e colpendo gli zombi in acqua. Il caricamento nel magazzino ripristina i suoni dei nemici. La ricarica usa i due spazi aggiuntivi.",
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
        "Mantieni i nomi degli ZIP. Nel programma di avvio aggiungi text v1.0.89 per la traduzione e sia ui sia textures per il formato panoramico."
      ]
    ],
    "movement": "Tieni premuti mira e fuoco per riprendere a sparare dopo un colpo normale. Migliorati C4, luce dello scanner, esplosioni dietro i vetri, musica quando si saltano le porte e navigazione nelle opzioni. Fai una copia dei salvataggi e delle cartelle personalizzate. Le vecchie istantanee restano leggibili. Quelle con suoni dei nemici di un’altra stanza usano il formato 3 e richiedono la v1.0.99 o successiva."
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
    "notes": "Corrigimos travamentos ao aprimorar a Glock 17 depois de abrir o armário e ao atingir zumbis na água. Carregar no depósito restaura os sons dos inimigos. A recarga usa os dois espaços extras.",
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
        "Mantenha os nomes dos ZIPs. No inicializador, adicione text v1.0.89 para a tradução e os dois pacotes ui e textures para 16:9."
      ]
    ],
    "movement": "Mantenha a mira e o disparo pressionados para voltar a atirar após um golpe comum. Melhorias no C4, na luz do scanner, nas explosões atrás do vidro, na música ao pular portas e na navegação das opções. Faça backup dos seus dados e das pastas personalizadas. Os estados antigos continuam compatíveis. Os que guardam sons de inimigos de outra sala usam o formato 3 e exigem a v1.0.99 ou posterior."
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
    "notes": "Corrigimos falhas ao melhorar a Glock 17 depois de abrir o cacifo e ao atingir zombies na água. Carregar no armazém repõe os sons dos inimigos. A recarga usa os dois espaços adicionais.",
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
        "Mantém os nomes dos ZIP. No programa de arranque, adiciona text v1.0.89 para a tradução e os pacotes ui e textures para 16:9."
      ]
    ],
    "movement": "Mantém a mira e o disparo premidos para retomar o fogo após um golpe normal. Melhorámos o C4, a luz do scanner, as explosões atrás do vidro, a música ao saltar portas e a navegação nas opções. Faz uma cópia dos dados e das pastas personalizadas. Os estados antigos continuam a funcionar. Os que guardam sons de inimigos de outra sala usam o formato 3 e exigem a v1.0.99 ou posterior."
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
    "notes": "Opraveny pády při úpravě Glocku 17 po otevření skříňky a při zásahu zombie ve vodě. Načtení ve skladu obnoví zvuky nepřátel. Přebíjení využívá obě přidaná místa.",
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
        "Ponechte názvy ZIP beze změn. Ve spouštěči přidejte text v1.0.89 pro překlad a oba balíčky ui a textures pro 16:9."
      ]
    ],
    "movement": "Po běžném zásahu stačí dál držet míření a střelbu. Vylepšili jsme C4, světlo skeneru, výbuchy za sklem, hudbu při přeskočení dveří a ovládání nastavení. Zálohujte uložené pozice a vlastní složky. Starší snímky fungují dál. Snímky se zvuky nepřátel z jiné místnosti používají formát 3 a vyžadují v1.0.99 nebo novější."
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
    "notes": "Usunięto awarie przy ulepszaniu Glocka 17 po otwarciu szafki oraz po trafieniu zombie w wodzie. Wczytanie w magazynie przywraca dźwięki wrogów. Przeładowanie uwzględnia oba dodatkowe miejsca.",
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
        "Zachowaj nazwy plików ZIP. W programie uruchamiającym dodaj text v1.0.89 dla tłumaczeń oraz oba pakiety ui i textures dla 16:9."
      ]
    ],
    "movement": "Po zwykłym trafieniu trzymaj celowanie i strzał, aby wznowić ogień. Poprawiono C4, światło skanera, wybuchy za szybą, muzykę po pominięciu drzwi i obsługę ustawień. Zrób kopię zapisów i własnych folderów. Starsze migawki nadal działają. Migawki z dźwiękami wrogów z innego pomieszczenia używają formatu 3 i wymagają v1.0.99 lub nowszej."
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
    "notes": "Исправлены вылеты при улучшении Glock 17 после открытия шкафчика и при попадании в зомби в воде. При загрузке на складе восстанавливаются звуки врагов. Перезарядка учитывает обе дополнительные ячейки.",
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
        "Сохраните имена ZIP. В программе запуска добавьте text v1.0.89 для перевода, а для 16:9 оба пакета ui и textures."
      ]
    ],
    "movement": "Удерживайте прицел и огонь, чтобы продолжить стрельбу после обычного удара. Улучшены отображение C4, свет сканера, взрывы за стеклом, затухание музыки при пропуске дверей и управление настройками. Сделайте копию сохранений и своих папок. Старые снимки работают. Для снимков формата 3 со звуками врагов из другой комнаты нужна v1.0.99 или новее."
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
    "notes": "Виправлено вильоти під час покращення Glock 17 після відкриття шафки та влучання в зомбі у воді. Завантаження на складі відновлює звуки ворогів. Перезаряджання враховує обидві додаткові комірки.",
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
        "Збережіть назви ZIP. У програмі запуску додайте text v1.0.89 для перекладу, а для 16:9 обидва пакети ui й textures."
      ]
    ],
    "movement": "Утримуйте приціл і вогонь, щоб продовжити стрільбу після звичайного удару. Поліпшено показ C4, світло сканера, вибухи за склом, музику під час пропуску дверей та керування налаштуваннями. Зробіть копію збережень і власних папок. Старі знімки працюють. Знімки формату 3 зі звуками ворогів з іншої кімнати потребують v1.0.99 або новішої версії."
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
    "notes": "Dolabı açtıktan sonra Glock 17 geliştirirken veya sudaki zombilere ateş ederken oluşan çökmeler düzeltildi. Depoda kayıt yükleyince düşman sesleri geri geliyor. Şarjör doldururken iki ek yuva da kullanılıyor.",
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
        "ZIP adlarını koruyun. Başlatıcıda çeviri için text v1.0.89, geniş ekran için hem ui hem de textures paketini ekleyin."
      ]
    ],
    "movement": "Normal darbeden sonra ateşe devam etmek için nişan ve ateş tuşlarını basılı tutun. C4, tarayıcı ışığı, cam arkasındaki patlamalar, kapıları atlarken müzik geçişi ve ayar menüsü iyileştirildi. Kayıtları ve özel klasörleri yedekleyin. Eski kayıtlar açılır. Başka bir odadan düşman sesleri taşıyan biçim 3 anlık kayıtları için v1.0.99 veya üzeri gerekir."
  }
};
