'use strict';

(() => {
  // Planner labels are separate from the shared installation instructions and pack names.
  const labels = {
    'zh-CN': '我的安装清单|可选原盘|史蒂夫造型与照片|初版对决演出|九套角色外观|必需|复制清单|已复制|保存为 TXT|本机文件检查|本机核对安装包、Gitee 分卷和 ZIP 的 SHA-256。镜像仅识别版本，不校验整盘。DC 请同时选择 CUE 和三条 BIN。文件不会上传。|选择文件|停止检查|版本匹配|无法识别或与此版本不符|读取或校验失败|请同时选择 CUE 和对应的三条 BIN|安装包来源|下载两个分卷，放在同一目录。校验通过后用 7-Zip 解压第一卷。|无法复制，请保存为 TXT',
    'zh-TW': '我的安裝清單|其他光碟（選用）|史提夫的造型與照片|初版對決過場|九套角色外觀|必要|複製清單|已複製|另存為 TXT|在裝置上檢查檔案|在裝置上核對安裝程式、Gitee 分割檔與 ZIP 的 SHA-256。映像檔只辨識版本，不驗證整張光碟。DC 請同時選取 CUE 和三個 BIN 音軌檔。檔案不會上傳。|選取檔案|停止檢查|版本相符|無法辨識或版本不符|無法讀取或驗證|請同時選取 CUE 和對應的三個 BIN 檔案|安裝程式來源|將兩個分割檔放在同一資料夾。驗證通過後，用 7-Zip 解壓縮第一個檔案。|無法複製，請另存為 TXT',
    en: 'My installation checklist|Optional discs|Steve’s original look and photos|Original confrontation|Nine character looks|Required|Copy checklist|Copied|Save as TXT|Check files on this device|Check SHA-256 for the installer, Gitee parts and ZIPs. Disc checks identify the edition only. For Dreamcast, select the CUE and all three BIN tracks together. No files are uploaded.|Choose files|Stop checking|Edition matches|Unrecognized file or version mismatch|Could not read or verify|Select the CUE and its three BIN tracks together|Installer source|Save both parts in one folder. After verification, open the first part with 7-Zip to extract the installer.|Copy failed. Save the TXT instead.',
    ja: 'インストールの準備リスト|追加ディスク（任意）|スティーブの初期デザインと写真|初版の対決シーン|9 種類のキャラクター外見|必須|リストをコピー|コピーしました|TXT で保存|端末上でファイルを確認|インストーラー、Gitee の分割ファイル、ZIP の SHA-256 を照合します。ディスクイメージは対応する版かどうかだけを確認します。DC 版は CUE と 3 つの BIN をまとめて選択してください。ファイルは送信されません。|ファイルを選択|確認を中止|対応する版です|ファイルを認識できないか、対象の版と一致しません|読み込みまたは検証に失敗しました|CUE と対応する 3 つの BIN を一緒に選択してください|入手先|両方の分割ファイルを同じフォルダーに保存し、検証後に 7-Zip で最初のファイルを展開してください。|コピーできませんでした。TXT で保存してください。',
    ko: '내 설치 준비 목록|선택 디스크|스티브의 초기 모습과 사진|초판 대결 장면|캐릭터 외형 9종|필수|목록 복사|복사 완료|TXT로 저장|내 기기에서 파일 확인|설치 파일, Gitee 분할 파일과 ZIP의 SHA-256을 확인합니다. 디스크 이미지는 판본만 확인합니다. DC는 CUE와 BIN 트랙 3개를 함께 선택하세요. 파일은 업로드되지 않습니다.|파일 선택|확인 중지|판본 일치|인식할 수 없거나 버전이 일치하지 않습니다|읽기 또는 검증 실패|CUE와 해당 BIN 트랙 3개를 함께 선택하세요|설치 파일 다운로드 위치|분할 파일 두 개를 같은 폴더에 저장하세요. 검증 후 7-Zip으로 첫 번째 파일의 압축을 푸세요.|복사할 수 없습니다. TXT로 저장하세요.',
    ar: 'قائمة التثبيت الخاصة بي|أقراص اختيارية|مظهر ستيف الأصلي والصور|مشهد المواجهة الأصلي|تسعة مظاهر للشخصيات|مطلوب|نسخ القائمة|تم النسخ|حفظ بصيغة TXT|فحص الملفات على هذا الجهاز|تُفحص بصمة SHA-256 لملف التثبيت وأجزاء Gitee وملفات ZIP. يقتصر فحص صور الأقراص على تحديد الإصدار. لجهاز Dreamcast اختر ملف CUE وملفات BIN الثلاثة معًا. لا تُرفع ملفاتك إلى أي خادم.|اختيار ملفات|إيقاف الفحص|الإصدار مطابق|ملف غير معروف أو إصدار غير مطابق|تعذّرت القراءة أو عملية التحقق|اختر ملف CUE وملفات BIN الثلاثة المرتبطة به معًا|مصدر ملف التثبيت|احفظ الجزأين في المجلد نفسه. بعد التحقق، استخرج ملف التثبيت بفتح الجزء الأول باستخدام 7-Zip.|تعذّر النسخ. احفظ القائمة بصيغة TXT.',
    cs: 'Můj seznam k instalaci|Volitelné disky|Původní vzhled Steva a fotografie|Původní scéna střetu|Devět podob postav|Povinné|Kopírovat seznam|Zkopírováno|Uložit jako TXT|Zkontrolovat soubory v zařízení|U instalátoru, částí z Gitee a souborů ZIP se ověří SHA-256. U obrazů disků se určí pouze edice. U Dreamcastu vyberte CUE a všechny tři stopy BIN najednou. Soubory se nikam neodesílají.|Vybrat soubory|Zastavit kontrolu|Edice odpovídá|Neznámý soubor nebo jiná verze|Čtení nebo ověření selhalo|Vyberte CUE spolu se třemi odpovídajícími soubory BIN|Zdroj instalátoru|Obě části uložte do jedné složky. Po ověření rozbalte první část pomocí 7-Zipu.|Kopírování se nezdařilo. Uložte seznam jako TXT.',
    de: 'Meine Installationsliste|Optionale Discs|Steves ursprüngliches Aussehen und Fotos|Ursprüngliche Konfrontation|Neun Charaktervarianten|Erforderlich|Liste kopieren|Kopiert|Als TXT speichern|Dateien lokal prüfen|Für das Installationsprogramm, die Gitee-Teile und ZIP-Dateien wird der SHA-256-Wert geprüft. Bei Disc-Abbildern wird nur die Ausgabe erkannt. Für Dreamcast bitte die CUE-Datei zusammen mit allen drei BIN-Dateien auswählen. Es wird nichts hochgeladen.|Dateien auswählen|Prüfung abbrechen|Passende Ausgabe|Unbekannte Datei oder falsche Version|Lesen oder Prüfen fehlgeschlagen|Die CUE-Datei und alle drei zugehörigen BIN-Dateien zusammen auswählen|Downloadquelle|Beide Teile im selben Ordner speichern. Nach der Prüfung den ersten Teil mit 7-Zip entpacken.|Kopieren fehlgeschlagen. Bitte als TXT speichern.',
    es: 'Mi lista de instalación|Discos opcionales|Aspecto original de Steve y fotos|Enfrentamiento original|Nueve apariencias de personajes|Obligatorio|Copiar lista|Copiada|Guardar como TXT|Comprobar archivos en este equipo|Se comprueba el SHA-256 del instalador, las partes de Gitee y los ZIP. De las imágenes de disco solo se identifica la edición. Para Dreamcast, selecciona a la vez el CUE y las tres pistas BIN. No se sube ningún archivo.|Elegir archivos|Detener la comprobación|Edición correcta|Archivo desconocido o versión incorrecta|Error de lectura o verificación|Elige el CUE y sus tres pistas BIN a la vez|Origen del instalador|Guarda ambas partes en la misma carpeta. Tras verificarlas, extrae la primera con 7-Zip.|No se ha podido copiar. Guarda la lista como TXT.',
    'es-419': 'Mi lista de instalación|Discos opcionales|Apariencia original de Steve y fotos|Enfrentamiento original|Nueve apariencias de personajes|Obligatorio|Copiar lista|Lista copiada|Guardar como TXT|Verificar archivos en tu dispositivo|Se verifica el SHA-256 del instalador, las partes de Gitee y los ZIP. En las imágenes de disco solo se identifica la edición. Para Dreamcast, selecciona el CUE y las tres pistas BIN al mismo tiempo. No se suben archivos.|Seleccionar archivos|Detener verificación|Edición compatible|Archivo desconocido o versión incorrecta|No se pudo leer o verificar|Selecciona juntos el CUE y sus tres pistas BIN|Sitio de descarga|Guarda las dos partes en la misma carpeta. Después de verificarlas, descomprime la primera con 7-Zip.|No se pudo copiar. Guarda la lista como TXT.',
    fr: 'Ma liste d’installation|Disques facultatifs|Apparence d’origine de Steve et photos|Scène d’affrontement d’origine|Neuf apparences de personnages|Requis|Copier la liste|Liste copiée|Enregistrer au format TXT|Vérifier les fichiers sur cet appareil|La somme SHA-256 est vérifiée pour le programme d’installation, les parties de Gitee et les ZIP. Pour les images disque, seule l’édition est identifiée. Pour Dreamcast, sélectionnez le CUE et les trois pistes BIN ensemble. Aucun fichier n’est envoyé.|Choisir des fichiers|Arrêter la vérification|Édition reconnue|Fichier inconnu ou version incorrecte|Échec de lecture ou de vérification|Sélectionnez le CUE avec les trois pistes BIN associées|Source de téléchargement|Enregistrez les deux parties dans le même dossier. Après vérification, décompressez la première avec 7-Zip.|Copie impossible. Enregistrez la liste au format TXT.',
    it: 'La mia lista per l’installazione|Dischi facoltativi|Aspetto originale di Steve e foto|Scena dello scontro originale|Nove aspetti per i personaggi|Obbligatorio|Copia lista|Lista copiata|Salva come TXT|Controlla i file su questo dispositivo|Per il programma di installazione, le parti di Gitee e gli ZIP viene verificato il codice SHA-256. Delle immagini disco si riconosce solo l’edizione. Per Dreamcast, seleziona il file CUE insieme alle tre tracce BIN. Nessun file viene caricato online.|Scegli file|Interrompi verifica|Edizione corretta|File sconosciuto o versione diversa|Lettura o verifica non riuscita|Seleziona il file CUE insieme alle tre tracce BIN associate|Fonte del download|Salva le due parti nella stessa cartella. Dopo la verifica estrai la prima con 7-Zip.|Copia non riuscita. Salva la lista come TXT.',
    pl: 'Moja lista instalacyjna|Dodatkowe płyty|Oryginalny wygląd Steve’a i zdjęcia|Oryginalna scena konfrontacji|Dziewięć wariantów wyglądu postaci|Wymagane|Kopiuj listę|Skopiowano|Zapisz jako TXT|Sprawdź pliki na tym urządzeniu|Instalator, części z Gitee i pliki ZIP są sprawdzane na podstawie sumy SHA-256. W przypadku obrazów płyt rozpoznawane jest wyłącznie wydanie. Dla Dreamcasta zaznacz razem plik CUE i trzy ścieżki BIN. Pliki nie są wysyłane.|Wybierz pliki|Zatrzymaj sprawdzanie|Wydanie zgodne|Nieznany plik lub inna wersja|Odczyt lub weryfikacja nie powiodły się|Wybierz razem plik CUE i trzy powiązane ścieżki BIN|Źródło instalatora|Zapisz obie części w tym samym folderze. Po weryfikacji rozpakuj pierwszą część za pomocą 7-Zip.|Nie udało się skopiować. Zapisz listę jako TXT.',
    'pt-BR': 'Minha lista de instalação|Discos opcionais|Visual original de Steve e fotos|Confronto original|Nove visuais de personagens|Obrigatório|Copiar lista|Lista copiada|Salvar como TXT|Verificar arquivos neste dispositivo|A verificação SHA-256 abrange o instalador, as partes do Gitee e os ZIPs. Para imagens de disco, só a edição é identificada. No caso do Dreamcast, selecione o CUE e as três faixas BIN juntos. Nenhum arquivo é enviado.|Escolher arquivos|Parar verificação|Edição compatível|Arquivo desconhecido ou versão diferente|Falha na leitura ou verificação|Selecione o CUE e as três faixas BIN correspondentes juntos|Origem do instalador|Salve as duas partes na mesma pasta. Depois da verificação, extraia a primeira com o 7-Zip.|Não foi possível copiar. Salve a lista como TXT.',
    'pt-PT': 'A minha lista de instalação|Discos opcionais|Aspeto original do Steve e fotografias|Confronto original|Nove visuais de personagens|Obrigatório|Copiar lista|Lista copiada|Guardar como TXT|Verificar ficheiros neste dispositivo|A verificação SHA-256 abrange o instalador, as partes do Gitee e os ZIP. Nas imagens de disco só se identifica a edição. Para a Dreamcast, seleciona o CUE e as três faixas BIN em conjunto. Não são enviados ficheiros.|Escolher ficheiros|Parar verificação|Edição compatível|Ficheiro desconhecido ou versão incorreta|Falha na leitura ou verificação|Seleciona o CUE e as três faixas BIN correspondentes em conjunto|Origem do instalador|Guarda as duas partes na mesma pasta. Após a verificação, extrai a primeira com o 7-Zip.|Não foi possível copiar. Guarda a lista como TXT.',
    ru: 'Мой список для установки|Дополнительные диски|Изначальный облик Стива и фотографии|Оригинальная сцена противостояния|Девять обликов персонажей|Обязательно|Скопировать список|Скопировано|Сохранить в TXT|Проверка файлов на устройстве|Для установщика, частей с Gitee и ZIP-архивов проверяется SHA-256. Для образов дисков определяется только издание. Для Dreamcast выберите CUE и все три дорожки BIN одновременно. Файлы никуда не отправляются.|Выбрать файлы|Остановить проверку|Издание подходит|Неизвестный файл или неподходящая версия|Ошибка чтения или проверки|Выберите CUE вместе с тремя соответствующими дорожками BIN|Источник установщика|Сохраните обе части в одной папке. После проверки распакуйте первую часть с помощью 7-Zip.|Не удалось скопировать. Сохраните список в TXT.',
    tr: 'Kurulum listem|İsteğe bağlı diskler|Steve’in ilk görünümü ve fotoğraflar|Orijinal yüzleşme sahnesi|Dokuz karakter görünümü|Gerekli|Listeyi kopyala|Kopyalandı|TXT olarak kaydet|Dosyaları bu cihazda denetle|Kurulum dosyası, Gitee parçaları ve ZIP dosyaları için SHA-256 doğrulanır. Disk kalıplarında yalnızca sürüm tanımlanır. Dreamcast için CUE ve üç BIN dosyasını birlikte seçin. Hiçbir dosya yüklenmez.|Dosyaları seç|Denetimi durdur|Sürüm eşleşti|Bilinmeyen dosya veya uyumsuz sürüm|Okuma veya doğrulama başarısız|CUE ve ilgili üç BIN dosyasını birlikte seçin|Kurulum dosyasının kaynağı|İki parçayı aynı klasöre kaydedin. Doğrulamadan sonra ilk parçayı 7-Zip ile açın.|Kopyalanamadı. Listeyi TXT olarak kaydedin.',
    uk: 'Мій список для встановлення|Додаткові диски|Початковий вигляд Стіва й фотографії|Оригінальна сцена протистояння|Дев’ять образів персонажів|Обов’язково|Скопіювати список|Скопійовано|Зберегти як TXT|Перевірка файлів на пристрої|Для інсталятора, частин із Gitee та ZIP-архівів перевіряється SHA-256. Для образів дисків визначається лише видання. Для Dreamcast виберіть CUE й усі три доріжки BIN одночасно. Файли нікуди не надсилаються.|Вибрати файли|Зупинити перевірку|Видання підходить|Невідомий файл або інша версія|Не вдалося прочитати або перевірити|Виберіть CUE й три відповідні доріжки BIN одночасно|Джерело інсталятора|Збережіть обидві частини в одній папці. Після перевірки розпакуйте першу частину за допомогою 7-Zip.|Не вдалося скопіювати. Збережіть список як TXT.'
  };

  const workerURL = new URL('assist-hash.js', document.currentScript?.src || document.baseURI);
  workerURL.search = new URL(document.currentScript?.src || document.baseURI).search;
  const exe = 'recvx-native-public-199-setup.exe';
  const parts = ['recvx-native-public-199.7z.001', 'recvx-native-public-199.7z.002'];
  const downloads = new Map([
  [
    "recvx-native-public-199-setup.exe",
    [
      187425586,
      "9201d49f9eda0d7aa74c911f115005594965bb6fa05578000db5422a0904709f"
    ]
  ],
  [
    "recvx-native-public-199.7z.001",
    [
      94208000,
      "ec89c781cc4f83765c94dbaf7e3569dbcc53ab24d5e40d6d468848215d73fdfb"
    ]
  ],
  [
    "recvx-native-public-199.7z.002",
    [
      93217756,
      "0c8847704e8acfd6d02fb36e5d15664d55cec94038614f54ef91fa5a9f269764"
    ]
  ],
  [
    "recvx-audio-v1.0.0.zip",
    [
      191883,
      "1cfc6adf96efb2502d7b984ef16175f343de706fd800477af65c4bc6a1be0858"
    ]
  ],
  [
    "recvx-textures-v1.0.0.zip",
    [
      33327221,
      "1dbeca5688ac7863df8fa0ecb12d3d2abf8321c9ebdd68dc247c5502133a23f6"
    ]
  ],
  [
    "recvx-ui-v1.0.0.zip",
    [
      320519843,
      "463e1865b850662a1daa984eee8aa523432cfc0fe97f44cf0f2d31cf347707aa"
    ]
  ],
  [
    "recvx-dc-hd-v1.0.0.zip",
    [
      4250713,
      "4e2b5178959c39fa2ccf90da3c6759ef49b93070e5732706c0ec524e182df211"
    ]
  ],
  [
    "recvx-hd-textures-v1.2.0.zip",
    [
      5942603562,
      "5bf28e8e76330f1988c5d1eb0c9b31990296dfd2996175dbf63eb7fb46e98519"
    ]
  ],
  [
    "recvx-text-v1.0.89.zip",
    [
      5005136,
      "2c10ec577cb89c5b1de41081071da055ba0d9776a80a1c30a7c290cc148c6094"
    ]
  ],
  [
    "recvx-movies-v1.0.0.zip",
    [
      4724944989,
      "958c89b31f3887ac00692002befaf3472a6296ec32ad83a3a78a085e1b0b6753"
    ]
  ]
]);
  const ps2 = 'PS2 USA · SLUS-20184 · ISO';
  const discs = ['Dreamcast USA · 1/2 · CUE + 3 BIN', 'Dreamcast USA · 2/2 · CUE + 3 BIN', 'Wii USA · SBDE08 Rev 0 · RVZ'];
  const want = [false, false, false];
  const state = {mirror: 'GitHub', active: null, results: [], refresh: () => {}};

  async function read(file, start, length) {
    if (start < 0 || length < 1 || start + length > file.size) throw new Error();
    const data = await file.slice(start, start + length).arrayBuffer();
    if (data.byteLength !== length) throw new Error();
    return new DataView(data);
  }

  const ascii = (d, i, n) => new TextDecoder().decode(new Uint8Array(d.buffer, d.byteOffset + i, n));
  const hex = buffer => Array.from(new Uint8Array(buffer), value => value.toString(16).padStart(2, '0')).join('');

  // Recognize the public US boot pair. Nothing from a disc is evaluated, stored or uploaded.
  async function ps2ID(file) {
    if (file.size % 2048 || file.size < 17 * 2048) return false;
    const pvd = await read(file, 16 * 2048, 2048);
    if (ascii(pvd, 0, 7) !== '\x01CD001\x01' || pvd.getUint16(128, true) !== 2048 ||
        pvd.getUint16(130) !== 2048 || !(pvd.getUint8(181) & 2)) return false;
    const dual = (table, i) => {
      const value = table.getUint32(i, true);
      if (value !== table.getUint32(i + 4)) throw new Error();
      return value;
    };
    const limit = dual(pvd, 80) * 2048;
    if (limit > file.size) return false;
    const data = (dir, i, max) => {
      const begin = dual(dir, i + 2) * 2048;
      const count = dual(dir, i + 10);
      if (!count || count > max || begin + count > limit) throw new Error();
      return read(file, begin, count);
    };
    const root = await data(pvd, 156, 1024 * 1024);
    const targets = new Map();
    for (let i = 0; i < root.byteLength;) {
      const length = root.getUint8(i);
      if (!length) { i += 2048 - i % 2048; continue; }
      if (length < 34 || i + length > root.byteLength || root.getUint8(i + 32) + 33 > length) return false;
      const name = ascii(root, i + 33, root.getUint8(i + 32)).replace(/;1$/, '');
      if (name === 'SYSTEM.CNF' || name === 'SLUS_201.84') {
        if (targets.has(name) || (root.getUint8(i + 25) & 0x82)) return false;
        targets.set(name, i);
      }
      i += length;
    }
    if (targets.size !== 2) return false;
    const cnf = await data(root, targets.get('SYSTEM.CNF'), 4095);
    if (!ascii(cnf, 0, cnf.byteLength).includes('BOOT2 = cdrom0:\\SLUS_201.84;1')) return false;
    const elf = await data(root, targets.get('SLUS_201.84'), 10642948);
    return hex(await crypto.subtle.digest('SHA-256', elf)) === 'd3e3e77da56e3af5f2048f506d70d51dd88bdb45de0ac535b80ccb92f74d2b12';
  }

  async function wiiID(file) {
    if (file.size < 120) return false;
    const header = await read(file, 0, 120);
    return ascii(header, 0, 4) === 'RVZ\x01' && header.getUint32(44) * 4294967296 + header.getUint32(48) === file.size &&
      header.getUint32(72) === 2 && ascii(header, 88, 8) === 'SBDE08\0\0' && header.getUint32(112) === 0x5d1c9ea3;
  }

  async function dcID(cue, files) {
    if (cue.size < 10 || cue.size > 65536) return -1;
    const raw = await cue.text();
    const rows = [...raw.matchAll(/^\s*FILE\s+"([^"\\/:\r\n]+\.bin)"\s+BINARY\s+TRACK\s+(\d\d)\s+([^\s]+)\s*$/gim)];
    if (rows.length !== 3 || (raw.match(/^\s*FILE\s+/gim) || []).length !== 3 ||
        (raw.match(/^\s*TRACK\s+/gim) || []).length !== 3 ||
        rows.some((row, i) => Number(row[2]) !== i + 1 || row[3].toUpperCase() !== (i === 1 ? 'AUDIO' : 'MODE1/2352'))) return -1;
    const tracks = rows.map(row => files.filter(f => f.name.toLowerCase() === row[1].toLowerCase()));
    if (tracks.some(matches => matches.length !== 1) || new Set(tracks.map(matches => matches[0])).size !== 3) return -2;
    if (tracks.some(([file], i) => file.size !== [705600, 1589952, 1185760800][i])) return -1;
    const id = await read(tracks[2][0], 16, 80);
    if (ascii(id, 0, 16) !== 'SEGA SEGAKATANA ' || ascii(id, 64, 16) !== 'T1204N    V1.000') return -1;
    return ['GD-ROM1/2', 'GD-ROM2/2'].indexOf(ascii(id, 37, 9));
  }

  // Never pass file paths, hashes or results to analytics or page URLs.
  function checkDownload(file, progress, job) {
    const expected = downloads.get(file.name);
    if (!expected || file.size !== expected[0]) return false;
    if (file.size <= 128 * 1024 * 1024 && globalThis.crypto?.subtle) {
      return file.arrayBuffer().then(buffer => crypto.subtle.digest('SHA-256', buffer))
        .then(digest => hex(digest) === expected[1]);
    }
    return new Promise((resolve, reject) => {
      const worker = new Worker(workerURL);
      function done(value) {
        worker.terminate();
        job.stop = null;
        if (value === null) reject(new Error());
        else resolve(value);
      }
      job.stop = () => done(false);
      worker.onerror = () => done(null);
      worker.onmessageerror = () => done(null);
      worker.onmessage = ({data}) => {
        if (data.error) done(null);
        else if (typeof data.percent === 'number') progress(data.percent);
        else done(data.digest === expected[1]);
      };
      try { worker.postMessage(file); } catch { done(null); }
    });
  }

  async function checkFiles(files) {
    if (state.active || !files.length) return;
    const job = {};
    state.active = job;
    state.results = [];
    const hasCue = files.some(f => /\.cue$/i.test(f.name));
    for (const file of files) {
      if (hasCue && /\.bin$/i.test(file.name)) continue;
      const item = {name: file.name, kind: 'checking', suffix: ''};
      state.results.push(item);
      state.refresh();
      try {
        let match = false;
        if (/\.iso$/i.test(file.name)) {
          if (await ps2ID(file)) match = ps2;
        } else if (/\.rvz$/i.test(file.name)) {
          if (await wiiID(file)) match = discs[2];
        } else if (/\.cue$/i.test(file.name)) {
          const disc = await dcID(file, files);
          if (disc >= 0) match = discs[disc];
          if (disc === -2) item.kind = 'needsTracks';
        } else if (/\.bin$/i.test(file.name)) {
          item.kind = 'needsTracks';
        } else {
          const verified = await checkDownload(file, value => {
            item.suffix = value + '%';
            state.refresh();
          }, job);
          if (verified) match = 'SHA-256';
        }
        if (state.active !== job) return;
        item.suffix = match || '';
        if (item.kind === 'checking') item.kind = match ? (match === 'SHA-256' ? 'ok' : 'disc') : 'mismatch';
      } catch {
        if (state.active !== job) return;
        item.kind = 'error';
        item.suffix = '';
      }
    }
    if (state.active === job) {
      state.active = null;
      state.refresh();
    }
  }

  function stopCheck() {
    const current = state.active;
    state.active = null;
    current?.stop?.();
    state.results = state.results.filter(item => item.kind !== 'checking');
    state.refresh();
  }

  function node(tag, value = '', className = '') {
    const element = document.createElement(tag);
    element.className = className;
    element.textContent = value;
    return element;
  }

  function control(text, action) {
    const button = node('button', text);
    button.type = 'button';
    button.onclick = action;
    return button;
  }

  function selectLine(caption, selected) {
    const label = node('label');
    const input = node('input');
    input.type = 'checkbox';
    input.checked = selected;
    label.append(input, node('span', caption));
    return label;
  }

  function localChecker(host, labels, shared) {
    const details = node('details');
    details.id = 'assist-check';
    details.open = host.querySelector('#assist-check')?.open || Boolean(state.active);
    const file = node('input');
    file.type = 'file';
    file.hidden = true;
    file.multiple = true;
    file.accept = '.exe,.zip,.001,.002,.iso,.cue,.bin,.rvz';
    file.onchange = () => {
      const files = Array.from(file.files);
      file.value = '';
      checkFiles(files);
    };
    const choose = control(labels[11], () => file.click());
    const stop = control(labels[12], stopCheck);
    const controls = node('div', '', 'rx-check-actions');
    controls.append(choose, stop, file);
    const output = node('div', '', 'rx-check-results');
    output.setAttribute('role', 'status');
    details.append(node('summary', labels[9]), node('p', labels[10]), controls, output);
    const names = {checking: shared.checking, ok: '✓ SHA-256', disc: labels[13], mismatch: labels[14], error: labels[15], needsTracks: labels[16]};
    state.refresh = () => {
      choose.disabled = Boolean(state.active);
      stop.hidden = !state.active;
      output.replaceChildren(...state.results.map(item => {
        const line = node('div', '', 'rx-result-' + item.kind);
        const title = node('bdi', item.name);
        const status = node('span', names[item.kind]);
        if (item.suffix && item.kind !== 'ok') status.append(' · ', node('bdi', item.suffix));
        line.append(title, status);
        return line;
      }));
    };
    state.refresh();
    return details;
  }

  window.mountAssist = (host, lang) => {
    if (!host) return;
    const t = (labels[lang] || labels.en).split('|');
    const shared = translations[lang] || translations.en;
    const panel = node('div', '', 'rx-assist');
    const discGroup = node('div', '', 'rx-assist-discs');
    const source = node('select');
    source.dir = 'ltr';
    for (const mirror of ['GitHub', 'Google Drive', 'Gitee']) source.append(node('option', mirror));
    source.value = state.mirror;
    source.setAttribute('aria-label', t[17]);
    const heading = node('div', '', 'rx-assist-head');
    heading.append(node('h3', t[0]), source);
    const base = node('div', '', 'rx-assist-required');
    base.append(node('bdi', ps2), node('span', t[5]));
    discGroup.append(base, node('p', t[1]));
    const dc = discs.map((id, i) => {
      const label = selectLine(t[i + 2], want[i]);
      const input = label.querySelector('input');
      const tag = node('bdi', id);
      label.lastElementChild.prepend(tag);
      input.onchange = () => { want[i] = input.checked; update(); };
      discGroup.append(label);
      return input;
    });
    const list = node('div', '', 'rx-assist-summary');
    const caption = node('div', '', 'rx-assist-total');
    const amount = node('bdi');
    amount.dir = 'ltr';
    amount.setAttribute('aria-live', 'polite');
    caption.append(node('span', shared.total), amount);
    const names = node('pre');
    names.dir = 'ltr';
    const note = node('p');
    const feedback = node('div', '', 'rx-assist-feedback');
    feedback.setAttribute('role', 'status');
    const actions = node('div', '', 'rx-check-actions');
    let contents = '';
    actions.append(control(t[6], async () => {
      try { await navigator.clipboard.writeText(contents); feedback.textContent = t[7]; }
      catch { feedback.textContent = t[19]; }
    }), control(t[8], () => {
      const url = URL.createObjectURL(new Blob(['\ufeff', contents], {type: 'text/plain;charset=utf-8'}));
      const a = node('a');
      a.href = url;
      a.download = 'recvx-1.0.99-' + lang + '.txt';
      a.click();
      setTimeout(() => URL.revokeObjectURL(url), 30000);
    }));
    list.append(caption, names, note, actions, feedback);
    const grid = node('div', '', 'rx-assist-grid');
    grid.append(discGroup, list);
    panel.append(heading, grid, localChecker(host, t, shared));
    if (!document.getElementById('options')) return;
    host.replaceChildren(panel);

    const options = document.getElementById('options');
    function update() {
      const selected = Array.from(options.querySelectorAll('input[type="checkbox"]'), box => box.checked);
      const dependencies = Boolean(selected[4]);
      dc[0].checked = dependencies || want[0];
      dc[0].disabled = dependencies;
      const imageNames = [ps2, ...discs.filter((_, i) => dc[i].checked)];
      const zips = packs.flatMap((group, i) => selected[i] ?
        group.map(key => packNames[key]) : []);
      const split = state.mirror === 'Gitee';
      const files = [...(split ? parts : [exe]), ...zips];
      amount.textContent = size(files.reduce((sum, name) => sum + downloads.get(name)[0], 0));
      names.textContent = files.join('\n');
      const lines = [split ? t[18] : '', selected[5] ? shared.d5 : '', dependencies ? shared.dc : ''].filter(Boolean);
      note.textContent = lines.join(' ');
      note.hidden = !lines.length;
      feedback.textContent = '';
      const downloadURL = split ? 'https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99' : state.mirror === 'Google Drive' ? document.querySelector('#drive a').href
        : 'https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99';
      const drive = document.querySelector('#packs a[href*="drive.google.com"]')?.href;
      contents = ['RECVX Native v1.0.99 · ' + t[0], shared.system, '', source.value + ' · ' + amount.textContent,
        downloadURL, ...(zips.length && drive ? [drive] : []), '', ...files, 'SHA256SUMS.txt', 'Verify-SHA256.cmd',
        '', ...lines, ...imageNames, ...(dc.some(box => box.checked) ? [shared.a2] : []),
        '', shared.install, '1. ' + shared.s1, '2. ' + shared.s2, '3. ' + shared.s3,
        ...(zips.length ? ['', shared.help] : []), ''].join('\r\n');
    }
    if (state.target) state.target.removeEventListener('change', state.update);
    state.target = options;
    state.update = update;
    options.addEventListener('change', update);
    source.onchange = () => { state.mirror = source.value; update(); };
    update();
  };
})();
