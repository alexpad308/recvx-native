// SPDX-License-Identifier: GPL-3.0-or-later
// RECVX Native · Local save conversion. Format references in this distribution:
// tools/assets/{convert_ps2_native_saves,inspect_ps2_memory_card}.py,
// native/src/versions/ps2/runtime/{save_format,typewriter_menu}.c.
(() => {
  'use strict';
  // Localized game labels from the public Native UI tables.
  const words = {
    "en": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "EASY",
        "2": "VERY EASY",
        "4": "HARD"
      },
      "empty": "EMPTY SLOT",
      "bad": "DAMAGED SAVE",
      "rooms": {
        "1": "Prison: front",
        "108": "Palace: S.Room",
        "311": "T. Facility: RR",
        "500": "Transport: cockpit",
        "604": "Ant. Base: CR",
        "709": "T. Facility: CR",
        "722": "T. Facility: underground",
        "904": "Ant. Base: CR",
        "914": "Ant. Base: SR",
        "4": "Prison: Obs. R",
        "921": "Ant. Base: L",
        "600": "Starting Part 2",
        "724": "Chris's Story",
        "404": "Airport: elevator",
        "804": "Airport: elevator",
        "304": "T. Facility: DR",
        "702": "T. Facility: DR",
        "207": "Residence: SR"
      },
      "copy": [
        "Save converter · PS2 ↔ Native",
        "PS2 → Native",
        "Native → PS2",
        "Choose a PS2 memory card",
        "Choose Native .bin files",
        "Native slots",
        "Download ZIP",
        "Download card copy",
        "Clear",
        "Unsupported file or failed integrity check.",
        "Selected slots",
        "Reading files…"
      ],
      "region": [
        "US",
        "Japan",
        "Europe",
        "Source",
        "Destination",
        "Use the same card",
        "Typewriter saves stay in this browser. Back up your files first.",
        "Include system.bin on first import. Leave it unchecked to keep existing settings and unlocks.",
        "Choose a card with a save from the target edition. Only the downloaded copy changes.",
        "No supported game directory found.",
        "Choose a different target slot for each save.",
        "Allow existing saves or system data to be replaced in the copy",
        "PS2 resets countdowns and changes Hard to Normal.",
        "European saves retain raw time values without frame rate conversion.",
        "Occupied"
      ]
    },
    "zh-CN": {
      "players": [
        "克莱尔",
        "克里斯",
        "史蒂夫"
      ],
      "modes": {
        "0": "普通",
        "1": "简单",
        "2": "非常简单",
        "4": "困难"
      },
      "empty": "空存档位",
      "bad": "存档已损坏",
      "rooms": {
        "1": "监狱：管理室前",
        "108": "公邸：秘书室",
        "311": "训练所：休息室",
        "500": "运输机：驾驶舱",
        "604": "南极基地：所长室",
        "709": "训练所：所长室",
        "722": "训练所：地下墓地",
        "904": "南极基地：所长室",
        "914": "南极基地：配电室",
        "4": "监狱：观察室",
        "921": "南极基地：图书室",
        "600": "第二部分开始",
        "724": "克里斯篇",
        "404": "机场：升降机",
        "804": "机场：升降机",
        "304": "训练所：模型展示室",
        "702": "训练所：模型展示室",
        "207": "宅邸：书房"
      },
      "copy": [
        "存档转换器 · PS2 ↔ Native",
        "PS2 转 Native",
        "Native 转 PS2",
        "选择 PS2 记忆卡镜像",
        "选择 Native 存档（.bin）",
        "Native 存档位",
        "下载 ZIP",
        "下载记忆卡副本",
        "清空选择",
        "文件格式不支持，或完整性校验失败。",
        "已选存档位",
        "正在读取文件…"
      ],
      "region": [
        "美版",
        "日版",
        "欧版",
        "来源",
        "目标",
        "使用同一张卡",
        "打字机存档仅在浏览器本地处理。请先备份。",
        "首次导入请勾选 system.bin。已有该文件时，取消勾选即可保留原设置与解锁记录。",
        "请选择已有目标版本存档的记忆卡。只修改下载的副本。",
        "未找到支持的游戏目录。",
        "目标存档位重复，请重新选择。",
        "允许替换副本中已有的存档或系统数据",
        "转回 PS2 会重置倒计时，困难模式会变为普通。",
        "欧版保留原始计时值，不换算帧率。",
        "已占用"
      ]
    },
    "ja": {
      "players": [
        "クレア",
        "クリス",
        "スティーブ"
      ],
      "modes": {
        "0": "ノーマル",
        "1": "イージー",
        "2": "ベリーイージー",
        "4": "ハード"
      },
      "empty": "空きスロット",
      "bad": "破損したセーブデータ",
      "rooms": {
        "1": "刑務所：正面",
        "108": "公邸：セーブルーム",
        "311": "訓練所：RR",
        "500": "輸送機：操縦室",
        "604": "南極基地：CR",
        "709": "訓練所：CR",
        "722": "訓練所：地下",
        "904": "南極基地：CR",
        "914": "南極基地：SR",
        "4": "刑務所：監視室",
        "921": "南極基地：L",
        "600": "後編開始",
        "724": "クリス編",
        "404": "空港：エレベーター",
        "804": "空港：エレベーター",
        "304": "訓練所：DR",
        "702": "訓練所：DR",
        "207": "屋敷：SR"
      },
      "copy": [
        "セーブデータ変換 · PS2 ↔ Native",
        "PS2 から Native へ",
        "Native から PS2 へ",
        "PS2 メモリーカードのイメージを選択",
        "Native のセーブデータ（.bin）を選択",
        "Native のスロット",
        "ZIP をダウンロード",
        "カードのコピーをダウンロード",
        "選択を解除",
        "未対応の形式か、整合性チェックに失敗しました。",
        "選択中のスロット数",
        "読み込み中…"
      ],
      "region": [
        "北米版",
        "日本版",
        "欧州版",
        "変換元",
        "変換先",
        "同じカードを使う",
        "タイプライターのセーブデータはブラウザー内で処理します。先にバックアップしてください。",
        "初回は system.bin も選択してください。既存の設定と解放状況を残すにはチェックを外してください。",
        "変換先のバージョンでセーブ済みのカードを選んでください。変更はダウンロードするコピーにのみ反映されます。",
        "対応するゲームのフォルダーがありません。",
        "変換先のスロットが重複しています。",
        "コピー内のセーブデータまたはシステムデータの上書きを許可する",
        "PS2 ではカウントダウンがリセットされ、難易度はハードからノーマルに変わります。",
        "欧州版の時間データはフレームレート換算せずに保持します。",
        "使用中"
      ]
    },
    "zh-TW": {
      "players": [
        "克蕾兒",
        "克里斯",
        "史提夫"
      ],
      "modes": {
        "0": "普通",
        "1": "簡單",
        "2": "非常簡單",
        "4": "困難"
      },
      "empty": "空存檔欄位",
      "bad": "存檔已損壞",
      "rooms": {
        "1": "監獄：管理室前",
        "108": "公邸：秘書室",
        "311": "訓練所：休息室",
        "500": "運輸機：駕駛艙",
        "604": "南極基地：所長室",
        "709": "訓練所：所長室",
        "722": "訓練所：地下墓地",
        "904": "南極基地：所長室",
        "914": "南極基地：配電室",
        "4": "監獄：觀察室",
        "921": "南極基地：圖書室",
        "600": "第二部分開始",
        "724": "克里斯篇",
        "404": "機場：升降機",
        "804": "機場：升降機",
        "304": "訓練所：模型展示室",
        "702": "訓練所：模型展示室",
        "207": "宅邸：書房"
      },
      "copy": [
        "存檔轉換工具 · PS2 ↔ Native",
        "PS2 轉 Native",
        "Native 轉 PS2",
        "選擇 PS2 記憶卡映像檔",
        "選擇 Native 存檔（.bin）",
        "Native 存檔欄位",
        "下載 ZIP",
        "下載記憶卡副本",
        "清除選取項目",
        "不支援此檔案格式，或完整性檢查失敗。",
        "已選欄位",
        "正在讀取檔案…"
      ],
      "region": [
        "美版",
        "日版",
        "歐版",
        "來源",
        "目標",
        "使用同一張卡",
        "打字機存檔僅在瀏覽器內處理。請先備份。",
        "首次匯入請勾選 system.bin。若已有此檔案，取消勾選即可保留設定與解鎖紀錄。",
        "請選擇已有目標版本存檔的記憶卡。只會修改下載的副本。",
        "找不到支援的遊戲資料夾。",
        "目標存檔欄位重複，請重新選擇。",
        "允許覆寫副本中既有的存檔或系統資料",
        "轉回 PS2 會重設倒數計時，困難模式會改為普通。",
        "歐版保留原始計時值，不換算影格率。",
        "已使用"
      ]
    },
    "fr": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "FACILE",
        "2": "TRÈS FACILE",
        "4": "DIFFICILE"
      },
      "empty": "EMPLACEMENT VIDE",
      "bad": "SAUVEGARDE ENDOMMAGÉE",
      "rooms": {
        "1": "Prison : entrée",
        "108": "Palais : secrétariat",
        "311": "Centre : salle de repos",
        "500": "Avion : cockpit",
        "604": "Base : bureau du directeur",
        "709": "Centre : direction",
        "722": "Centre : cimetière souterrain",
        "904": "Base : bureau du directeur",
        "914": "Base : salle électrique",
        "4": "Prison : observation",
        "921": "Base : bibliothèque",
        "600": "Début de la 2e partie",
        "724": "Histoire de Chris",
        "404": "Aéroport : ascenseur",
        "804": "Aéroport : ascenseur",
        "304": "Centre : maquettes",
        "702": "Centre : maquettes",
        "207": "Résidence : bureau"
      },
      "copy": [
        "Convertisseur de sauvegardes · PS2 ↔ Native",
        "PS2 vers Native",
        "Native vers PS2",
        "Choisir une carte mémoire PS2",
        "Choisir les fichiers .bin de Native",
        "Emplacements Native",
        "Télécharger le ZIP",
        "Télécharger la copie de la carte",
        "Effacer la sélection",
        "Format non pris en charge ou échec du contrôle d’intégrité.",
        "Emplacements sélectionnés",
        "Lecture des fichiers…"
      ],
      "region": [
        "États-Unis",
        "Japon",
        "Europe",
        "Source",
        "Destination",
        "Utiliser la même carte",
        "Les sauvegardes sur machine à écrire restent dans ce navigateur. Faites une copie de sécurité.",
        "À la première importation, cochez system.bin. Décochez-le pour conserver vos réglages et contenus débloqués.",
        "Choisissez une carte avec une sauvegarde de l’édition cible. Seule la copie téléchargée sera modifiée.",
        "Aucun dossier de jeu compatible.",
        "Choisissez un emplacement différent pour chaque sauvegarde.",
        "Autoriser le remplacement des sauvegardes ou données système dans la copie",
        "Sur PS2, les comptes à rebours sont réinitialisés et le mode Difficile passe en Normal.",
        "Les temps de l’édition européenne sont conservés sans conversion de fréquence.",
        "Occupé"
      ]
    },
    "de": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "LEICHT",
        "2": "SEHR LEICHT",
        "4": "SCHWER"
      },
      "empty": "LEERER PLATZ",
      "bad": "SPIELSTAND BESCHÄDIGT",
      "rooms": {
        "1": "Gefängnis: Eingang",
        "108": "Palast: Sekretariat",
        "311": "Übungsgelände: Ruheraum",
        "500": "Transporter: Cockpit",
        "604": "Polarbasis: Leitung",
        "709": "Übungsgelände: Leitung",
        "722": "Übungsgelände: Gruft",
        "904": "Polarbasis: Leitung",
        "914": "Polarbasis: Schaltraum",
        "4": "Gefängnis: Beobachtung",
        "921": "Polarbasis: Bibliothek",
        "600": "Beginn von Teil 2",
        "724": "Chris’ Geschichte",
        "404": "Flughafen: Aufzug",
        "804": "Flughafen: Aufzug",
        "304": "Übungsgelände: Modellraum",
        "702": "Übungsgelände: Modellraum",
        "207": "Residenz: Arbeitszimmer"
      },
      "copy": [
        "Spielstände umwandeln · PS2 ↔ Native",
        "PS2 zu Native",
        "Native zu PS2",
        "PS2-Speicherkartenabbild wählen",
        "Native-Dateien (.bin) wählen",
        "Native-Speicherplätze",
        "ZIP herunterladen",
        "Kartenkopie herunterladen",
        "Auswahl löschen",
        "Format nicht unterstützt oder Integritätsprüfung fehlgeschlagen.",
        "Gewählte Speicherplätze",
        "Dateien werden gelesen…"
      ],
      "region": [
        "USA",
        "Japan",
        "Europa",
        "Quelle",
        "Ziel",
        "Dieselbe Karte verwenden",
        "Schreibmaschinen-Spielstände bleiben im Browser. Lege zuerst eine Sicherung an.",
        "Wähle beim ersten Import system.bin aus. Ohne Häkchen bleiben Einstellungen und Freischaltungen erhalten.",
        "Wähle eine Karte mit Spielstand der Zielversion. Nur die heruntergeladene Kopie wird geändert.",
        "Kein unterstützter Spielordner gefunden.",
        "Wähle für jeden Spielstand einen anderen Zielplatz.",
        "Vorhandene Spielstände oder Systemdaten in der Kopie überschreiben",
        "Auf PS2 werden Countdowns zurückgesetzt und Schwer wird zu Normal.",
        "Zeitwerte der europäischen Version bleiben ohne Bildratenumrechnung erhalten.",
        "Belegt"
      ]
    },
    "es": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "FÁCIL",
        "2": "MUY FÁCIL",
        "4": "DIFÍCIL"
      },
      "empty": "RANURA VACÍA",
      "bad": "PARTIDA DAÑADA",
      "rooms": {
        "1": "Prisión: entrada",
        "108": "Palacio: secretaría",
        "311": "Centro: sala de descanso",
        "500": "Avión: cabina",
        "604": "Base: despacho del jefe",
        "709": "Centro: despacho del jefe",
        "722": "Centro: cripta",
        "904": "Base: despacho del jefe",
        "914": "Base: sala eléctrica",
        "4": "Prisión: observación",
        "921": "Base: biblioteca",
        "600": "Inicio de la 2.ª parte",
        "724": "Historia de Chris",
        "404": "Aeropuerto: ascensor",
        "804": "Aeropuerto: ascensor",
        "304": "Centro: maquetas",
        "702": "Centro: maquetas",
        "207": "Residencia: estudio"
      },
      "copy": [
        "Conversor de partidas · PS2 ↔ Native",
        "De PS2 a Native",
        "De Native a PS2",
        "Elegir tarjeta de memoria PS2",
        "Elegir archivos .bin de Native",
        "Ranuras de Native",
        "Descargar ZIP",
        "Descargar copia de la tarjeta",
        "Borrar selección",
        "Formato no compatible o error de integridad.",
        "Ranuras seleccionadas",
        "Leyendo archivos…"
      ],
      "region": [
        "EE. UU.",
        "Japón",
        "Europa",
        "Origen",
        "Destino",
        "Usar la misma tarjeta",
        "Las partidas de máquina de escribir se procesan en el navegador. Haz una copia de seguridad.",
        "En la primera importación, marca system.bin. Desmárcalo para conservar los ajustes y el contenido desbloqueado.",
        "Elige una tarjeta con una partida de la edición de destino. Solo se modifica la copia descargada.",
        "No se encontró ninguna carpeta de juego compatible.",
        "Elige una ranura de destino distinta para cada partida.",
        "Permitir sobrescribir partidas o datos del sistema en la copia",
        "En PS2 se reinician las cuentas atrás y la dificultad Difícil pasa a Normal.",
        "La edición europea conserva los tiempos sin ajustar la frecuencia de fotogramas.",
        "Ocupada"
      ]
    },
    "ru": {
      "players": [
        "Клэр",
        "Крис",
        "Стив"
      ],
      "modes": {
        "0": "НОРМАЛЬНО",
        "1": "ЛЕГКО",
        "2": "ОЧЕНЬ ЛЕГКО",
        "4": "СЛОЖНО"
      },
      "empty": "ПУСТО",
      "bad": "ДАННЫЕ ПОВРЕЖДЕНЫ",
      "rooms": {
        "1": "Тюрьма: вход",
        "108": "Дворец: приёмная",
        "311": "Центр: комната отдыха",
        "500": "Самолёт: кабина",
        "604": "База: кабинет начальника",
        "709": "Центр: кабинет начальника",
        "722": "Центр: склеп",
        "904": "База: кабинет начальника",
        "914": "База: электрощитовая",
        "4": "Тюрьма: наблюдательная",
        "921": "База: библиотека",
        "600": "Начало второй части",
        "724": "История Криса",
        "404": "Аэропорт: лифт",
        "804": "Аэропорт: лифт",
        "304": "Центр: зал макетов",
        "702": "Центр: зал макетов",
        "207": "Особняк: кабинет"
      },
      "copy": [
        "Конвертер сохранений · PS2 ↔ Native",
        "Из PS2 в Native",
        "Из Native на PS2",
        "Выбрать образ карты памяти PS2",
        "Выбрать файлы .bin из Native",
        "Ячейки Native",
        "Скачать ZIP",
        "Скачать копию карты",
        "Очистить выбор",
        "Неподдерживаемый формат или ошибка проверки целостности.",
        "Выбрано ячеек",
        "Чтение файлов…"
      ],
      "region": [
        "США",
        "Япония",
        "Европа",
        "Источник",
        "Назначение",
        "Использовать ту же карту",
        "Сохранения с пишущей машинки обрабатываются в браузере. Сначала сделайте резервную копию.",
        "При первом импорте выберите system.bin. Снимите флажок, чтобы сохранить настройки и открытый контент.",
        "Выберите карту с сохранением нужной версии. Меняется только скачанная копия.",
        "Папка поддерживаемой версии не найдена.",
        "Выберите разные ячейки для сохранений.",
        "Разрешить замену сохранений или системных данных в копии",
        "На PS2 таймеры сбрасываются, а высокая сложность меняется на обычную.",
        "Время европейской версии сохраняется без пересчёта частоты кадров.",
        "Занято"
      ]
    },
    "ko": {
      "players": [
        "클레어",
        "크리스",
        "스티브"
      ],
      "modes": {
        "0": "보통",
        "1": "쉬움",
        "2": "매우 쉬움",
        "4": "어려움"
      },
      "empty": "빈 슬롯",
      "bad": "손상된 데이터",
      "rooms": {
        "1": "형무소 관리실 앞",
        "108": "공저 비서실",
        "311": "훈련소 휴게실",
        "500": "수송기 조종실",
        "604": "남극 기지 소장실",
        "709": "훈련소 소장실",
        "722": "훈련소 지하 묘지",
        "904": "남극 기지 소장실",
        "914": "남극 기지 배전실",
        "4": "형무소 감시실",
        "921": "남극 기지 도서실",
        "600": "후반부 시작",
        "724": "크리스 편",
        "404": "공항 승강기",
        "804": "공항 승강기",
        "304": "훈련소 모형 전시실",
        "702": "훈련소 모형 전시실",
        "207": "저택 서재"
      },
      "copy": [
        "저장 데이터 변환 · PS2 ↔ Native",
        "PS2에서 Native로",
        "Native에서 PS2로",
        "PS2 메모리 카드 이미지 선택",
        "Native 저장 파일(.bin) 선택",
        "Native 슬롯",
        "ZIP 다운로드",
        "카드 사본 다운로드",
        "선택 해제",
        "지원하지 않는 형식이거나 무결성 검사에 실패했습니다.",
        "선택한 슬롯 수",
        "파일 읽는 중…"
      ],
      "region": [
        "북미판",
        "일본판",
        "유럽판",
        "원본",
        "대상",
        "같은 카드 사용",
        "타자기 저장 데이터는 브라우저 안에서만 처리합니다. 먼저 백업하세요.",
        "처음 가져올 때는 system.bin을 선택하세요. 기존 설정과 해금 내역을 유지하려면 선택을 해제하세요.",
        "대상 버전의 저장 데이터가 있는 카드를 선택하세요. 다운로드한 사본만 바뀝니다.",
        "지원하는 게임 폴더가 없습니다.",
        "저장 데이터마다 다른 대상 슬롯을 선택하세요.",
        "사본의 기존 저장 데이터 또는 시스템 데이터 덮어쓰기 허용",
        "PS2에서는 카운트다운이 초기화되고 어려움이 보통으로 바뀝니다.",
        "유럽판의 시간 값은 프레임 속도에 따라 변환하지 않고 유지합니다.",
        "사용 중"
      ]
    },
    "it": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMALE",
        "1": "FACILE",
        "2": "MOLTO FACILE",
        "4": "DIFFICILE"
      },
      "empty": "SLOT VUOTO",
      "bad": "DATI DANNEGGIATI",
      "rooms": {
        "1": "Prigione: ingresso",
        "108": "Palazzo: segreteria",
        "311": "Centro: sala relax",
        "500": "Aereo: cabina",
        "604": "Base: direzione",
        "709": "Centro: direzione",
        "722": "Centro: cripta",
        "904": "Base: direzione",
        "914": "Base: quadro elettrico",
        "4": "Prigione: sorveglianza",
        "921": "Base: biblioteca",
        "600": "Inizio seconda parte",
        "724": "Storia di Chris",
        "404": "Aeroporto: ascensore",
        "804": "Aeroporto: ascensore",
        "304": "Centro: sala plastici",
        "702": "Centro: sala plastici",
        "207": "Villa: studio"
      },
      "copy": [
        "Convertitore di salvataggi · PS2 ↔ Native",
        "Da PS2 a Native",
        "Da Native a PS2",
        "Seleziona una memory card PS2",
        "Seleziona i file .bin di Native",
        "Slot di Native",
        "Scarica ZIP",
        "Scarica copia della scheda",
        "Cancella selezione",
        "Formato non supportato o verifica di integrità non riuscita.",
        "Slot selezionati",
        "Lettura dei file…"
      ],
      "region": [
        "USA",
        "Giappone",
        "Europa",
        "Origine",
        "Destinazione",
        "Usa la stessa scheda",
        "I salvataggi alla macchina da scrivere restano nel browser. Fai prima un backup.",
        "Per la prima importazione seleziona system.bin. Deselezionalo per conservare impostazioni e contenuti sbloccati.",
        "Scegli una scheda con un salvataggio dell’edizione di destinazione. Cambia solo la copia scaricata.",
        "Nessuna cartella di gioco compatibile.",
        "Scegli uno slot diverso per ogni salvataggio.",
        "Consenti di sostituire i salvataggi o i dati di sistema nella copia",
        "Su PS2 i conti alla rovescia si azzerano e la difficoltà passa da Difficile a Normale.",
        "I tempi della versione europea restano invariati senza conversione della frequenza dei fotogrammi.",
        "Occupato"
      ]
    },
    "pt-BR": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "FÁCIL",
        "2": "MUITO FÁCIL",
        "4": "DIFÍCIL"
      },
      "empty": "ESPAÇO VAZIO",
      "bad": "DADOS CORROMPIDOS",
      "rooms": {
        "1": "Prisão: entrada",
        "108": "Palácio: secretaria",
        "311": "Centro: sala de descanso",
        "500": "Avião: cabine",
        "604": "Base: diretoria",
        "709": "Centro: diretoria",
        "722": "Centro: cripta",
        "904": "Base: diretoria",
        "914": "Base: sala elétrica",
        "4": "Prisão: vigilância",
        "921": "Base: biblioteca",
        "600": "Início da parte 2",
        "724": "História de Chris",
        "404": "Aeroporto: elevador",
        "804": "Aeroporto: elevador",
        "304": "Centro: maquetes",
        "702": "Centro: maquetes",
        "207": "Mansão: escritório"
      },
      "copy": [
        "Conversor de saves · PS2 ↔ Native",
        "De PS2 para Native",
        "De Native para PS2",
        "Selecionar cartão de memória do PS2",
        "Selecionar arquivos .bin do Native",
        "Espaços do Native",
        "Baixar ZIP",
        "Baixar cópia do cartão",
        "Limpar seleção",
        "Formato incompatível ou falha na verificação de integridade.",
        "Espaços selecionados",
        "Lendo arquivos…"
      ],
      "region": [
        "EUA",
        "Japão",
        "Europa",
        "Origem",
        "Destino",
        "Usar o mesmo cartão",
        "Os saves da máquina de escrever ficam no navegador. Faça um backup antes.",
        "Na primeira importação, marque system.bin. Desmarque para manter as configurações e o conteúdo desbloqueado.",
        "Escolha um cartão com um save da edição de destino. Só a cópia baixada será alterada.",
        "Nenhuma pasta de jogo compatível encontrada.",
        "Escolha um espaço de destino diferente para cada save.",
        "Permitir substituir saves ou dados do sistema na cópia",
        "No PS2, as contagens regressivas reiniciam e a dificuldade passa de Difícil para Normal.",
        "Os tempos da edição europeia são mantidos sem conversão da taxa de quadros.",
        "Ocupado"
      ]
    },
    "pl": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMALNY",
        "1": "ŁATWY",
        "2": "BARDZO ŁATWY",
        "4": "TRUDNY"
      },
      "empty": "PUSTE MIEJSCE",
      "bad": "USZKODZONY ZAPIS",
      "rooms": {
        "1": "Więzienie: wejście",
        "108": "Pałac: sekretariat",
        "311": "Ośrodek: pokój socjalny",
        "500": "Samolot: kokpit",
        "604": "Baza: gabinet szefa",
        "709": "Ośrodek: gabinet szefa",
        "722": "Ośrodek: krypta",
        "904": "Baza: gabinet szefa",
        "914": "Baza: rozdzielnia",
        "4": "Więzienie: dyżurka",
        "921": "Baza: biblioteka",
        "600": "Początek części 2",
        "724": "Historia Chrisa",
        "404": "Lotnisko: winda",
        "804": "Lotnisko: winda",
        "304": "Ośrodek: sala makiet",
        "702": "Ośrodek: sala makiet",
        "207": "Rezydencja: gabinet"
      },
      "copy": [
        "Konwerter zapisów · PS2 ↔ Native",
        "Z PS2 do Native",
        "Z Native na PS2",
        "Wybierz obraz karty pamięci PS2",
        "Wybierz pliki .bin z Native",
        "Miejsca w Native",
        "Pobierz ZIP",
        "Pobierz kopię karty",
        "Wyczyść wybór",
        "Nieobsługiwany format lub błąd integralności pliku.",
        "Wybrane miejsca",
        "Odczytywanie plików…"
      ],
      "region": [
        "USA",
        "Japonia",
        "Europa",
        "Źródło",
        "Cel",
        "Użyj tej samej karty",
        "Zapisy z maszyny do pisania są przetwarzane w przeglądarce. Najpierw utwórz kopię zapasową.",
        "Przy pierwszym imporcie zaznacz system.bin. Odznacz, aby zachować ustawienia i odblokowaną zawartość.",
        "Wybierz kartę z zapisem wersji docelowej. Zmieni się tylko pobrana kopia.",
        "Nie znaleziono obsługiwanego folderu gry.",
        "Wybierz inne miejsce docelowe dla każdego zapisu.",
        "Zezwól na zastąpienie zapisów lub danych systemowych w kopii",
        "Na PS2 odliczanie zaczyna się od nowa, a trudny poziom zmienia się na normalny.",
        "Czas wersji europejskiej pozostaje bez przeliczania liczby klatek na sekundę.",
        "Zajęte"
      ]
    },
    "tr": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "KOLAY",
        "2": "ÇOK KOLAY",
        "4": "ZOR"
      },
      "empty": "BOŞ YUVA",
      "bad": "BOZUK KAYIT",
      "rooms": {
        "1": "Hapishane: giriş",
        "108": "Saray: sekreterlik",
        "311": "Merkez: dinlenme odası",
        "500": "Uçak: kokpit",
        "604": "Üs: müdür odası",
        "709": "Merkez: müdür odası",
        "722": "Merkez: yer altı mezarlığı",
        "904": "Üs: müdür odası",
        "914": "Üs: elektrik odası",
        "4": "Hapishane: gözetim",
        "921": "Üs: kütüphane",
        "600": "2. bölüm başlangıcı",
        "724": "Chris’in hikâyesi",
        "404": "Havalimanı: asansör",
        "804": "Havalimanı: asansör",
        "304": "Merkez: maket odası",
        "702": "Merkez: maket odası",
        "207": "Konak: çalışma odası"
      },
      "copy": [
        "Kayıt dönüştürücü · PS2 ↔ Native",
        "PS2’den Native’e",
        "Native’den PS2’ye",
        "PS2 bellek kartı kalıbını seç",
        "Native .bin dosyalarını seç",
        "Native kayıt yuvaları",
        "ZIP’i indir",
        "Kart kopyasını indir",
        "Seçimi temizle",
        "Biçim desteklenmiyor veya bütünlük denetimi başarısız oldu.",
        "Seçili yuvalar",
        "Dosyalar okunuyor…"
      ],
      "region": [
        "ABD",
        "Japonya",
        "Avrupa",
        "Kaynak",
        "Hedef",
        "Aynı kartı kullan",
        "Daktilo kayıtları tarayıcıda işlenir. Önce yedek alın.",
        "İlk aktarımda system.bin dosyasını seçin. Ayarları ve açılan içerikleri korumak için işareti kaldırın.",
        "Hedef sürüme ait bir kayıt içeren kart seçin. Yalnızca indirilen kopya değişir.",
        "Desteklenen bir oyun klasörü bulunamadı.",
        "Her kayıt için farklı bir hedef yuva seçin.",
        "Kopyadaki kayıtların veya sistem verilerinin üzerine yazılmasına izin ver",
        "PS2’de geri sayımlar sıfırlanır ve Zor modu Normal olur.",
        "Avrupa sürümünün süreleri kare hızı dönüşümü yapılmadan korunur.",
        "Dolu"
      ]
    },
    "uk": {
      "players": [
        "Клер",
        "Кріс",
        "Стів"
      ],
      "modes": {
        "0": "ЗВИЧАЙНО",
        "1": "ЛЕГКО",
        "2": "ДУЖЕ ЛЕГКО",
        "4": "СКЛАДНО"
      },
      "empty": "ПОРОЖНЬО",
      "bad": "ДАНІ ПОШКОДЖЕНО",
      "rooms": {
        "1": "В’язниця: вхід",
        "108": "Палац: приймальня",
        "311": "Центр: кімната відпочинку",
        "500": "Літак: кабіна",
        "604": "База: кабінет директора",
        "709": "Центр: кабінет директора",
        "722": "Центр: склеп",
        "904": "База: кабінет директора",
        "914": "База: електрощитова",
        "4": "В’язниця: наглядова",
        "921": "База: бібліотека",
        "600": "Початок другої частини",
        "724": "Історія Кріса",
        "404": "Аеропорт: ліфт",
        "804": "Аеропорт: ліфт",
        "304": "Центр: зала макетів",
        "702": "Центр: зала макетів",
        "207": "Маєток: кабінет"
      },
      "copy": [
        "Конвертер збережень · PS2 ↔ Native",
        "З PS2 до Native",
        "З Native на PS2",
        "Вибрати образ карти пам’яті PS2",
        "Вибрати файли .bin з Native",
        "Комірки Native",
        "Завантажити ZIP",
        "Завантажити копію карти",
        "Очистити вибір",
        "Непідтримуваний формат або помилка перевірки цілісності.",
        "Вибрано комірок",
        "Читання файлів…"
      ],
      "region": [
        "США",
        "Японія",
        "Європа",
        "Джерело",
        "Призначення",
        "Використати ту саму картку",
        "Збереження з друкарської машинки обробляються в браузері. Спочатку створіть резервну копію.",
        "Під час першого імпорту виберіть system.bin. Зніміть позначку, щоб зберегти налаштування й відкритий вміст.",
        "Виберіть картку зі збереженням цільової версії. Зміниться лише завантажена копія.",
        "Папки підтримуваної гри не знайдено.",
        "Виберіть різні комірки для збережень.",
        "Дозволити заміну збережень або системних даних у копії",
        "На PS2 відлік починається заново, а складність змінюється з високої на звичайну.",
        "Час європейської версії зберігається без перерахунку частоти кадрів.",
        "Зайнято"
      ]
    },
    "es-419": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "FÁCIL",
        "2": "MUY FÁCIL",
        "4": "DIFÍCIL"
      },
      "empty": "ESPACIO VACÍO",
      "bad": "DATOS DAÑADOS",
      "rooms": {
        "1": "Prisión: entrada",
        "108": "Palacio: secretaría",
        "311": "Centro: sala de descanso",
        "500": "Avión: cabina",
        "604": "Base: oficina del director",
        "709": "Centro: dirección",
        "722": "Centro: cripta",
        "904": "Base: oficina del director",
        "914": "Base: sala eléctrica",
        "4": "Prisión: vigilancia",
        "921": "Base: biblioteca",
        "600": "Inicio de la parte 2",
        "724": "Historia de Chris",
        "404": "Aeropuerto: elevador",
        "804": "Aeropuerto: elevador",
        "304": "Centro: sala de maquetas",
        "702": "Centro: sala de maquetas",
        "207": "Mansión: estudio"
      },
      "copy": [
        "Conversor de partidas · PS2 ↔ Native",
        "De PS2 a Native",
        "De Native a PS2",
        "Seleccionar tarjeta de memoria de PS2",
        "Seleccionar archivos .bin de Native",
        "Espacios de Native",
        "Descargar ZIP",
        "Descargar copia de la tarjeta",
        "Borrar selección",
        "Formato no compatible o error de integridad.",
        "Espacios seleccionados",
        "Leyendo archivos…"
      ],
      "region": [
        "EE. UU.",
        "Japón",
        "Europa",
        "Origen",
        "Destino",
        "Usar la misma tarjeta",
        "Las partidas de máquina de escribir se procesan en el navegador. Haz un respaldo primero.",
        "Al importar por primera vez, marca system.bin. Desmárcalo para conservar tu configuración y lo que desbloqueaste.",
        "Elige una tarjeta con una partida de la edición de destino. Solo se modifica la copia descargada.",
        "No se encontró una carpeta de juego compatible.",
        "Elige un espacio de destino diferente para cada partida.",
        "Permitir reemplazar partidas o datos del sistema en la copia",
        "En PS2 se reinician las cuentas regresivas y la dificultad Difícil pasa a Normal.",
        "La edición europea conserva los tiempos sin ajustar la tasa de cuadros.",
        "Ocupado"
      ]
    },
    "pt-PT": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMAL",
        "1": "FÁCIL",
        "2": "MUITO FÁCIL",
        "4": "DIFÍCIL"
      },
      "empty": "ESPAÇO VAZIO",
      "bad": "DADOS DANIFICADOS",
      "rooms": {
        "1": "Prisão: entrada",
        "108": "Palácio: secretaria",
        "311": "Centro: sala de descanso",
        "500": "Avião: cabina",
        "604": "Base: direção",
        "709": "Centro: direção",
        "722": "Centro: cripta",
        "904": "Base: direção",
        "914": "Base: quadro elétrico",
        "4": "Prisão: vigilância",
        "921": "Base: biblioteca",
        "600": "Início da parte 2",
        "724": "História do Chris",
        "404": "Aeroporto: elevador",
        "804": "Aeroporto: elevador",
        "304": "Centro: maquetas",
        "702": "Centro: maquetas",
        "207": "Mansão: escritório"
      },
      "copy": [
        "Conversor de gravações · PS2 ↔ Native",
        "Da PS2 para o Native",
        "Do Native para a PS2",
        "Escolher cartão de memória da PS2",
        "Escolher ficheiros .bin do Native",
        "Espaços do Native",
        "Transferir ZIP",
        "Transferir cópia do cartão",
        "Limpar seleção",
        "Formato não suportado ou falha na verificação de integridade.",
        "Espaços selecionados",
        "A ler ficheiros…"
      ],
      "region": [
        "EUA",
        "Japão",
        "Europa",
        "Origem",
        "Destino",
        "Usar o mesmo cartão",
        "As gravações da máquina de escrever são processadas no navegador. Faz uma cópia de segurança.",
        "Na primeira importação, seleciona system.bin. Desmarca para manteres as definições e os conteúdos desbloqueados.",
        "Escolhe um cartão com uma gravação da edição de destino. Só a cópia transferida será alterada.",
        "Não foi encontrada uma pasta de jogo compatível.",
        "Escolhe uma posição diferente para cada gravação.",
        "Permitir substituir gravações ou dados do sistema na cópia",
        "Na PS2, as contagens decrescentes reiniciam e a dificuldade passa de Difícil para Normal.",
        "Os tempos da edição europeia são mantidos sem conversão da taxa de fotogramas.",
        "Ocupada"
      ]
    },
    "cs": {
      "players": [
        "Claire",
        "Chris",
        "Steve"
      ],
      "modes": {
        "0": "NORMÁLNÍ",
        "1": "LEHKÁ",
        "2": "VELMI LEHKÁ",
        "4": "TĚŽKÁ"
      },
      "empty": "VOLNÁ POZICE",
      "bad": "POŠKOZENÁ DATA",
      "rooms": {
        "1": "Věznice: vchod",
        "108": "Palác: sekretariát",
        "311": "Středisko: odpočívárna",
        "500": "Letoun: kokpit",
        "604": "Základna: ředitelna",
        "709": "Středisko: ředitelna",
        "722": "Středisko: krypta",
        "904": "Základna: ředitelna",
        "914": "Základna: rozvodna",
        "4": "Věznice: dozorna",
        "921": "Základna: knihovna",
        "600": "Začátek druhé části",
        "724": "Chrisův příběh",
        "404": "Letiště: výtah",
        "804": "Letiště: výtah",
        "304": "Středisko: modely",
        "702": "Středisko: modely",
        "207": "Sídlo: pracovna"
      },
      "copy": [
        "Převod uložených pozic · PS2 ↔ Native",
        "Z PS2 do Native",
        "Z Native na PS2",
        "Vybrat obraz paměťové karty PS2",
        "Vybrat soubory .bin z Native",
        "Pozice v Native",
        "Stáhnout ZIP",
        "Stáhnout kopii karty",
        "Zrušit výběr",
        "Nepodporovaný formát nebo chyba při kontrole integrity.",
        "Vybrané pozice",
        "Načítání souborů…"
      ],
      "region": [
        "USA",
        "Japonsko",
        "Evropa",
        "Zdroj",
        "Cíl",
        "Použít stejnou kartu",
        "Pozice z psacího stroje se zpracují v prohlížeči. Nejdřív si je zazálohuj.",
        "Při prvním importu zaškrtni system.bin. Bez zaškrtnutí zachováš nastavení i odemčený obsah.",
        "Vyber kartu s uloženou pozicí cílové verze. Změní se jen stažená kopie.",
        "Složka podporované hry nebyla nalezena.",
        "Pro každou pozici vyber jiné cílové místo.",
        "Povolit přepsání pozic nebo systémových dat v kopii",
        "Na PS2 začne odpočet znovu a obtížnost se změní z těžké na normální.",
        "Časy evropské verze se zachovají bez přepočtu snímkové frekvence.",
        "Obsazeno"
      ]
    },
    "ar": {
      "players": [
        "كلير",
        "كريس",
        "ستيف"
      ],
      "modes": {
        "0": "عادي",
        "1": "سهل",
        "2": "سهل جدًا",
        "4": "صعب"
      },
      "empty": "خانة فارغة",
      "bad": "بيانات تالفة",
      "rooms": {
        "1": "السجن: المدخل",
        "108": "القصر: مكتب السكرتير",
        "311": "المركز: الاستراحة",
        "500": "الطائرة: قمرة القيادة",
        "604": "القاعدة: مكتب المدير",
        "709": "المركز: مكتب المدير",
        "722": "المركز: السرداب",
        "904": "القاعدة: مكتب المدير",
        "914": "القاعدة: غرفة الكهرباء",
        "4": "السجن: غرفة المراقبة",
        "921": "القاعدة: المكتبة",
        "600": "بداية الجزء الثاني",
        "724": "قصة كريس",
        "404": "المطار: المصعد",
        "804": "المطار: المصعد",
        "304": "المركز: قاعة المجسمات",
        "702": "المركز: قاعة المجسمات",
        "207": "القصر الخاص: المكتب"
      },
      "copy": [
        "تحويل ملفات الحفظ · PS2 ↔ Native",
        "من PS2 إلى Native",
        "من Native إلى PS2",
        "اختر صورة بطاقة ذاكرة PS2",
        "اختر ملفات ‎.bin من Native",
        "خانات Native",
        "تنزيل ملف ZIP",
        "تنزيل نسخة من البطاقة",
        "مسح التحديد",
        "تنسيق غير مدعوم أو تعذر التحقق من سلامة الملف.",
        "الخانات المحددة",
        "جارٍ قراءة الملفات…"
      ],
      "region": [
        "أمريكا الشمالية",
        "اليابان",
        "أوروبا",
        "المصدر",
        "الوجهة",
        "استخدام البطاقة نفسها",
        "تُعالج ملفات حفظ الآلة الكاتبة داخل المتصفح فقط. أنشئ نسخة احتياطية أولًا.",
        "اختر system.bin عند الاستيراد للمرة الأولى. ألغِ تحديده للاحتفاظ بالإعدادات والمحتوى المفتوح.",
        "اختر بطاقة فيها ملف حفظ للإصدار المطلوب. لن يتغير سوى النسخة التي تنزّلها.",
        "لم يُعثر على مجلد لعبة مدعوم.",
        "اختر خانة مختلفة لكل ملف حفظ.",
        "السماح باستبدال ملفات الحفظ أو بيانات النظام في النسخة",
        "على PS2 يبدأ العد التنازلي من جديد وتتحول الصعوبة من صعبة إلى عادية.",
        "تُحفظ قيم الوقت للإصدار الأوروبي دون تحويل معدل الإطارات.",
        "مستخدمة"
      ]
    }
  };

  function localSave(dict) {
    'use strict';
    const SLOT_SIZE = 0x838, CONFIG_SIZE = 0x34, HEADER = 32;
    const regions = ['BASLUS-20184', 'BISLPM-65022', 'BESLES-50306'];
    const SYSTEM = 'system.bin', CARD_MAX = 65536 * 1056;
    const pad = n => String(n).padStart(2, '0');
    const filename = n => n === -1 ? SYSTEM : 'slot' + pad(n) + '.bin';
    const title = (game, n) => n === -1 ? game : 'SAVEDATA-' + pad(n);
    const bytes = s => new TextEncoder().encode(s);
    const view = b => new DataView(b.buffer, b.byteOffset, b.length);
    const get = (b, at) => view(b).getUint32(at, true);
    const put = (b, at, value) => view(b).setUint32(at, value, true);
    const word = (b, at, value) => view(b).setUint16(at, value, true);
    const check = (ok, message = 'bad') => { if (!ok) throw Error(message); };
    const sum = b => b.subarray(0, -4).reduce((s, x) => s + x, 0);
    function crc32(b) {
      let crc = -1;
      for (const v of b) {
        crc ^= v;
        for (let i = 0; i < 8; ++i) crc = (crc >>> 1) ^ (-(crc & 1) & 0xedb88320);
      }
      return ~crc >>> 0;
    }

    function inspect(payload, system) {
      check(payload.length === (system ? CONFIG_SIZE : SLOT_SIZE));
      check(sum(payload) === get(payload, payload.length - 4));
      if (system) {
        check(get(payload, 8) <= 1 && payload[12] < 3 && payload[15] <= 1);
        check(Math.abs(view(payload).getInt8(13)) <= 10 && Math.abs(view(payload).getInt8(14)) <= 10);
        return {payload};
      }
      if (!payload.some(Boolean)) return {empty: true, payload};
      const p = payload, count = get(p, 4), player = p[8], stage = p[9], room = p[10];
      check(get(p, 0) === 10 && count <= 99 && player < 4 && stage <= 9 && room <= 99);
      check(count || (stage === 6 && !room && !p[11] && !p[12]));
      check(p[12] <= 31 && p[0x814 + player] < 30);
      for (let i = 0x804; i < 0x810; i += 4) check(Number.isFinite(view(p).getFloat32(i, true)));
      const tag = get(p, 16), timed = (tag >>> 24) === 0x4e;
      const mode = timed ? tag & 15 : tag;
      check([0, 1, 2, 4].includes(mode));
      if (timed) {
        const id = (tag >>> 22) & 3, spoken = (tag >>> 18) & 15;
        const left = ((tag >>> 4) & 0x3fff) * 2;
        check(id && (get(p, 28) & [0, 0x04000000, 0x10000000, 0x02000000][id]));
        check(left <= (id === 1 ? 2700 : 18000));
        check(!spoken || (id === 3 && spoken <= 11 && left <= (spoken === 1 ? 900 : 720 - 60 * spoken)));
      }
      const seconds = Math.floor(get(p, 0x824) / 60);
      const clock = [Math.floor(seconds / 3600), Math.floor(seconds / 60) % 60, seconds % 60].map(pad).join(':');
      return {payload, player, mode, count, clock, room: stage * 100 + room,
        roomId: 'RM' + stage + pad(room) + p[11]};
    }

    function pack(payload, index) {
      const b = new Uint8Array(HEADER + payload.length);
      b.set(bytes('RECVXSV\0'));
      [1, index < 0 ? 1 : 2, Math.max(index, 0), payload.length, sum(payload), crc32(payload)]
        .forEach((x, i) => put(b, 8 + 4 * i, x));
      b.set(payload, HEADER);
      return b;
    }

    function unpack(b, name) {
      const match = /^slot([012][0-9])\.bin$/i.exec(name);
      check(match || name.toLowerCase() === SYSTEM);
      const index = match ? Number(match[1]) : -1, system = index < 0;
      check(b.length === HEADER + (system ? CONFIG_SIZE : SLOT_SIZE));
      check(bytes('RECVXSV\0').every((v, i) => b[i] === v));
      check(get(b, 8) === 1 && get(b, 12) === (system ? 1 : 2));
      // The game allows relocating a valid slot by renaming its .bin file.
      check(get(b, 16) < (system ? 1 : 30));
      const payload = b.slice(HEADER);
      check(get(b, 20) === payload.length && get(b, 24) === sum(payload) && get(b, 28) === crc32(payload));
      return {index, ...inspect(payload, system), original: b};
    }

    // Resolve logical addresses via the superblock, preserving all 16 spare
    // bytes of every untouched raw page. Walk active allocations once to reject
    // cycles, shared clusters, truncated chains and invalid directory sizes.
    function readCard(source) {
      check(source.length >= 1024 && source.length <= CARD_MAX);
      check(bytes('Sony PS2 Memory Card Format').every((v, i) => source[i] === v));
      const total = get(source, 0x30), offset = get(source, 0x34), limit = get(source, 0x38);
      const root = get(source, 0x3c);
      const stride = source.length / (total * 2);
      check([512, 528].includes(stride) && total <= 65536);
      check(get(source, 0x28) === 0x00020200 && offset > 0 && root < limit && offset + limit <= total);
      const used = new Set([0]);
      const physical = n => {
        check(n < total);
        const a = n * 2 * stride;
        if (stride === 512) return source.subarray(a, a + 1024);
        const b = new Uint8Array(1024);
        b.set(source.subarray(a, a + 512));
        b.set(source.subarray(a + stride, a + stride + 512), 512);
        return b;
      };
      function claim(n) {
        check(!used.has(n));
        used.add(n);
        return physical(n);
      }
      const fats = [];
      for (let i = 0; i * 256 < limit; ++i) {
        const it = get(source, 0x50 + (i >>> 8) * 4);
        if (!(i % 256)) claim(it);
        fats.push(claim(get(physical(it), 4 * (i % 256))));
      }
      function chain(n, size, dir) {
        const blocks = [];
        while (n !== 0x7fffffff) {
          check(n < limit);
          claim(n + offset);
          blocks.push(n + offset);
          const next = get(fats[n >>> 8], 4 * (n % 256));
          check(next & 0x80000000);
          n = next & 0x7fffffff;
        }
        check(dir ? blocks.length * 2 >= size : blocks.length === Math.ceil(size / 1024));
        return blocks;
      }
      const folders = new Map();
      const dirs = [{start: root, count: get(physical(root + offset), 4), top: true}];
      while (dirs.length) {
        const {start, count, top, target} = dirs.pop();
        check(count >= 2 && count <= limit * 2);
        const blocks = chain(start, count, true);
        for (let i = 0; i < count; ++i) {
          const b = physical(blocks[i >>> 1]).subarray(i % 2 * 512);
          const flags = view(b).getUint16(0, true);
          if (!(flags & 0x8000) || flags === 0xffff) continue;
          const name = String.fromCharCode(...b.subarray(64, 96)).split('\0')[0];
          if (name === '.' || name === '..') continue;
          const length = get(b, 4), first = get(b, 16);
          if (flags & 0x20) {
            let folder;
            if (top && regions.includes(name)) {
              check(!folders.has(name));
              folder = new Map();
              folders.set(name, folder);
            }
            dirs.push({start: first, count: length, target: folder});
          } else {
            const nodes = length ? chain(first, length, false) : [];
            if (target) {
              check(!target.has(name));
              target.set(name, {nodes, length});
            }
          }
        }
      }
      check(folders.size, 'missing');
      // An invalid regional save must never substitute for a different region.
      const games = new Map();
      for (const [game, files] of folders) {
        try {
          games.set(game, readGame(game, files, physical));
        } catch {
          games.set(game, null);
        }
      }
      check([...games.values()].some(Boolean));
      return {games, stride, source};
    }

    function readGame(game, files, physical) {
      const entries = [];
      for (let index = -1; index < 15; ++index) {
        const entry = files.get(title(game, index));
        check(entry && entry.length === (index < 0 ? CONFIG_SIZE : SLOT_SIZE));
        const payload = new Uint8Array(entry.length);
        const pages = [];
        entry.nodes.forEach((node, i) => {
          const len = Math.min(1024, payload.length - i * 1024);
          payload.set(physical(node).subarray(0, len), i * 1024);
          pages.push(node * 2);
          if (len > 512) pages.push(node * 2 + 1);
        });
        try {
          const info = inspect(payload, index < 0);
          if (index >= 0) check(get(payload, 16) <= 2);
          entries.push({index, pages, ...info});
        } catch {
          check(index >= 0);
          entries.push({index, pages, damaged: true});
        }
      }
      return entries;
    }

    // PS2 spare-area Hamming code, same parity masks as the desktop tool.
    function pageECC(block) {
      let c = 0x77, lo = 0x7f, hi = 0x7f;
      const masks = [7, 0x16, 0x25, 0x34, 0x43, 0x52, 0x61, 0x70];
      block.forEach((x, i) => {
        let odd = 0;
        for (let b = 0; b < 8; ++b) if (x & (1 << b)) { c ^= masks[b]; odd ^= 1; }
        if (odd) { lo ^= ~i & 127; hi ^= i; }
      });
      return [c, lo, hi];
    }

    function copyCard(card, game, selected) {
      const targets = card.games.get(game);
      check(targets && selected.length);
      const out = card.source.slice(), writes = new Map();
      for (const {entry, index} of selected) {
        check(Number.isInteger(index) && index >= -1 && index < 15);
        check((entry.index < 0) === (index < 0));
        check(!writes.has(index) && !entry.damaged && !entry.empty);
        check(!targets[index + 1].damaged);
        const payload = entry.payload.slice();
        if (index >= 0) {
          put(payload, 16, entry.mode === 4 ? 0 : entry.mode);
          put(payload, payload.length - 4, sum(payload));
        }
        writes.set(index, payload);
        targets[index + 1].pages.forEach((page, k) => {
          const pos = page * card.stride;
          out.set(payload.subarray(k * 512, k * 512 + 512), pos);
          if (card.stride === 528) for (let b = 0; b < 4; ++b) {
            const start = pos + b * 128;
            out.set(pageECC(out.subarray(start, start + 128)), pos + 512 + b * 3);
          }
        });
      }
      const verified = readCard(out).games.get(game);
      check(verified);
      for (const [index, payload] of writes) {
        const read = verified[index + 1].payload;
        check(read && read.every((v, i) => payload[i] === v));
      }
      return out;
    }

    function makeZip(selected, backup) {
      const seen = new Set();
      check(selected.length);
      const files = selected.map(({entry, index}) => {
        check(!entry.damaged && !entry.empty && !seen.has(index));
        check(Number.isInteger(index) && index >= -1 && index < 30);
        check((entry.index < 0) === (index < 0));
        seen.add(index);
        const data = backup ? entry.original : pack(entry.payload, index);
        const name = filename(index);
        check(unpack(data, name).index === index);
        return [name, data];
      });
      return archive(files);
    }

    // STORE-only archive. All paths are fixed names from filename(), never
    // arbitrary input paths. Keep the files in the same folder as system.bin.
    function archive(files) {
      const contents = [], index = [];
      let offset = 0, size = 0;
      for (const [name, b] of files) {
        const header = new Uint8Array(30 + name.length), record = new Uint8Array(46 + name.length);
        put(header, 0, 0x04034b50);
        word(header, 4, 20);
        word(header, 12, 33);
        put(header, 14, crc32(b));
        put(header, 18, b.length);
        put(header, 22, b.length);
        word(header, 26, name.length);
        header.set(bytes(name), 30);
        put(record, 0, 0x02014b50);
        word(record, 4, 20);
        record.set(header.subarray(4, 30), 6);
        put(record, 42, offset);
        record.set(bytes(name), 46);
        contents.push(header, b);
        index.push(record);
        offset += header.length + b.length;
        size += record.length;
      }
      const end = new Uint8Array(22);
      put(end, 0, 0x06054b50);
      word(end, 8, files.length);
      word(end, 10, files.length);
      put(end, 12, size);
      put(end, 16, offset);
      return new Blob([...contents, ...index, end], {type: 'application/zip'});
    }

    // Keep local-file inputs out of forms and analytics. Export only on explicit action.
    const create = (tag, content, cls) => {
      const node = document.createElement(tag);
      if (content) node.textContent = content;
      if (cls) node.className = cls;
      return node;
    };
    function download(blob, name) {
      const link = document.createElement('a');
      link.download = name;
      link.href = URL.createObjectURL(blob);
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 30000);
    }

    const [, forward, reverse, chooseCard, chooseBin, slotsLabel, zip, copy, clear, bad, selected, loading] = dict.copy;
    const [us, jp, eu, sourceLabel, targetLabel, sameLabel, intro, firstImport, cardHint,
      missing, conflict, overwrite, resetNote, palNote, occupied] = dict.region;
    const names = [us, jp, eu];
    const panel = create('main', '', 'save-tool');
    document.body.replaceChildren(panel);
    function add(parent, tag, text = '', cls = '') {
      const el = create(tag, text, cls);
      parent.append(el);
      return el;
    }
    function button(parent, text, action) {
      const b = add(parent, 'button', text);
      b.type = 'button';
      b.onclick = action;
      return b;
    }
    function select(parent, label) {
      const s = add(parent, 'select');
      s.setAttribute('aria-label', label);
      return s;
    }
    function tick(parent) {
      const input = add(parent, 'input');
      input.type = 'checkbox';
      return input;
    }
    const tabs = add(panel, 'div', '', 'st-row');
    const buttons = [forward, reverse, 'PS2 → PS2', 'Native → ZIP'].map((text, i) =>
      button(tabs, text, () => {
        if (busy || route === i) return;
        route = i;
        redraw();
      }));
    add(panel, 'p', intro + ' · ' + names.join(' / '));
    const columns = add(panel, 'div', '', 'st-pair');
    const from = add(columns, 'section');
    add(from, 'strong', sourceLabel);
    const to = add(columns, 'section');
    add(to, 'strong', targetLabel);
    const sameLine = add(to, 'label', '', 'st-check');
    const same = tick(sameLine);
    add(sameLine, 'span', sameLabel);
    same.onchange = () => {
      setRegions(dest, targetCard());
      redraw('', true);
    };
    const source = picker(from, chooseCard);
    const native = picker(from, chooseBin, true);
    const dest = picker(to, chooseCard);
    const bank = select(to, slotsLabel);
    for (const range of ['slot00.bin – slot14.bin', 'slot15.bin – slot29.bin']) bank.add(new Option(range));
    bank.onchange = () => {
      for (const {entry, slot} of rows) if (slot) slot.value = String(entry.index + 15 * bank.selectedIndex);
      update();
    };
    const help = add(panel, 'p');
    const warning = add(panel, 'p', '', 'st-notice');
    const legend = add(panel, 'p', '', 'st-legend');
    const choices = add(panel, 'div', '', 'st-files');
    const confirmLine = add(panel, 'label', '', 'st-check st-notice');
    const allow = tick(confirmLine);
    add(confirmLine, 'span', overwrite);
    allow.onchange = () => update(false);
    const notice = add(panel, 'p', '', 'st-notice');
    notice.setAttribute('role', 'status');
    const actions = add(panel, 'div', '', 'st-row');
    const submit = button(actions, zip, exportSelected);
    button(actions, clear, () => {
      revision++;
      busy = false;
      for (const p of [source, native, dest]) {
        p.data = null;
        p.status.textContent = '';
        p.input.value = '';
        if (p.region) setRegions(p, null);
      }
      same.checked = false;
      bank.selectedIndex = 0;
      redraw();
    });

    let route = 0, busy = false, revision = 0, rows = [];
    const fromPS2 = () => route === 0 || route === 2;
    const toPS2 = () => route === 1 || route === 2;
    const targetCard = () => route === 2 && same.checked ? source.data : dest.data;
    const targetEntries = () => targetCard()?.games.get(dest.region.value);
    function setRegions(p, card) {
      const s = p.region;
      s.replaceChildren();
      s.hidden = !card;
      if (!card) return;
      if (card.games.size > 1) s.add(new Option('— ' + (p === source ? sourceLabel : targetLabel) + ' —', ''));
      for (const [id, entries] of card.games) {
        const count = entries?.filter(e => e.index >= 0 && !e.empty && !e.damaged).length;
        const label = names[regions.indexOf(id)] + ' · ' + id + ' · ' + (entries ? count + '/15' : bad);
        const option = new Option(label, id);
        option.disabled = !entries;
        s.add(option);
      }
      s.selectedIndex = 0;
    }

    function picker(parent, text, isNative = false) {
      const area = add(parent, 'div', '', 'st-pick');
      const input = add(area, 'input');
      input.type = 'file';
      input.hidden = true;
      input.accept = isNative ? '.bin' : '.ps2,.bin,.mc2,.mcd';
      input.multiple = isNative;
      const pick = button(area, text, () => input.click());
      const status = add(area, 'bdi');
      const region = isNative ? null : select(parent, parent === from ? sourceLabel : targetLabel);
      const p = {area, input, pick, status, region, data: null};
      if (region) region.onchange = () => redraw('', p === dest);
      input.onchange = async () => {
        const files = Array.from(input.files);
        input.value = '';
        if (!files.length || busy) return;
        const token = ++revision;
        busy = true;
        p.data = null;
        status.textContent = '';
        if (region) setRegions(p, null);
        redraw(loading, p === dest);
        let message = '';
        try {
          let result;
          if (isNative) {
            check(files.length <= 31 && files.every(f => [HEADER + CONFIG_SIZE, HEADER + SLOT_SIZE].includes(f.size)));
            result = await Promise.all(files.map(async f => unpack(new Uint8Array(await f.arrayBuffer()), f.name)));
            check(new Set(result.map(e => e.index)).size === result.length);
            result.sort((a, b) => a.index - b.index);
          } else {
            check(files.length === 1 && files[0].size <= CARD_MAX);
            result = readCard(new Uint8Array(await files[0].arrayBuffer()));
          }
          if (token !== revision) return;
          p.data = result;
          status.textContent = '✓ ' + (files.length === 1 ? files[0].name : files.length);
          if (region) setRegions(p, result);
        } catch (error) {
          message = error.message === 'missing' ? missing : bad;
        }
        if (token !== revision) return;
        if (p === source && route === 2 && same.checked) setRegions(dest, targetCard());
        busy = false;
        redraw(message, p === dest);
      };
      return p;
    }

    function description(e) {
      if (e.damaged) return dict.bad;
      if (e.empty) return dict.empty;
      if (e.index < 0) return SYSTEM;
      // PAL time units are not inferred from the video standard.
      const showClock = !fromPS2() || source.region.value !== regions[2];
      return [dict.players[e.player], dict.rooms[e.room], e.roomId, dict.modes[e.mode], showClock && e.clock]
        .filter(Boolean).join(' · ');
    }
    function redraw(message = '', keepSelection = false) {
      const previous = new Map();
      if (keepSelection) {
        for (const {entry, box, slot} of rows) previous.set(entry, {checked: box.checked, slot: slot?.selectedIndex});
      }
      buttons.forEach((b, i) => {
        b.disabled = busy;
        b.setAttribute('aria-pressed', String(route === i));
      });
      for (const p of [source, native, dest]) p.pick.disabled = busy;
      source.area.hidden = !fromPS2();
      native.area.hidden = fromPS2();
      source.region.hidden = !fromPS2() || !source.data;
      source.region.disabled = dest.region.disabled = same.disabled = bank.disabled = busy;
      to.hidden = route === 3;
      bank.hidden = route !== 0;
      sameLine.hidden = route !== 2;
      dest.area.hidden = !toPS2() || (route === 2 && same.checked);
      const card = targetCard();
      if (dest.shown !== card) setRegions(dest, card);
      dest.shown = card;
      dest.region.hidden = !toPS2() || !card;
      help.textContent = route === 0 ? firstImport : toPS2() ? cardHint : '';
      const pal = (fromPS2() && source.region.value === regions[2]) || (toPS2() && dest.region.value === regions[2]);
      warning.textContent = [route === 1 && resetNote, pal && palNote].filter(Boolean).join(' ');
      const inputs = fromPS2() ? source.data?.games.get(source.region.value) : native.data;
      const outputs = toPS2() ? targetEntries() : null;
      choices.replaceChildren();
      rows = [];
      for (const entry of inputs || []) {
        const index = entry.index;
        const system = index < 0;
        const row = add(choices, 'div', '', 'st-map');
        const label = add(row, 'label');
        const box = tick(label);
        box.disabled = busy || !!(entry.empty || entry.damaged);
        const prior = previous.get(entry);
        box.checked = !(entry.empty || entry.damaged) && (prior ? prior.checked : (!system || route === 3));
        box.onchange = () => update();
        const name = fromPS2() ? title(source.region.value, index) : filename(index);
        add(label, 'bdi', name).dir = 'ltr';
        const detail = add(label, 'span', system ? (route === 0 ? '→ ' + SYSTEM : '') : description(entry));
        if (system && toPS2() && dest.region.value) detail.textContent = SYSTEM + ' → ' + dest.region.value;
        if (system) detail.dir = 'ltr';
        if (box.disabled) row.classList.add('st-unavailable');
        let slot = null;
        if (!box.disabled && route !== 3 && !system) {
          slot = select(row, targetLabel + ' · ' + name);
          slot.dir = 'ltr';
          for (let i = 0; i < (toPS2() ? 15 : 30); i++) {
            const existing = outputs?.[i + 1];
            const state = !existing || existing.empty ? '' : ' · ' + (existing.damaged ? dict.bad : occupied);
            const opt = new Option((toPS2() ? title(dest.region.value, i) : filename(i)) + state, String(i));
            opt.disabled = !!existing?.damaged;
            slot.add(opt);
          }
          slot.selectedIndex = prior?.slot ?? (toPS2() ? index % 15 : index + bank.selectedIndex * 15);
          slot.disabled = busy;
          if (slot.selectedOptions[0]?.disabled) slot.selectedIndex = -1;
          slot.onchange = () => { box.checked = true; update(); };
        }
        rows.push({entry, box, slot});
      }
      submit.textContent = toPS2() ? copy : zip;
      update();
      if (message) notice.textContent = message;
    }

    function activeRows() {
      return rows.filter(r => r.box.checked && !r.box.disabled).map(({entry, slot}) => ({
        entry, index: slot ? (slot.value === '' ? NaN : Number(slot.value)) : entry.index
      }));
    }

    function update(reset = true) {
      if (reset) allow.checked = false;
      const active = activeRows();
      const count = active.filter(r => r.entry.index >= 0).length;
      const outputs = toPS2() ? targetEntries() : null;
      const repeated = new Set(active.map(r => r.index)).size !== active.length;
      const invalid = active.some(r => !Number.isInteger(r.index) || outputs?.[r.index + 1]?.damaged);
      const replace = outputs && !invalid && active.some(r => !outputs[r.index + 1].empty);
      confirmLine.hidden = !replace;
      legend.textContent = rows.length ? selected + ' · ' + count : '';
      notice.textContent = invalid ? dict.bad : repeated ? conflict : '';
      submit.disabled = busy || !active.length || invalid || repeated || (toPS2() && !outputs) ||
        (replace && !allow.checked) || (route === 0 && !count);
    }

    function exportSelected() {
      update(false);
      if (submit.disabled) return;
      const active = activeRows();
      try {
        if (toPS2()) {
          const id = dest.region.value;
          const bytes = copyCard(targetCard(), id, active);
          download(new Blob([bytes], {type: 'application/octet-stream'}), id + '-copy.ps2');
        } else {
          download(makeZip(active, route === 3), 'recvx-saves.zip');
        }
      } catch {
        notice.textContent = bad;
      }
    }
    redraw();
    if (window === parent) return;
    const resize = () => parent.postMessage({savePanelHeight: Math.ceil(panel.getBoundingClientRect().height)}, '*');
    new ResizeObserver(resize).observe(panel);
  }
  if (document.getElementById('standalone-save')) {
    const code = new URL(location.href).searchParams.get('lang');
    const language = Object.hasOwn(words,code) ? code : 'en';
    const dict = words[language];
    document.documentElement.lang = language;
    document.documentElement.dir = language === 'ar' ? 'rtl' : 'ltr';
    document.title = dict.copy[0] + ' · RECVX Native';
    localSave(dict);
    const head = document.createElement('h1');
    head.textContent = dict.copy[0];
    const home = document.createElement('a');
    home.href = './?lang=' + encodeURIComponent(language) + '#tools';
    home.textContent = 'RECVX Native ↗';
    document.body.prepend(home,head);
    return;
  }
  const current = new WeakMap();
  window.mountSave = (container, requested) => {
    if (!container) return;
    const lang = Object.hasOwn(words, requested) ? requested : 'en';
    const dict = words[lang], old = current.get(container);
    if (old && old.lang === lang && container.contains(old.panel)) return;
    if (old) window.removeEventListener('message', old.listen);
    const panel = document.createElement('details');
    const summary = document.createElement('summary');
    summary.textContent = dict.copy[0];
    panel.open = !!old?.panel.open;
    const link = document.createElement('a');
    link.href = 'save.html?lang=' + encodeURIComponent(lang);
    link.textContent = summary.textContent + ' ↗';
    link.target = '_blank';
    link.rel = 'noopener noreferrer';
    panel.append(summary,link);
    const frame = document.createElement('iframe');
    frame.title = summary.textContent;
    frame.setAttribute('sandbox', 'allow-scripts allow-downloads');
    frame.referrerPolicy = 'no-referrer';
    frame.style.cssText = 'width:100%;height:315px;border:0;display:block;color-scheme:dark';
    function listen(event) {
      if (!frame.contentWindow || event.source !== frame.contentWindow || event.origin !== 'null') return;
      const h = event.data?.savePanelHeight;
      if (Number.isInteger(h) && h >= 1 && h < 10000) frame.style.height = (h + 2) + 'px';
    }
    current.set(container, {lang, panel, listen});
    window.addEventListener('message', listen);
    const uiData = JSON.stringify(dict).replaceAll('<', '\\u003c');
    const css = "html {color-scheme:dark; --gold:#dbb77b; --line:#ffffff25; overflow-wrap:anywhere; font:16px/1.65 \"Segoe UI\",\"Microsoft YaHei\",sans-serif; color:#c0bcb8}\n* {box-sizing:border-box}\nbody {margin:0}\nmain {display:flow-root; padding-block:2px 5px}\np {margin:12px 0 0; max-width:850px}\ninput {accent-color:#b83c30}\nlabel {cursor:pointer}\nlabel:hover {background:#ffffff08}\nbutton:focus-visible,select:focus-visible,input:focus-visible {outline:2px solid var(--gold); outline-offset:2px}\nselect {color:#f4ede5; background:#131212; border:1px solid #ffffff40; padding:.45em .6em; border-radius:3px; min-height:38px; cursor:pointer}\n.save-tool .st-row, .save-tool .st-pick, .save-tool .st-range {display:flex; flex-wrap:wrap; align-items:center; gap:10px; margin-top:16px}\n.save-tool [hidden], .save-tool .st-files:empty, .save-tool p:empty {display:none}\n.save-tool .st-row button, .save-tool .st-pick button {\n  font:inherit; font-weight:500; max-width:100%; padding:8px 16px; min-height:44px; border-radius:3px;\n  color:#f4ede5; background:#151517; border:1px solid #ffffff40; cursor:pointer;\n}\n.save-tool .st-row button[aria-pressed=true] {color:var(--gold); border-color:var(--gold); background:#dbb77b12}\n.save-tool .st-row:last-child button:first-child:not(:disabled) {background:#a82f27; color:white; border-color:#cf4a40}\n.save-tool button:hover:not(:disabled) {border-color:var(--gold)}\n.save-tool button:disabled {opacity:.6; cursor:default}\n.save-tool .st-pick span, .save-tool .st-legend {color:var(--gold)}\n.save-tool .st-range select {width:auto; max-width:100%}\n.save-tool .st-files {max-height:320px; overflow:auto; margin-top:10px; background:#ffffff04; border:1px solid var(--line); border-radius:4px}\n.save-tool .st-files label {display:grid; grid-template-columns:20px minmax(92px,auto) 1fr; align-items:center; gap:12px; padding:9px 16px; font-size:.93rem}\n.save-tool .st-files input {margin:0; width:18px; height:18px}\n.save-tool .st-files label:last-child {border-bottom:0}\n.save-tool bdi {font:14px/1.6 Consolas,monospace; color:#f4ede5}\n.save-tool .st-files .st-unavailable {opacity:.7; cursor:default}\n.save-tool .st-notice {color:#ffb2a6}\n@media(max-width:700px) {\n  .save-tool .st-files label {grid-template-columns:20px 1fr; gap:3px 10px; padding:10px}\n  .save-tool .st-files span {grid-column:2}\n  .save-tool .st-row button, .save-tool .st-pick button {padding:7px 12px}\n}\n\n.st-pair {display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,300px),1fr));gap:12px;margin-top:16px}\n.st-pair section {min-width:0;padding:14px;border:1px solid var(--line);background:#ffffff04;border-radius:5px}\n.st-pair strong {display:block;color:var(--gold);font-weight:500}\n.st-pair select {display:block;margin-top:12px;width:100%}\n.st-check {display:flex;gap:9px;align-items:baseline;margin:10px 0}\n.st-check input {flex:none;accent-color:var(--gold)}\n.st-map {display:grid;grid-template-columns:minmax(0,1fr) minmax(170px,34%);align-items:center;gap:8px;padding:6px 10px;border-bottom:1px solid var(--line)}\n.save-tool .st-map label {padding:6px 0;gap:4px 10px;grid-template-columns:20px 1fr}\n.save-tool .st-map label span {grid-column:2;font-size:.92em}\n.st-map select {min-width:0;width:100%}\n.st-map:hover {background:#ffffff04}\n.save-tool .st-pick {margin-top:10px}\n.save-tool .st-pick bdi {min-width:0}\n@media(max-width:560px) {\n  .st-map {grid-template-columns:minmax(0,1fr);gap:0}\n  .st-map select {margin:0 0 6px 30px;width:calc(100% - 30px)}\n  .save-tool .st-row {gap:6px}\n  .save-tool .st-row button {flex:1 1 44%;font-size:.9rem}\n}\n\n";
    frame.srcdoc = `<!doctype html><html lang="${lang}" dir="${lang === 'ar' ? 'rtl' : 'ltr'}">
<meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="default-src 'none'; form-action 'none'; base-uri 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'">
<style>${css}</style><body><script>(${localSave})(${uiData})<\/script></body></html>`;
    panel.append(frame);
    container.replaceChildren(panel);
  };
})();
