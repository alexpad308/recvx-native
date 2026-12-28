// SPDX-License-Identifier: GPL-3.0-or-later
// RECVX Native · Local save conversion. Format references in this distribution:
// tools/assets/{convert_ps2_native_saves,inspect_ps2_memory_card}.py,
// native/src/versions/ps2/runtime/{save_format,typewriter_menu}.c.
(() => {
  'use strict';
  // Localized game labels from the public Native UI tables.
  const words = {
    "en": {
      "copy": [
        "Save converter · PS2 ↔ Native",
        "US typewriter saves only. Files stay in your browser. Back up your saves before replacing anything.",
        "PS2 → Native",
        "Native → PS2",
        "Choose a PS2 memory card",
        "Choose Native .bin files",
        "Native slots",
        "Open a card with a US save. Extract the ZIP into saves, including system.bin.",
        "Select slot files to back them up as a ZIP. Add an existing US card to replace the matching slots in a new copy. PS2 resets countdowns and converts Hard to Normal. Select system.bin only to replace system data.",
        "Download ZIP",
        "Download card copy",
        "Clear",
        "Unsupported file or failed integrity check.",
        "This card has no US save (BASLUS-20184).",
        "Two files target the same PS2 slot. Select only one.",
        "Selected slots",
        "Reading files…"
      ],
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
      }
    },
    "zh-CN": {
      "copy": [
        "存档转换器 · PS2 ↔ Native",
        "仅支持美版打字机存档。文件只在浏览器本地处理，替换前请先备份。",
        "PS2 转 Native",
        "Native 转 PS2",
        "选择 PS2 记忆卡镜像",
        "选择 Native 存档（.bin）",
        "Native 存档位",
        "打开已有美版存档的记忆卡，选好存档位后将 ZIP 解压到 saves 文件夹，保留 system.bin。",
        "选择存档可导出 ZIP 备份。再选一张已有美版存档的卡，即可替换副本中的对应存档位。转回 PS2 会重置倒计时，困难模式会变为普通。仅在需要替换系统数据时勾选 system.bin。",
        "下载 ZIP",
        "下载记忆卡副本",
        "清空选择",
        "文件格式不支持，或完整性校验失败。",
        "记忆卡中没有美版存档（BASLUS-20184）。",
        "两个文件指向同一 PS2 存档位，请只选一个。",
        "已选存档位",
        "正在读取文件…"
      ],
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
      }
    },
    "ja": {
      "copy": [
        "セーブデータ変換 · PS2 ↔ Native",
        "北米版のタイプライターのセーブデータに対応。処理はブラウザー内で完結します。上書きする前にバックアップを取ってください。",
        "PS2 から Native へ",
        "Native から PS2 へ",
        "PS2 メモリーカードのイメージを選択",
        "Native のセーブデータ（.bin）を選択",
        "Native のスロット",
        "北米版のセーブデータがあるカードを開き、スロットを選んでください。ZIP を system.bin ごと saves フォルダーに展開します。",
        "セーブデータを選ぶと ZIP でバックアップできます。北米版のデータがあるカードを追加すると、カードのコピー上の該当スロットを置き換えます。PS2 用に変換するとカウントダウンはリセットされ、難易度ハードはノーマルになります。システムデータも置き換える場合のみ system.bin を選択してください。",
        "ZIP をダウンロード",
        "カードのコピーをダウンロード",
        "選択を解除",
        "未対応の形式か、整合性チェックに失敗しました。",
        "北米版のセーブデータ（BASLUS-20184）がありません。",
        "同じ PS2 スロットに対応するファイルは 1 つだけ選んでください。",
        "選択中のスロット数",
        "読み込み中…"
      ],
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
      }
    },
    "zh-TW": {
      "copy": [
        "存檔轉換工具 · PS2 ↔ Native",
        "僅支援美版打字機存檔。所有檔案只在瀏覽器內處理，取代前請先備份。",
        "PS2 轉 Native",
        "Native 轉 PS2",
        "選擇 PS2 記憶卡映像檔",
        "選擇 Native 存檔（.bin）",
        "Native 存檔欄位",
        "開啟含美版存檔的記憶卡，選好欄位後將 ZIP 解壓縮到 saves 資料夾，保留 system.bin。",
        "選取存檔即可備份為 ZIP。再選一張含美版存檔的記憶卡，就能取代副本中的對應欄位。轉回 PS2 會重設倒數計時，困難模式會改為普通。若要取代系統資料，才勾選 system.bin。",
        "下載 ZIP",
        "下載記憶卡副本",
        "清除選取項目",
        "不支援此檔案格式，或完整性檢查失敗。",
        "記憶卡上找不到美版存檔（BASLUS-20184）。",
        "兩個檔案對應到同一個 PS2 存檔欄位，請擇一。",
        "已選欄位",
        "正在讀取檔案…"
      ],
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
      }
    },
    "fr": {
      "copy": [
        "Convertisseur de sauvegardes · PS2 ↔ Native",
        "Sauvegardes à la machine à écrire de la version américaine uniquement. Tout se fait dans le navigateur. Faites une copie de sécurité avant tout remplacement.",
        "PS2 vers Native",
        "Native vers PS2",
        "Choisir une carte mémoire PS2",
        "Choisir les fichiers .bin de Native",
        "Emplacements Native",
        "Ouvrez une carte contenant une sauvegarde américaine. Extrayez le ZIP dans le dossier saves, y compris system.bin.",
        "Sélectionnez les sauvegardes à archiver en ZIP. Ajoutez une carte contenant une sauvegarde américaine pour remplacer les emplacements correspondants sur une copie. Sur PS2, le compte à rebours repart de zéro et le mode Difficile passe en Normal. Cochez system.bin uniquement pour remplacer les données système.",
        "Télécharger le ZIP",
        "Télécharger la copie de la carte",
        "Effacer la sélection",
        "Format non pris en charge ou échec du contrôle d’intégrité.",
        "Cette carte ne contient pas de sauvegarde américaine (BASLUS-20184).",
        "Deux fichiers visent le même emplacement PS2. Choisissez-en un seul.",
        "Emplacements sélectionnés",
        "Lecture des fichiers…"
      ],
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
      }
    },
    "de": {
      "copy": [
        "Spielstände umwandeln · PS2 ↔ Native",
        "Nur für Schreibmaschinen-Spielstände der US-Version. Alle Dateien bleiben im Browser. Vor dem Ersetzen bitte eine Sicherung anlegen.",
        "PS2 zu Native",
        "Native zu PS2",
        "PS2-Speicherkartenabbild wählen",
        "Native-Dateien (.bin) wählen",
        "Native-Speicherplätze",
        "Öffne eine Karte mit einem US-Spielstand. Entpacke die ZIP-Datei einschließlich system.bin in den Ordner saves.",
        "Wähle Spielstände für eine ZIP-Sicherung aus. Füge eine Karte mit US-Spielstand hinzu, um die entsprechenden Plätze in einer Kopie zu ersetzen. Für PS2 wird der Countdown zurückgesetzt und Schwer zu Normal. Wähle system.bin nur, um die Systemdaten zu ersetzen.",
        "ZIP herunterladen",
        "Kartenkopie herunterladen",
        "Auswahl löschen",
        "Format nicht unterstützt oder Integritätsprüfung fehlgeschlagen.",
        "Kein US-Spielstand (BASLUS-20184) auf dieser Karte.",
        "Zwei Dateien belegen denselben PS2-Speicherplatz. Wähle nur eine aus.",
        "Gewählte Speicherplätze",
        "Dateien werden gelesen…"
      ],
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
      }
    },
    "es": {
      "copy": [
        "Conversor de partidas · PS2 ↔ Native",
        "Solo partidas guardadas en la máquina de escribir de la versión estadounidense. Los archivos se procesan en el navegador. Haz una copia de seguridad antes de sustituirlos.",
        "De PS2 a Native",
        "De Native a PS2",
        "Elegir tarjeta de memoria PS2",
        "Elegir archivos .bin de Native",
        "Ranuras de Native",
        "Abre una tarjeta con una partida de la versión estadounidense. Extrae el ZIP en la carpeta saves, incluido system.bin.",
        "Elige las partidas para guardarlas en un ZIP. Añade una tarjeta con una partida estadounidense para sustituir las ranuras correspondientes en una copia. Al pasar a PS2 se reinicia la cuenta atrás y la dificultad Difícil pasa a Normal. Marca system.bin solo si quieres sustituir los datos del sistema.",
        "Descargar ZIP",
        "Descargar copia de la tarjeta",
        "Borrar selección",
        "Formato no compatible o error de integridad.",
        "No hay partidas de la versión estadounidense (BASLUS-20184) en la tarjeta.",
        "Dos archivos ocupan la misma ranura de PS2. Elige solo uno.",
        "Ranuras seleccionadas",
        "Leyendo archivos…"
      ],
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
      }
    },
    "ru": {
      "copy": [
        "Конвертер сохранений · PS2 ↔ Native",
        "Поддерживаются сохранения на печатной машинке из версии для США. Файлы остаются в браузере. Перед заменой сделайте резервную копию.",
        "Из PS2 в Native",
        "Из Native на PS2",
        "Выбрать образ карты памяти PS2",
        "Выбрать файлы .bin из Native",
        "Ячейки Native",
        "Откройте карту с сохранением из версии для США. Распакуйте ZIP вместе с system.bin в папку saves.",
        "Выберите сохранения для архива ZIP. Добавьте карту с сохранением из версии для США, чтобы заменить соответствующие ячейки в её копии. На PS2 обратный отсчёт начнётся заново, а высокая сложность сменится на обычную. Отметьте system.bin только для замены системных данных.",
        "Скачать ZIP",
        "Скачать копию карты",
        "Очистить выбор",
        "Неподдерживаемый формат или ошибка проверки целостности.",
        "На карте нет сохранения из версии для США (BASLUS-20184).",
        "Два файла занимают одну ячейку PS2. Выберите только один.",
        "Выбрано ячеек",
        "Чтение файлов…"
      ],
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
      }
    },
    "ko": {
      "copy": [
        "저장 데이터 변환 · PS2 ↔ Native",
        "북미판 타자기 저장 데이터만 지원합니다. 파일은 브라우저 안에서만 처리됩니다. 덮어쓰기 전에 백업하세요.",
        "PS2에서 Native로",
        "Native에서 PS2로",
        "PS2 메모리 카드 이미지 선택",
        "Native 저장 파일(.bin) 선택",
        "Native 슬롯",
        "북미판 저장 데이터가 있는 카드를 열고 슬롯을 선택하세요. ZIP 파일을 system.bin과 함께 saves 폴더에 압축 해제하세요.",
        "저장 파일을 선택하면 ZIP으로 백업할 수 있습니다. 북미판 데이터가 있는 카드를 추가하면 카드 사본에서 해당 슬롯을 교체합니다. PS2로 변환하면 카운트다운이 초기화되고 어려움은 보통으로 바뀝니다. 시스템 데이터도 바꾸려면 system.bin을 선택하세요.",
        "ZIP 다운로드",
        "카드 사본 다운로드",
        "선택 해제",
        "지원하지 않는 형식이거나 무결성 검사에 실패했습니다.",
        "이 카드에는 북미판 저장 데이터(BASLUS-20184)가 없습니다.",
        "같은 PS2 슬롯에 해당하는 파일은 하나만 선택하세요.",
        "선택한 슬롯 수",
        "파일 읽는 중…"
      ],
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
      }
    },
    "it": {
      "copy": [
        "Convertitore di salvataggi · PS2 ↔ Native",
        "Solo salvataggi alla macchina da scrivere della versione USA. I file restano nel browser. Fai una copia di sicurezza prima di sostituirli.",
        "Da PS2 a Native",
        "Da Native a PS2",
        "Seleziona una memory card PS2",
        "Seleziona i file .bin di Native",
        "Slot di Native",
        "Apri una scheda con un salvataggio USA. Estrai lo ZIP nella cartella saves, incluso system.bin.",
        "Scegli i salvataggi da archiviare in uno ZIP. Aggiungi una scheda con un salvataggio USA per sostituire gli slot corrispondenti in una copia. Su PS2 il conto alla rovescia riparte e la difficoltà passa da Difficile a Normale. Seleziona system.bin solo per sostituire i dati di sistema.",
        "Scarica ZIP",
        "Scarica copia della scheda",
        "Cancella selezione",
        "Formato non supportato o verifica di integrità non riuscita.",
        "Nessun salvataggio USA (BASLUS-20184) sulla scheda.",
        "Due file usano lo stesso slot PS2. Scegline uno solo.",
        "Slot selezionati",
        "Lettura dei file…"
      ],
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
      }
    },
    "pt-BR": {
      "copy": [
        "Conversor de saves · PS2 ↔ Native",
        "Apenas saves da versão americana feitos na máquina de escrever. Todo o processamento ocorre no navegador. Faça um backup antes de substituir qualquer arquivo.",
        "De PS2 para Native",
        "De Native para PS2",
        "Selecionar cartão de memória do PS2",
        "Selecionar arquivos .bin do Native",
        "Espaços do Native",
        "Abra um cartão com um save da versão americana. Extraia o ZIP na pasta saves, incluindo system.bin.",
        "Selecione os saves para criar um backup em ZIP. Adicione um cartão com um save americano para substituir os espaços correspondentes em uma cópia. No PS2, a contagem regressiva reinicia e a dificuldade muda de Difícil para Normal. Marque system.bin apenas para substituir os dados do sistema.",
        "Baixar ZIP",
        "Baixar cópia do cartão",
        "Limpar seleção",
        "Formato incompatível ou falha na verificação de integridade.",
        "O cartão não contém saves americanos (BASLUS-20184).",
        "Dois arquivos usam o mesmo espaço do PS2. Selecione apenas um.",
        "Espaços selecionados",
        "Lendo arquivos…"
      ],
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
      }
    },
    "pl": {
      "copy": [
        "Konwerter zapisów · PS2 ↔ Native",
        "Tylko zapisy z maszyny do pisania w wersji amerykańskiej. Pliki pozostają w przeglądarce. Przed zastąpieniem plików zrób kopię zapasową.",
        "Z PS2 do Native",
        "Z Native na PS2",
        "Wybierz obraz karty pamięci PS2",
        "Wybierz pliki .bin z Native",
        "Miejsca w Native",
        "Otwórz kartę z zapisem z wersji amerykańskiej. Rozpakuj ZIP wraz z plikiem system.bin do folderu saves.",
        "Wybierz zapisy do archiwum ZIP. Dodaj kartę z amerykańskim zapisem, aby zastąpić odpowiednie pozycje w kopii karty. Na PS2 odliczanie rozpoczyna się od nowa, a poziom trudny zmienia się na normalny. Zaznacz system.bin tylko w celu zastąpienia danych systemowych.",
        "Pobierz ZIP",
        "Pobierz kopię karty",
        "Wyczyść wybór",
        "Nieobsługiwany format lub błąd integralności pliku.",
        "Na tej karcie nie ma zapisu wersji amerykańskiej (BASLUS-20184).",
        "Dwa pliki zajmują to samo miejsce PS2. Wybierz tylko jeden.",
        "Wybrane miejsca",
        "Odczytywanie plików…"
      ],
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
      }
    },
    "tr": {
      "copy": [
        "Kayıt dönüştürücü · PS2 ↔ Native",
        "Yalnızca ABD sürümündeki daktilo kayıtları desteklenir. Dosyalar tarayıcıda işlenir. Üzerine yazmadan önce yedek alın.",
        "PS2’den Native’e",
        "Native’den PS2’ye",
        "PS2 bellek kartı kalıbını seç",
        "Native .bin dosyalarını seç",
        "Native kayıt yuvaları",
        "ABD sürümüne ait bir kayıt içeren kartı açın. ZIP dosyasını system.bin ile birlikte saves klasörüne çıkarın.",
        "ZIP yedeği için kayıtları seçin. ABD kaydı içeren bir kart eklerseniz kartın kopyasındaki ilgili yuvalar değiştirilir. PS2’ye geçerken geri sayım sıfırlanır ve Zor düzeyi Normal olur. Sadece sistem verilerini değiştirmek istiyorsanız system.bin’i işaretleyin.",
        "ZIP’i indir",
        "Kart kopyasını indir",
        "Seçimi temizle",
        "Biçim desteklenmiyor veya bütünlük denetimi başarısız oldu.",
        "Kartta ABD sürümüne ait kayıt yok (BASLUS-20184).",
        "İki dosya aynı PS2 yuvasını kullanıyor. Yalnızca birini seçin.",
        "Seçili yuvalar",
        "Dosyalar okunuyor…"
      ],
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
      }
    },
    "uk": {
      "copy": [
        "Конвертер збережень · PS2 ↔ Native",
        "Підтримуються збереження на друкарській машинці з версії для США. Файли залишаються в браузері. Перед заміною створіть резервну копію.",
        "З PS2 до Native",
        "З Native на PS2",
        "Вибрати образ карти пам’яті PS2",
        "Вибрати файли .bin з Native",
        "Комірки Native",
        "Відкрийте карту зі збереженням із версії для США. Розпакуйте ZIP разом із system.bin до папки saves.",
        "Виберіть збереження для архіву ZIP. Додайте карту зі збереженням із версії для США, щоб замінити відповідні комірки в копії карти. На PS2 зворотний відлік почнеться знову, а складність зміниться зі складної на звичайну. Вибирайте system.bin лише для заміни системних даних.",
        "Завантажити ZIP",
        "Завантажити копію карти",
        "Очистити вибір",
        "Непідтримуваний формат або помилка перевірки цілісності.",
        "На карті немає збереження з версії для США (BASLUS-20184).",
        "Два файли займають одну комірку PS2. Виберіть лише один.",
        "Вибрано комірок",
        "Читання файлів…"
      ],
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
      }
    },
    "es-419": {
      "copy": [
        "Conversor de partidas · PS2 ↔ Native",
        "Solo partidas guardadas en la máquina de escribir de la versión de EE. UU. Los archivos se procesan en el navegador. Crea un respaldo antes de reemplazarlos.",
        "De PS2 a Native",
        "De Native a PS2",
        "Seleccionar tarjeta de memoria de PS2",
        "Seleccionar archivos .bin de Native",
        "Espacios de Native",
        "Abre una tarjeta con una partida de la versión de EE. UU. Extrae el ZIP en la carpeta saves, incluido system.bin.",
        "Selecciona las partidas que quieras respaldar en un ZIP. Agrega una tarjeta con una partida de EE. UU. para reemplazar los espacios correspondientes en una copia. Al pasar a PS2 se reinicia la cuenta regresiva y la dificultad Difícil cambia a Normal. Marca system.bin solo si quieres reemplazar los datos del sistema.",
        "Descargar ZIP",
        "Descargar copia de la tarjeta",
        "Borrar selección",
        "Formato no compatible o error de integridad.",
        "La tarjeta no tiene partidas de la versión de EE. UU. (BASLUS-20184).",
        "Dos archivos ocupan el mismo espacio de PS2. Selecciona solo uno.",
        "Espacios seleccionados",
        "Leyendo archivos…"
      ],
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
      }
    },
    "pt-PT": {
      "copy": [
        "Conversor de gravações · PS2 ↔ Native",
        "Apenas gravações da versão americana feitas na máquina de escrever. Os ficheiros são processados no navegador. Faz uma cópia de segurança antes de os substituíres.",
        "Da PS2 para o Native",
        "Do Native para a PS2",
        "Escolher cartão de memória da PS2",
        "Escolher ficheiros .bin do Native",
        "Espaços do Native",
        "Abre um cartão com uma gravação da versão americana. Extrai o ZIP para a pasta saves, incluindo o ficheiro system.bin.",
        "Seleciona as gravações a arquivar num ZIP. Adiciona um cartão com uma gravação americana para substituir os espaços correspondentes numa cópia. Na PS2, a contagem decrescente recomeça e a dificuldade passa de Difícil a Normal. Assinala system.bin apenas para substituir os dados do sistema.",
        "Transferir ZIP",
        "Transferir cópia do cartão",
        "Limpar seleção",
        "Formato não suportado ou falha na verificação de integridade.",
        "Não há gravações americanas (BASLUS-20184) no cartão.",
        "Dois ficheiros ocupam o mesmo espaço da PS2. Escolhe apenas um.",
        "Espaços selecionados",
        "A ler ficheiros…"
      ],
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
      }
    },
    "cs": {
      "copy": [
        "Převod uložených pozic · PS2 ↔ Native",
        "Pouze pozice uložené na psacím stroji v americké verzi. Soubory zůstávají v prohlížeči. Před přepsáním si vytvoř zálohu.",
        "Z PS2 do Native",
        "Z Native na PS2",
        "Vybrat obraz paměťové karty PS2",
        "Vybrat soubory .bin z Native",
        "Pozice v Native",
        "Otevři kartu s uloženou pozicí z americké verze. Rozbal ZIP včetně souboru system.bin do složky saves.",
        "Vyber pozice pro zálohu ve formátu ZIP. Přidáním karty s americkým uložením nahradíš odpovídající pozice v kopii karty. Při převodu na PS2 se odpočet spustí znovu a těžká obtížnost se změní na normální. Soubor system.bin zaškrtni pouze pro nahrazení systémových dat.",
        "Stáhnout ZIP",
        "Stáhnout kopii karty",
        "Zrušit výběr",
        "Nepodporovaný formát nebo chyba při kontrole integrity.",
        "Na kartě není uložená pozice z americké verze (BASLUS-20184).",
        "Dva soubory používají stejnou pozici na PS2. Vyber jen jeden.",
        "Vybrané pozice",
        "Načítání souborů…"
      ],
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
      }
    },
    "ar": {
      "copy": [
        "تحويل ملفات الحفظ · PS2 ↔ Native",
        "يدعم الحفظ بالآلة الكاتبة في النسخة الأمريكية فقط. تظل الملفات في متصفحك. احتفظ بنسخة احتياطية قبل استبدال أي ملف.",
        "من PS2 إلى Native",
        "من Native إلى PS2",
        "اختر صورة بطاقة ذاكرة PS2",
        "اختر ملفات ‎.bin من Native",
        "خانات Native",
        "افتح بطاقة تحتوي على حفظ من النسخة الأمريكية. فك ضغط ملف ZIP مع system.bin داخل مجلد saves.",
        "اختر ملفات الحفظ لنسخها احتياطيًا بصيغة ZIP. أضف بطاقة تحتوي على حفظ أمريكي لاستبدال الخانات المقابلة في نسخة من البطاقة. على PS2 يبدأ العد التنازلي من جديد وتتغير الصعوبة من صعب إلى عادي. اختر system.bin فقط إذا أردت استبدال بيانات النظام.",
        "تنزيل ملف ZIP",
        "تنزيل نسخة من البطاقة",
        "مسح التحديد",
        "تنسيق غير مدعوم أو تعذر التحقق من سلامة الملف.",
        "لا تحتوي البطاقة على حفظ للنسخة الأمريكية (BASLUS-20184).",
        "يشير ملفان إلى خانة PS2 نفسها. اختر أحدهما فقط.",
        "الخانات المحددة",
        "جارٍ قراءة الملفات…"
      ],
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
      }
    }
  };

  function localSave(dict) {
    'use strict';
    const SLOT_SIZE = 0x838, CONFIG_SIZE = 0x34, HEADER = 32;
    const GAME = 'BASLUS-20184', SYSTEM = 'system.bin', CARD_MAX = 65536 * 1056;
    const pad = n => String(n).padStart(2, '0');
    const filename = n => n === -1 ? SYSTEM : 'slot' + pad(n) + '.bin';
    const title = n => n === -1 ? GAME : 'SAVEDATA-' + pad(n);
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
      const files = new Map();
      let found = false;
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
            const gameDir = top && name === GAME;
            if (gameDir) { check(!found); found = true; }
            dirs.push({start: first, count: length, target: gameDir});
          } else if (length) {
            const nodes = chain(first, length, false);
            if (target) {
              check(!files.has(name));
              files.set(name, {nodes, length});
            }
          }
        }
      }
      check(found, 'missing');
      const entries = [];
      for (let index = -1; index < 15; ++index) {
        const entry = files.get(title(index));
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
      return {entries, stride, source};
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

    function copyCard(card, selected) {
      const out = card.source.slice(), writes = new Map();
      for (const entry of selected) {
        const index = entry.index % 15;
        check(!writes.has(index) && !entry.damaged && !entry.empty);
        const payload = entry.payload.slice();
        if (index >= 0) {
          put(payload, 16, entry.mode === 4 ? 0 : entry.mode);
          put(payload, payload.length - 4, sum(payload));
        }
        writes.set(index, payload);
        card.entries[index + 1].pages.forEach((page, k) => {
          const pos = page * card.stride;
          out.set(payload.subarray(k * 512, k * 512 + 512), pos);
          if (card.stride === 528) for (let b = 0; b < 4; ++b) {
            const start = pos + b * 128;
            out.set(pageECC(out.subarray(start, start + 128)), pos + 512 + b * 3);
          }
        });
      }
      const verified = readCard(out);
      for (const [index, payload] of writes) {
        const read = verified.entries[index + 1].payload;
        check(read && read.every((v, i) => payload[i] === v));
      }
      return out;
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

    {
      const container = document.body;
      const [, intro, from, to, chooseCard, chooseBin, target, backup,
        normalNote, zip, newCard, clear, bad, missing, conflict, selected, loading] = dict.copy;
      const panel = create('main', '', 'save-tool');


      const tabs = create('div', '', 'st-row');
      const cardArea = create('div', '', 'st-pick');
      const nativeArea = create('div', '', 'st-pick');
      const help = create('p');
      const choices = create('div', '', 'st-files');
      const legend = create('p', '', 'st-legend');
      const notice = create('p', '', 'st-notice');
      notice.setAttribute('role', 'status');
      const actions = create('div', '', 'st-row');
      const slots = create('select');
      slots.dir = 'ltr';
      slots.setAttribute('aria-label', target);
      for (const limits of ['slot00.bin – slot14.bin', 'slot15.bin – slot29.bin']) slots.add(new Option(limits));
      const group = create('div', '', 'st-range');
      group.append(create('span', target), slots);
      panel.append(create('p', intro), tabs, help, cardArea, nativeArea, group, legend, choices, notice, actions);
      container.replaceChildren(panel);

      let reverse = false, card = null, native = [], revision = 0, busy = false;
      const button = (parent, label, handler) => {
        const node = create('button', label);
        node.type = 'button';
        node.onclick = handler;
        parent.append(node);
        return node;
      };
      const forwardTab = button(tabs, from, () => switchMode(false));
      const reverseTab = button(tabs, to, () => switchMode(true));
      const submit = button(actions, zip, exportSelected);
      const reset = button(actions, clear, () => {
        revision++;
        busy = false;
        card = null;
        native = [];
        slots.selectedIndex = 0;
        redraw();
      });
      function fileInput(parent, label, accept, isCard) {
        const input = create('input');
        input.type = 'file';
        input.hidden = true;
        input.accept = accept;
        input.multiple = !isCard;
        const picker = button(parent, label, () => input.click());
        const status = create('span');
        parent.append(input, status);
        input.onchange = async () => {
          const list = Array.from(input.files);
          input.value = '';
          if (!list.length) return;
          const token = ++revision;
          if (isCard) card = null;
          else native = [];
          busy = true;
          redraw(loading);
          let message = '';
          try {
            if (isCard) {
              check(list.length === 1 && list[0].size <= CARD_MAX);
              const data = await list[0].arrayBuffer();
              if (revision !== token || !container.contains(panel)) return;
              card = readCard(new Uint8Array(data));
            } else {
              check(list.length <= 31 && list.every(f => [HEADER + CONFIG_SIZE, HEADER + SLOT_SIZE].includes(f.size)));
              const rows = await Promise.all(list.map(async f => unpack(new Uint8Array(await f.arrayBuffer()), f.name)));
              if (revision !== token || !container.contains(panel)) return;
              check(new Set(rows.map(e => e.index)).size === rows.length);
              native = rows.sort((a, b) => a.index - b.index);
            }
          } catch (error) {
            message = error.message === 'missing' ? missing : bad;
          }
          if (revision !== token || !container.contains(panel)) return;
          busy = false;
          redraw(message);
        };
        return {picker, status};
      }
      const cardFile = fileInput(cardArea, chooseCard, '.ps2,.bin,.mc2,.mcd', true);
      const nativeFile = fileInput(nativeArea, chooseBin, '.bin', false);
      const labels = new Map();
      slots.onchange = () => {
        for (const [entry, row] of labels) row.label.textContent = mappedName(entry);
      };

      function mappedName(e) {
        const index = e.index;
        if (!reverse) return filename(index < 0 ? -1 : index + slots.selectedIndex * 15);
        return filename(index) + ' → ' + title(index % 15);
      }

      function switchMode(next) {
        if (next === reverse) return;
        reverse = next;
        redraw();
      }

      function description(e) {
        if (e.damaged) return dict.bad;
        if (e.empty) return dict.empty;
        if (e.index < 0) return GAME;
        return [dict.players[e.player], dict.rooms[e.room], e.roomId, dict.modes[e.mode], e.clock]
          .filter(Boolean).join('  ·  ');
      }

      function redraw(message = '') {
        forwardTab.setAttribute('aria-pressed', String(!reverse));
        reverseTab.setAttribute('aria-pressed', String(reverse));
        forwardTab.disabled = reverseTab.disabled = cardFile.picker.disabled = nativeFile.picker.disabled = busy;
        cardFile.status.textContent = card ? '✓ ' + GAME : '';
        nativeFile.status.textContent = native.length ? '✓ ' + native.length : '';
        nativeArea.hidden = !reverse;
        help.textContent = reverse ? normalNote : backup;
        group.hidden = reverse || !card;
        choices.replaceChildren();
        labels.clear();
        const rows = reverse ? native : card?.entries || [];
        for (const entry of rows) {
          const row = create('label');
          const box = create('input');
          box.type = 'checkbox';
          box.disabled = !!(entry.damaged || entry.empty || (entry.index < 0 && !reverse));
          box.checked = !entry.damaged && !entry.empty && (entry.index >= 0 || !reverse);
          box.onchange = () => update();
          const label = create('bdi', mappedName(entry));
          label.dir = 'ltr';
          const detail = create('span', description(entry));
          row.append(box, label, detail);
          if (entry.damaged || entry.empty) row.className = 'st-unavailable';
          choices.append(row);
          labels.set(entry, {box, label});
        }
        reset.disabled = !busy && !native.length && !card && !message;
        update(message);
      }

      function activeRows() {
        return [...labels.keys()].filter(e => labels.get(e).box.checked);
      }
      function update(message = '') {
        const active = activeRows();
        const repeated = reverse && card && new Set(active.map(e => e.index % 15)).size !== active.length;
        const count = active.filter(e => e.index >= 0).length;
        legend.textContent = labels.size ? selected + '  ·  ' + count : '';
        notice.textContent = message || (repeated ? conflict : '');
        submit.textContent = reverse && card ? newCard : zip;
        submit.disabled = busy || !!repeated || (!reverse && !count) || !active.length;
      }

      function exportSelected() {
        const active = activeRows();
        if (submit.disabled || busy || !active.length) return;
        try {
          if (reverse && card) {
            const copy = copyCard(card, active);
            download(new Blob([copy], {type: 'application/octet-stream'}), 'BASLUS-20184-copy.ps2');
          } else {
            const files = active.map(e => {
              const index = e.index < 0 || reverse ? e.index : e.index + 15 * slots.selectedIndex;
              const data = reverse ? e.original : pack(e.payload, index);
              unpack(data, filename(index));
              return [filename(index), data];
            });
            download(archive(files), 'recvx-saves.zip');
          }
        } catch {
          notice.textContent = bad;
        }
      }
      redraw();
      const resize = () => parent.postMessage({savePanelHeight: Math.ceil(panel.getBoundingClientRect().height)}, '*');
      if (window === parent) return;
      new ResizeObserver(resize).observe(panel);
      resize();
    }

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
    const css = "html {color-scheme:dark; --gold:#dbb77b; --line:#ffffff25; overflow-wrap:anywhere; font:16px/1.65 \"Segoe UI\",\"Microsoft YaHei\",sans-serif; color:#c0bcb8}\n* {box-sizing:border-box}\nbody {margin:0}\nmain {display:flow-root; padding-block:2px 5px}\np {margin:12px 0 0; max-width:850px}\ninput {accent-color:#b83c30}\nlabel {cursor:pointer}\nlabel:hover {background:#ffffff08}\nbutton:focus-visible,select:focus-visible,input:focus-visible {outline:2px solid var(--gold); outline-offset:2px}\nselect {color:#f4ede5; background:#131212; border:1px solid #ffffff40; padding:.45em .6em; border-radius:3px; min-height:38px; cursor:pointer}\n.save-tool .st-row, .save-tool .st-pick, .save-tool .st-range {display:flex; flex-wrap:wrap; align-items:center; gap:10px; margin-top:16px}\n.save-tool [hidden], .save-tool .st-files:empty, .save-tool p:empty {display:none}\n.save-tool .st-row button, .save-tool .st-pick button {\n  font:inherit; font-weight:500; max-width:100%; padding:8px 16px; min-height:44px; border-radius:3px;\n  color:#f4ede5; background:#151517; border:1px solid #ffffff40; cursor:pointer;\n}\n.save-tool .st-row button[aria-pressed=true] {color:var(--gold); border-color:var(--gold); background:#dbb77b12}\n.save-tool .st-row:last-child button:first-child:not(:disabled) {background:#a82f27; color:white; border-color:#cf4a40}\n.save-tool button:hover:not(:disabled) {border-color:var(--gold)}\n.save-tool button:disabled {opacity:.6; cursor:default}\n.save-tool .st-pick span, .save-tool .st-legend {color:var(--gold)}\n.save-tool .st-range select {width:auto; max-width:100%}\n.save-tool .st-files {max-height:320px; overflow:auto; margin-top:10px; background:#ffffff04; border:1px solid var(--line); border-radius:4px}\n.save-tool .st-files label {display:grid; grid-template-columns:20px minmax(92px,auto) 1fr; align-items:center; gap:12px; padding:9px 16px; font-size:.93rem}\n.save-tool .st-files input {margin:0; width:18px; height:18px}\n.save-tool .st-files label:last-child {border-bottom:0}\n.save-tool bdi {font:14px/1.6 Consolas,monospace; color:#f4ede5}\n.save-tool .st-files .st-unavailable {opacity:.7; cursor:default}\n.save-tool .st-notice {color:#ffb2a6}\n@media(max-width:700px) {\n  .save-tool .st-files label {grid-template-columns:20px 1fr; gap:3px 10px; padding:10px}\n  .save-tool .st-files span {grid-column:2}\n  .save-tool .st-row button, .save-tool .st-pick button {padding:7px 12px}\n}\n";
    frame.srcdoc = `<!doctype html><html lang="${lang}" dir="${lang === 'ar' ? 'rtl' : 'ltr'}">
<meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="default-src 'none'; form-action 'none'; base-uri 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'">
<style>${css}</style><body><script>(${localSave})(${uiData})<\/script></body></html>`;
    panel.append(frame);
    container.replaceChildren(panel);
  };
})();
