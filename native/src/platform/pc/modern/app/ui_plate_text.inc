// Same language order as RecvxUiLanguage and the PC menu catalog.
enum class Word {
    Exit, File, Map, Item, Equip, Use, Check, Combine, Auto, Multi, Manual, Equipment, Standard, Condition, List, Command, Storage, Security, Fine, Caution, Danger, Poison, Height, Weight, Blood, Data, Status, Change, SavePoint, Zoom, Redfield, Burnside, Albert, Count
};

const wchar_t *word(Word id)
{
    static constexpr const wchar_t *labels[][recvx_ui_columns]={
        /* Exit */ {L"EXIT",L"退出",L"戻る",L"退出",L"SORTIR",L"ZURÜCK",L"SALIR",L"ВЫХОД",L"나가기",L"ESCI",L"SAIR",L"WYJDŹ",L"ÇIK",L"ВИХІД",L"SALIR",L"SAIR",L"ZPĚT",L"خروج"},
        /* File */ {L"FILE",L"文件",L"ファイル",L"文件",L"DOSSIER",L"AKTEN",L"ARCHIVO",L"ФАЙЛЫ",L"파일",L"FILE",L"ARQUIVO",L"AKTA",L"DOSYA",L"ФАЙЛИ",L"ARCHIVO",L"FICHEIRO",L"SPISY",L"ملفات"},
        /* Map */ {L"MAP",L"地图",L"マップ",L"地圖",L"CARTE",L"KARTE",L"MAPA",L"КАРТА",L"지도",L"MAPPA",L"MAPA",L"MAPA",L"HARİTA",L"МАПА",L"MAPA",L"MAPA",L"MAPA",L"خريطة"},
        /* Item */ {L"ITEM",L"道具",L"アイテム",L"道具",L"OBJETS",L"ITEMS",L"OBJETOS",L"ВЕЩИ",L"아이템",L"OGGETTI",L"ITENS",L"ITEMY",L"EŞYA",L"РЕЧІ",L"OBJETOS",L"ITENS",L"VĚCI",L"أغراض"},
        /* Equip */ {L"EQUIP",L"装备",L"装備",L"裝備",L"ÉQUIPER",L"ANLEGEN",L"EQUIPAR",L"ВЗЯТЬ",L"장비",L"EQUIP.",L"EQUIPAR",L"ZAŁÓŻ",L"KUŞAN",L"ОСНАСТИТИ",L"EQUIPAR",L"EQUIPAR",L"VYBAVIT",L"تجهيز"},
        /* Use */ {L"USE",L"使用",L"使う",L"使用",L"UTILISER",L"NUTZEN",L"USAR",L"ПРИМЕНИТЬ",L"사용",L"USA",L"USAR",L"UŻYJ",L"KULLAN",L"ВЖИТИ",L"USAR",L"USAR",L"POUŽÍT",L"استخدام"},
        /* Check */ {L"CHECK",L"调查",L"調べる",L"調查",L"EXAMINER",L"PRÜFEN",L"EXAMINAR",L"ОСМОТР",L"조사",L"ESAMINA",L"EXAMINAR",L"ZBADAJ",L"İNCELE",L"ОГЛЯНУТИ",L"EXAMINAR",L"EXAMINAR",L"PROHLÉD.",L"فحص"},
        /* Combine */ {L"COMBINE",L"组合",L"組合せ",L"組合",L"COMBINER",L"KOMBIN.",L"COMBINAR",L"СОЕДИНИТЬ",L"조합",L"COMBINA",L"COMBINAR",L"POŁĄCZ",L"BİRLEŞTİR",L"ПОЄДНАТИ",L"COMBINAR",L"COMBINAR",L"SPOJIT",L"دمج"},
        /* Auto */ {L"BURST",L"连发",L"連射",L"連發",L"RAFALE",L"FEUERSTOSS",L"RÁFAGA",L"ОЧЕРЕДЬ",L"연사",L"RAFFICA",L"RAJADA",L"SERIA",L"SERİ",L"ЧЕРГА",L"RÁFAGA",L"RAJADA",L"DÁVKA",L"دفعة"},
        /* Multi */ {L"MULTI",L"多发",L"同時射撃",L"多發",L"SALVE",L"SALVE",L"SALVA",L"ЗАЛП",L"동시 발사",L"SALVA",L"SALVA",L"SALWA",L"ÇOKLU",L"ЗАЛП",L"SALVA",L"SALVA",L"SALVA",L"متعدد"},
        /* Manual */ {L"SINGLE",L"单发",L"単発",L"單發",L"COUP PAR COUP",L"EINZEL",L"TIRO ÚNICO",L"ОДИНОЧНЫЙ",L"단발",L"SINGOLO",L"TIRO ÚNICO",L"POJEDYNCZY",L"TEK",L"ОДИНОЧНИЙ",L"TIRO ÚNICO",L"TIRO ÚNICO",L"JEDNOTLIVĚ",L"مفرد"},
        /* Equipment */ {L"EQUIPMENT",L"当前装备",L"装備品",L"目前裝備",L"ÉQUIPEMENT",L"AUSRÜSTUNG",L"EQUIPO",L"СНАРЯЖЕНИЕ",L"장비",L"EQUIPAGGIO",L"EQUIPAMENTO",L"WYPOSAŻENIE",L"EKİPMAN",L"СПОРЯДЖЕННЯ",L"EQUIPO",L"EQUIPAMENTO",L"VÝBAVA",L"المعدات"},
        /* Standard */ {L"STANDARD",L"固定道具",L"標準装備",L"固定道具",L"STANDARD",L"STANDARD",L"ESTÁNDAR",L"ОСНОВНОЕ",L"기본 장비",L"STANDARD",L"PADRÃO",L"PODSTAWA",L"STANDART",L"БАЗОВЕ",L"ESTÁNDAR",L"PADRÃO",L"ZÁKLAD",L"أساسي"},
        /* Condition */ {L"CONDITION",L"健康状况",L"健康状態",L"健康狀況",L"SANTÉ",L"ZUSTAND",L"ESTADO",L"ЗДОРОВЬЕ",L"건강 상태",L"SALUTE",L"SAÚDE",L"ZDROWIE",L"SAĞLIK",L"ЗДОРОВ’Я",L"ESTADO",L"SAÚDE",L"ZDRAVÍ",L"الصحة"},
        /* List */ {L"ITEM LIST",L"道具栏",L"所持品",L"道具欄",L"INVENTAIRE",L"INVENTAR",L"INVENTARIO",L"ИНВЕНТАРЬ",L"소지품",L"INVENTARIO",L"INVENTÁRIO",L"EKWIPUNEK",L"ENVANTER",L"ІНВЕНТАР",L"INVENTARIO",L"INVENTÁRIO",L"INVENTÁŘ",L"الأغراض"},
        /* Command */ {L"COMMAND",L"操作",L"コマンド",L"操作",L"ACTION",L"BEFEHL",L"ACCIÓN",L"ДЕЙСТВИЕ",L"명령",L"AZIONE",L"AÇÃO",L"AKCJA",L"KOMUT",L"ДІЯ",L"ACCIÓN",L"AÇÃO",L"AKCE",L"أوامر"},
        /* Storage */ {L"ITEM BOX",L"道具箱",L"アイテムボックス",L"道具箱",L"COFFRE",L"ITEMBOX",L"BAÚL",L"ЯЩИК",L"아이템 상자",L"BAULE",L"BAÚ",L"SKRZYNIA",L"SANDIK",L"СКРИНЯ",L"BAÚL",L"BAÚ",L"TRUHLA",L"صندوق الأغراض"},
        /* Security */ {L"SECURITY BOX",L"安检箱",L"セキュリティボックス",L"安檢箱",L"CASIER DE SÉCURITÉ",L"SICHERHEITSBOX",L"CAJA DE SEGURIDAD",L"КАМЕРА ХРАНЕНИЯ",L"보안 보관함",L"CASSAFORTE",L"COFRE",L"SCHOWEK",L"EMANET KUTUSU",L"КАМЕРА СХОВУ",L"CAJA DE SEGURIDAD",L"COFRE",L"BEZPEČNOSTNÍ BOX",L"صندوق الأمان"},
        /* Fine */ {L"Fine",L"良好",L"正常",L"良好",L"Bien",L"Gut",L"Bien",L"Норма",L"양호",L"Bene",L"Bem",L"Dobrze",L"İyi",L"Добре",L"Bien",L"Bem",L"Dobré",L"جيد"},
        /* Caution */ {L"Caution",L"警告",L"注意",L"警告",L"Attention",L"Vorsicht",L"Cuidado",L"Внимание",L"주의",L"Attento",L"Cuidado",L"Uwaga",L"Dikkat",L"Увага",L"Cuidado",L"Cuidado",L"Pozor",L"حذر"},
        /* Danger */ {L"Danger",L"危险",L"危険",L"危險",L"Danger",L"Gefahr",L"Peligro",L"Опасно",L"위험",L"Pericolo",L"Perigo",L"Groźnie",L"Tehlike",L"Небезпека",L"Peligro",L"Perigo",L"Nebezpečí",L"خطر"},
        /* Poison */ {L"Poison",L"中毒",L"毒",L"中毒",L"Poison",L"Gift",L"Veneno",L"Яд",L"중독",L"Veleno",L"Veneno",L"Trucizna",L"Zehir",L"Отрута",L"Veneno",L"Veneno",L"Jed",L"تسمم"},
        /* Height */ {L"HEIGHT",L"身高",L"身長",L"身高",L"TAILLE",L"GRÖSSE",L"ALTURA",L"РОСТ",L"신장",L"ALTEZZA",L"ALTURA",L"WZROST",L"BOY",L"ЗРІСТ",L"ESTATURA",L"ALTURA",L"VÝŠKA",L"الطول"},
        /* Weight */ {L"WEIGHT",L"体重",L"体重",L"體重",L"POIDS",L"GEWICHT",L"PESO",L"ВЕС",L"체중",L"PESO",L"PESO",L"WAGA",L"KİLO",L"ВАГА",L"PESO",L"PESO",L"VÁHA",L"الوزن"},
        /* Blood */ {L"BLOOD TYPE",L"血型",L"血液型",L"血型",L"GR. SANGUIN",L"BLUTGRUPPE",L"GRUPO SANG.",L"ГРУППА КРОВИ",L"혈액형",L"GRUPPO SANG.",L"TIPO SANG.",L"GRUPA KRWI",L"KAN GRUBU",L"ГРУПА КРОВІ",L"TIPO DE SANGRE",L"GRUPO SANG.",L"KREVNÍ SKUP.",L"فصيلة الدم"},
        /* Data */ {L"DATA",L"资料",L"情報",L"資料",L"INFOS",L"DATEN",L"DATOS",L"ДАННЫЕ",L"정보",L"DATI",L"DADOS",L"DANE",L"BİLGİ",L"ДАНІ",L"DATOS",L"DADOS",L"DATA",L"بيانات"},
        /* Status */ {L"STATUS",L"状态",L"ステータス",L"狀態",L"ÉTAT",L"STATUS",L"ESTADO",L"СТАТУС",L"상태",L"STATO",L"ESTADO",L"STAN",L"DURUM",L"СТАН",L"ESTADO",L"ESTADO",L"STAV",L"الحالة"},
        /* Change */ {L"TO CHANGE",L"切换",L"切替",L"切換",L"CHANGER",L"WECHSELN",L"CAMBIAR",L"СМЕНИТЬ",L"전환",L"CAMBIA",L"TROCAR",L"ZMIEŃ",L"DEĞİŞTİR",L"ЗМІНИТИ",L"CAMBIAR",L"MUDAR",L"ZMĚNIT",L"تبديل"},
        /* SavePoint */ {L"SAVE POINT",L"存档点",L"セーブポイント",L"存檔點",L"SAUVEGARDE",L"SPEICHERPUNKT",L"GUARDAR",L"СОХРАНЕНИЕ",L"저장 지점",L"SALVATAGGIO",L"SALVAR",L"PUNKT ZAPISU",L"KAYIT NOKTASI",L"ЗБЕРЕЖЕННЯ",L"GUARDAR",L"GUARDAR",L"ULOŽENÍ",L"نقطة حفظ"},
        /* Zoom */ {L"ZOOM",L"缩放",L"ズーム",L"縮放",L"ZOOM",L"ZOOM",L"ZOOM",L"МАСШТАБ",L"확대",L"ZOOM",L"ZOOM",L"SKALA",L"YAKINLAŞ",L"МАСШТАБ",L"ZOOM",L"ZOOM",L"ZOOM",L"تكبير"},
        /* Redfield */ {L"Redfield",L"雷德菲尔德",L"レッドフィールド",L"雷德菲爾",L"Redfield",L"Redfield",L"Redfield",L"Редфилд",L"레드필드",L"Redfield",L"Redfield",L"Redfield",L"Redfield",L"Редфілд",L"Redfield",L"Redfield",L"Redfield",L"ريدفيلد"},
        /* Burnside */ {L"Burnside",L"伯恩赛德",L"バーンサイド",L"伯恩賽德",L"Burnside",L"Burnside",L"Burnside",L"Бернсайд",L"번사이드",L"Burnside",L"Burnside",L"Burnside",L"Burnside",L"Бернсайд",L"Burnside",L"Burnside",L"Burnside",L"بيرنسايد"},
        /* Albert */ {L"Albert",L"阿尔伯特",L"アルバート",L"亞伯特",L"Albert",L"Albert",L"Albert",L"Альберт",L"알버트",L"Albert",L"Albert",L"Albert",L"Albert",L"Альберт",L"Albert",L"Albert",L"Albert",L"ألبرت"},
    };
    static_assert(std::size(labels)==unsigned(Word::Count));
    return labels[unsigned(id)][unsigned(recvx_ui_language())-1u];
}
