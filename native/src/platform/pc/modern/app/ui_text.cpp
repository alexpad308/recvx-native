#include "platform/pc/modern/app/ui_text.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "platform/pc/modern/client_paths.h"
#include <usp10.h>
#include <algorithm>
#include <cwchar>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <cmath>
#include <cwctype>
#include <climits>
#include <utility>
#include <iterator>
#include <chrono>
#include "platform/pc/modern/app/ui_art.h"

namespace {
RecvxUiLanguage current = RecvxUiLanguage::Automatic;
RecvxSubtitleMode subtitle_mode = RecvxSubtitleMode::Automatic;
RecvxUiFonts configured_fonts;
uint64_t font_revision = 0;
std::vector<std::wstring> custom_font_files;
// PC-owned translations. No game binary, font or message payload is embedded.
const wchar_t *catalog[][recvx_ui_columns] = {
    {L"Press Start",L"按开始键",L"スタートボタンを押してください",L"按開始鍵",L"Appuyez sur Start",L"Start drücken",L"Pulsa Start",L"Нажмите Start",L"시작 버튼을 누르세요",L"Premi Start",L"Pressione Start",L"Naciśnij Start",L"Start’a bas",L"Натисніть Start",L"Presiona Start",L"Prime Start",L"Stiskni Start",L"اضغط على Start"},
    {L"LOAD GAME",L"读取存档",L"ロードゲーム",L"讀取存檔",L"CHARGER",L"LADEN",L"CARGAR",L"ЗАГРУЗИТЬ",L"불러오기",L"CARICA",L"CARREGAR",L"WCZYTAJ GRĘ",L"OYUN YÜKLE",L"ЗАВАНТАЖИТИ",L"CARGAR PARTIDA",L"CARREGAR JOGO",L"NAČÍST HRU",L"تحميل اللعبة"},
    {L"NEW GAME",L"开始游戏",L"ニューゲーム",L"開始遊戲",L"NOUVEAU JEU",L"NEUES SPIEL",L"NUEVA PARTIDA",L"НОВАЯ ИГРА",L"새 게임",L"NUOVA PARTITA",L"NOVO JOGO",L"NOWA GRA",L"YENİ OYUN",L"НОВА ГРА",L"NUEVA PARTIDA",L"NOVO JOGO",L"NOVÁ HRA",L"لعبة جديدة"},
    {L"OPTIONS",L"选项",L"オプション",L"選項",L"OPTIONS",L"OPTIONEN",L"OPCIONES",L"НАСТРОЙКИ",L"설정",L"OPZIONI",L"OPÇÕES",L"OPCJE",L"SEÇENEKLER",L"НАЛАШТУВАННЯ",L"OPCIONES",L"OPÇÕES",L"MOŽNOSTI",L"الخيارات"},
    {L"EXTRA MODES",L"额外模式",L"エクストラモード",L"額外模式",L"MODES BONUS",L"EXTRAMODI",L"MODOS EXTRA",L"ДОП. РЕЖИМЫ",L"추가 모드",L"MODALITÀ EXTRA",L"MODOS EXTRAS",L"TRYBY DODATKOWE",L"EK MODLAR",L"ДОДАТКОВІ РЕЖИМИ",L"MODOS EXTRA",L"MODOS EXTRA",L"DALŠÍ REŽIMY",L"أطوار إضافية"},
    {L"SELECT DIFFICULTY",L"选择难度",L"難易度を選んでください",L"選擇難度",L"DIFFICULTÉ",L"SCHWIERIGKEIT",L"DIFICULTAD",L"СЛОЖНОСТЬ",L"난이도 선택",L"DIFFICOLTÀ",L"DIFICULDADE",L"POZIOM TRUDNOŚCI",L"ZORLUK SEÇ",L"СКЛАДНІСТЬ",L"DIFICULTAD",L"DIFICULDADE",L"OBTÍŽNOST",L"مستوى الصعوبة"},
    {L"VERY EASY",L"非常简单",L"ベリーイージー",L"非常簡單",L"TRÈS FACILE",L"SEHR LEICHT",L"MUY FÁCIL",L"ОЧЕНЬ ЛЕГКО",L"매우 쉬움",L"MOLTO FACILE",L"MUITO FÁCIL",L"BARDZO ŁATWY",L"ÇOK KOLAY",L"ДУЖЕ ЛЕГКО",L"MUY FÁCIL",L"MUITO FÁCIL",L"VELMI LEHKÁ",L"سهل جدًا"},
    {L"EASY",L"简单",L"イージー",L"簡單",L"FACILE",L"LEICHT",L"FÁCIL",L"ЛЕГКО",L"쉬움",L"FACILE",L"FÁCIL",L"ŁATWY",L"KOLAY",L"ЛЕГКО",L"FÁCIL",L"FÁCIL",L"LEHKÁ",L"سهل"},
    {L"NORMAL",L"普通",L"ノーマル",L"普通",L"NORMAL",L"NORMAL",L"NORMAL",L"НОРМАЛЬНО",L"보통",L"NORMALE",L"NORMAL",L"NORMALNY",L"NORMAL",L"ЗВИЧАЙНО",L"NORMAL",L"NORMAL",L"NORMÁLNÍ",L"عادي"},
    {L"HARD",L"困难",L"ハード",L"困難",L"DIFFICILE",L"SCHWER",L"DIFÍCIL",L"СЛОЖНО",L"어려움",L"DIFFICILE",L"DIFÍCIL",L"TRUDNY",L"ZOR",L"СКЛАДНО",L"DIFÍCIL",L"DIFÍCIL",L"TĚŽKÁ",L"صعب"},
    {L"SAVE GAME",L"保存游戏",L"セーブゲーム",L"儲存遊戲",L"SAUVEGARDER",L"SPEICHERN",L"GUARDAR",L"СОХРАНИТЬ",L"저장하기",L"SALVA PARTITA",L"SALVAR JOGO",L"ZAPISZ GRĘ",L"OYUNU KAYDET",L"ЗБЕРЕГТИ ГРУ",L"GUARDAR PARTIDA",L"GUARDAR JOGO",L"ULOŽIT HRU",L"حفظ اللعبة"},
    {L"Slot",L"存档位",L"スロット",L"存檔欄位",L"Emplacement",L"Platz",L"Ranura",L"Ячейка",L"슬롯",L"Slot",L"Espaço",L"Miejsce",L"Yuva",L"Комірка",L"Espacio",L"Espaço",L"Pozice",L"الخانة"},
    {L"EMPTY SLOT",L"空存档位",L"空きスロット",L"空存檔欄位",L"EMPLACEMENT VIDE",L"LEERER PLATZ",L"RANURA VACÍA",L"ПУСТО",L"빈 슬롯",L"SLOT VUOTO",L"ESPAÇO VAZIO",L"PUSTE MIEJSCE",L"BOŞ YUVA",L"ПОРОЖНЬО",L"ESPACIO VACÍO",L"ESPAÇO VAZIO",L"VOLNÁ POZICE",L"خانة فارغة"},
    {L"DAMAGED SAVE",L"存档已损坏",L"破損したセーブデータ",L"存檔已損壞",L"SAUVEGARDE ENDOMMAGÉE",L"SPIELSTAND BESCHÄDIGT",L"PARTIDA DAÑADA",L"ДАННЫЕ ПОВРЕЖДЕНЫ",L"손상된 데이터",L"DATI DANNEGGIATI",L"DADOS CORROMPIDOS",L"USZKODZONY ZAPIS",L"BOZUK KAYIT",L"ДАНІ ПОШКОДЖЕНО",L"DATOS DAÑADOS",L"DADOS DANIFICADOS",L"POŠKOZENÁ DATA",L"بيانات تالفة"},
    {L"UNAVAILABLE",L"无法访问",L"使用できません",L"無法存取",L"INDISPONIBLE",L"NICHT VERFÜGBAR",L"NO DISPONIBLE",L"НЕДОСТУПНО",L"사용 불가",L"NON DISPONIBILE",L"INDISPONÍVEL",L"NIEDOSTĘPNE",L"KULLANILAMIYOR",L"НЕДОСТУПНО",L"NO DISPONIBLE",L"INDISPONÍVEL",L"NEDOSTUPNÉ",L"غير متاح"},
    {L"Yes",L"是",L"はい",L"是",L"Oui",L"Ja",L"Sí",L"Да",L"예",L"Sì",L"Sim",L"Tak",L"Evet",L"Так",L"Sí",L"Sim",L"Ano",L"نعم"}, {L"No",L"否",L"いいえ",L"否",L"Non",L"Nein",L"No",L"Нет",L"아니요",L"No",L"Não",L"Nie",L"Hayır",L"Ні",L"No",L"Não",L"Ne",L"لا"},
    {L"Load this save?",L"读取此存档？",L"このデータをロードしますか？",L"讀取此存檔？",L"Charger cette partie ?",L"Spielstand laden?",L"¿Cargar esta partida?",L"Загрузить игру?",L"이 데이터를 불러올까요?",L"Caricare la partita?",L"Carregar este jogo?",L"Wczytać tę grę?",L"Bu kayıt yüklensin mi?",L"Завантажити цю гру?",L"¿Cargar esta partida?",L"Carregar este jogo?",L"Načíst tuto hru?",L"هل تريد تحميل هذه اللعبة؟"},
    {L"Overwrite this save?",L"覆盖此存档？",L"このデータに上書きしますか？",L"覆寫此存檔？",L"Écraser cette sauvegarde ?",L"Spielstand überschreiben?",L"¿Sobrescribir esta partida?",L"Перезаписать сохранение?",L"이 데이터에 덮어쓸까요?",L"Sovrascrivere la partita?",L"Sobrescrever este jogo?",L"Nadpisać ten zapis?",L"Kaydın üzerine yazılsın mı?",L"Перезаписати збереження?",L"¿Sobrescribir esta partida?",L"Substituir este jogo guardado?",L"Přepsat uloženou hru?",L"هل تريد استبدال الحفظ السابق؟"},
    {L"Save to this slot?",L"保存到此存档位？",L"このスロットにセーブしますか？",L"儲存到此存檔欄位？",L"Sauvegarder ici ?",L"Hier speichern?",L"¿Guardar aquí?",L"Сохранить в этой ячейке?",L"이 슬롯에 저장할까요?",L"Salvare in questo slot?",L"Salvar neste espaço?",L"Zapisać grę w tym miejscu?",L"Oyun bu yuvaya kaydedilsin mi?",L"Зберегти гру в цій комірці?",L"¿Guardar en este espacio?",L"Guardar neste espaço?",L"Uložit hru na tuto pozici?",L"هل تريد الحفظ في هذه الخانة؟"},
    {L"Loading game. Please wait...",L"正在读取存档，请稍候…",L"ロード中です。しばらくお待ちください。",L"正在讀取存檔，請稍候…",L"Chargement en cours…",L"Spiel wird geladen…",L"Cargando partida…",L"Загрузка игры…",L"불러오는 중입니다. 잠시 기다려 주세요.",L"Caricamento in corso. Attendi…",L"Carregando. Aguarde…",L"Wczytywanie gry. Czekaj…",L"Oyun yükleniyor. Bekle…",L"Завантаження гри. Зачекайте…",L"Cargando partida. Espera…",L"A carregar o jogo. Aguarda…",L"Načítání hry. Čekej…",L"جارٍ تحميل اللعبة. يرجى الانتظار…"},
    {L"Saving game. Please wait...",L"正在保存游戏，请稍候…",L"セーブ中です。しばらくお待ちください。",L"正在儲存遊戲，請稍候…",L"Sauvegarde en cours…",L"Spiel wird gespeichert…",L"Guardando partida…",L"Сохранение игры…",L"저장 중입니다. 잠시 기다려 주세요.",L"Salvataggio in corso. Attendi…",L"Salvando. Aguarde…",L"Zapisywanie gry. Czekaj…",L"Oyun kaydediliyor. Bekle…",L"Збереження гри. Зачекайте…",L"Guardando partida. Espera…",L"A guardar o jogo. Aguarda…",L"Ukládání hry. Čekej…",L"جارٍ حفظ اللعبة. يرجى الانتظار…"},
    {L"Please keep the game open.",L"请勿关闭游戏",L"ゲームを終了しないでください。",L"請勿關閉遊戲",L"Ne fermez pas le jeu.",L"Spiel bitte nicht beenden.",L"No cierres el juego.",L"Не закрывайте игру.",L"게임을 종료하지 마세요.",L"Non chiudere il gioco.",L"Não feche o jogo.",L"Nie zamykaj gry.",L"Oyunu kapatma.",L"Не закривайте гру.",L"No cierres el juego.",L"Não feches o jogo.",L"Nezavírej hru.",L"لا تغلق اللعبة."},
    {L"Game saved. Updating slot...",L"保存成功，正在更新存档位…",L"セーブしました。表示を更新しています...",L"儲存成功，正在更新存檔欄位…",L"Partie sauvegardée. Mise à jour…",L"Gespeichert. Aktualisiere Liste…",L"Partida guardada. Actualizando…",L"Игра сохранена. Обновление списка…",L"저장 완료. 슬롯 갱신 중…",L"Partita salvata. Aggiornamento slot…",L"Jogo salvo. Atualizando…",L"Zapisano grę. Aktualizowanie…",L"Oyun kaydedildi. Yuva güncelleniyor…",L"Гру збережено. Оновлення…",L"Partida guardada. Actualizando…",L"Jogo guardado. A atualizar…",L"Hra uložena. Aktualizace…",L"حُفظت اللعبة. جارٍ التحديث…"},
    {L"Save loaded.",L"存档读取完成",L"ロードが完了しました。",L"存檔讀取完成",L"Partie chargée.",L"Spiel geladen.",L"Partida cargada.",L"Игра загружена.",L"불러왔습니다.",L"Partita caricata.",L"Jogo carregado.",L"Wczytano grę.",L"Oyun yüklendi.",L"Гру завантажено.",L"Partida cargada.",L"Jogo carregado.",L"Hra načtena.",L"تم تحميل اللعبة."},
    {L"Game saved.",L"游戏已保存",L"セーブが完了しました。",L"遊戲已儲存",L"Partie sauvegardée.",L"Spiel gespeichert.",L"Partida guardada.",L"Игра сохранена.",L"저장했습니다.",L"Partita salvata.",L"Jogo salvo.",L"Zapisano grę.",L"Oyun kaydedildi.",L"Гру збережено.",L"Partida guardada.",L"Jogo guardado.",L"Hra uložena.",L"تم حفظ اللعبة."},
    {L"This slot is empty.",L"此存档位为空",L"このスロットにはデータがありません。",L"此存檔欄位為空",L"Cet emplacement est vide.",L"Dieser Platz ist leer.",L"Esta ranura está vacía.",L"Эта ячейка пуста.",L"빈 슬롯입니다.",L"Lo slot è vuoto.",L"Este espaço está vazio.",L"To miejsce jest puste.",L"Bu yuva boş.",L"Ця комірка порожня.",L"Este espacio está vacío.",L"Este espaço está vazio.",L"Tato pozice je prázdná.",L"هذه الخانة فارغة."},
    {L"This save is damaged.",L"此存档已损坏",L"このセーブデータは破損しています。",L"此存檔已損壞",L"Sauvegarde endommagée.",L"Spielstand beschädigt.",L"La partida está dañada.",L"Сохранение повреждено.",L"저장 데이터가 손상되었습니다.",L"I dati sono danneggiati.",L"Os dados estão corrompidos.",L"Ten zapis jest uszkodzony.",L"Bu kayıt bozuk.",L"Дані збереження пошкоджено.",L"Los datos están dañados.",L"Os dados estão danificados.",L"Uložená hra je poškozená.",L"بيانات الحفظ تالفة."},
    {L"Unable to load this save.",L"无法读取此存档",L"このデータをロードできません。",L"無法讀取此存檔",L"Chargement impossible.",L"Laden fehlgeschlagen.",L"No se ha podido cargar.",L"Не удалось загрузить игру.",L"데이터를 불러올 수 없습니다.",L"Impossibile caricare la partita.",L"Não foi possível carregar o jogo.",L"Nie można wczytać gry.",L"Oyun yüklenemedi.",L"Не вдалося завантажити гру.",L"No se pudo cargar la partida.",L"Não foi possível carregar o jogo.",L"Hru nelze načíst.",L"تعذر تحميل اللعبة."},
    {L"Unable to save. Check the save folder.",L"无法保存，请检查存档文件夹",L"セーブできません。保存フォルダーを確認してください。",L"無法儲存，請檢查存檔資料夾",L"Échec. Vérifiez le dossier de sauvegarde.",L"Speichern fehlgeschlagen. Ordner prüfen.",L"Error al guardar. Comprueba la carpeta.",L"Ошибка записи. Проверьте папку сохранений.",L"저장할 수 없습니다. 저장 폴더를 확인하세요.",L"Salvataggio fallito. Controlla la cartella.",L"Erro ao salvar. Verifique a pasta de jogos salvos.",L"Błąd zapisu. Sprawdź folder zapisów.",L"Kayıt başarısız. Kayıt klasörünü kontrol et.",L"Помилка запису. Перевірте теку збережень.",L"Error al guardar. Revisa la carpeta de guardado.",L"Erro ao guardar. Verifica a pasta de gravações.",L"Chyba ukládání. Zkontroluj složku s uloženými hrami.",L"تعذر الحفظ. تحقق من مجلد الحفظ."},
    {L"Press {key} again to return to the title screen.",L"再次按 {key} 返回标题界面",L"もう一度 {key} を押すとタイトルに戻ります。",L"再次按 {key} 返回標題介面",L"Rappuyez sur {key} pour revenir au titre.",L"Erneut {key} drücken für das Titelmenü.",L"Pulsa {key} otra vez para ir al título.",L"Нажмите {key} ещё раз для выхода в меню.",L"{key} 키를 다시 누르면 타이틀로 돌아갑니다.",L"Premi di nuovo {key} per tornare al titolo.",L"Pressione {key} de novo para voltar ao título.",L"Naciśnij ponownie {key}, aby wrócić do menu.",L"Başlığa dönmek için tekrar {key} tuşuna bas.",L"Ще раз натисніть {key}, щоб вийти в меню.",L"Presiona {key} otra vez para volver al inicio.",L"Prime {key} de novo para voltar ao título.",L"Dalším stiskem {key} se vrátíš do nabídky.",L"اضغط على {key} مجددًا للعودة إلى شاشة العنوان."},
    {L"Press {key} again to exit the game.",L"再次按 {key} 退出游戏",L"もう一度 {key} を押すとゲームを終了します。",L"再次按 {key} 退出遊戲",L"Rappuyez sur {key} pour quitter le jeu.",L"Erneut {key} drücken zum Beenden.",L"Pulsa {key} otra vez para salir.",L"Нажмите {key} ещё раз для выхода из игры.",L"{key} 키를 다시 누르면 게임을 종료합니다.",L"Premi di nuovo {key} per uscire.",L"Pressione {key} de novo para sair do jogo.",L"Naciśnij ponownie {key}, aby wyjść z gry.",L"Çıkmak için tekrar {key} tuşuna bas.",L"Ще раз натисніть {key}, щоб вийти з гри.",L"Presiona {key} otra vez para salir.",L"Prime {key} de novo para sair do jogo.",L"Dalším stiskem {key} ukončíš hru.",L"اضغط على {key} مجددًا للخروج من اللعبة."},
    {L"Press any other key to resume the game.",L"按其他任意键继续游戏",L"ほかのキーを押すとゲームを再開します。",L"按其他任意鍵繼續遊戲",L"Autre touche pour continuer.",L"Andere Taste zum Fortsetzen.",L"Otra tecla para continuar.",L"Любая другая клавиша — продолжить.",L"다른 키를 누르면 게임을 계속합니다.",L"Premi un altro tasto per riprendere.",L"Pressione outra tecla para continuar.",L"Naciśnij inny klawisz, aby wznowić grę.",L"Devam etmek için başka bir tuşa bas.",L"Інша клавіша продовжить гру.",L"Presiona otra tecla para continuar.",L"Prime outra tecla para continuar.",L"Jinou klávesou budeš pokračovat.",L"اضغط على أي مفتاح آخر للمتابعة."},
    {L"Press any other key to return to the title screen.",L"按其他任意键返回标题界面",L"ほかのキーを押すとタイトル画面に戻ります。",L"按其他任意鍵返回標題介面",L"Autre touche pour revenir au titre.",L"Andere Taste für das Titelmenü.",L"Otra tecla para volver al título.",L"Любая другая клавиша — в меню.",L"다른 키를 누르면 타이틀로 돌아갑니다.",L"Premi un altro tasto per tornare al titolo.",L"Pressione outra tecla para voltar ao título.",L"Inny klawisz przywróci ekran tytułowy.",L"Başlığa dönmek için başka bir tuşa bas.",L"Інша клавіша поверне до головного меню.",L"Presiona otra tecla para volver al inicio.",L"Prime outra tecla para voltar ao título.",L"Jinou klávesou se vrátíš do nabídky.",L"اضغط على أي مفتاح آخر للعودة إلى شاشة العنوان."},
    {L"Unsaved progress will be lost.",L"尚未保存的进度将会丢失",L"セーブしていない進行状況は失われます。",L"尚未儲存的進度將會遺失",L"La progression non sauvegardée sera perdue.",L"Ungespeicherter Fortschritt geht verloren.",L"Se perderá el progreso sin guardar.",L"Несохранённый прогресс будет потерян.",L"저장하지 않은 진행 상황은 사라집니다.",L"I progressi non salvati andranno persi.",L"O progresso não salvo será perdido.",L"Niezapisane postępy zostaną utracone.",L"Kaydedilmemiş ilerleme kaybolacak.",L"Незбережений поступ буде втрачено.",L"Perderás el progreso que no hayas guardado.",L"O progresso não guardado será perdido.",L"Neuložený postup bude ztracen.",L"ستفقد كل تقدم لم تحفظه."},
    {L"Retry?",L"再试一次？",L"もう一度プレイしますか？",L"再試一次？",L"Réessayer ?",L"Noch einmal?",L"¿Reintentar?",L"Попробовать снова?",L"다시 도전할까요?",L"Riprovare?",L"Tentar de novo?",L"Spróbować ponownie?",L"Tekrar denensin mi?",L"Спробувати знову?",L"¿Volver a intentar?",L"Tentar novamente?",L"Zkusit znovu?",L"هل تريد المحاولة مجددًا؟"},
    {L"DEMO PLAY",L"游戏演示",L"デモプレイ",L"遊戲演示",L"DÉMONSTRATION",L"SPIELDEMO",L"DEMOSTRACIÓN",L"ДЕМОНСТРАЦИЯ",L"데모 플레이",L"DIMOSTRAZIONE",L"DEMONSTRAÇÃO",L"POKAZ GRY",L"OYUN DEMOSU",L"ДЕМОНСТРАЦІЯ",L"DEMOSTRACIÓN",L"DEMONSTRAÇÃO",L"UKÁZKA HRY",L"عرض توضيحي للعب"},
    {L"BATTLE GAME",L"战斗模式",L"バトルゲーム",L"戰鬥模式",L"MODE COMBAT",L"KAMPFMODUS",L"MODO BATALLA",L"БОЕВОЙ РЕЖИМ",L"배틀 게임",L"MODALITÀ BATTAGLIA",L"MODO BATALHA",L"TRYB WALKI",L"SAVAŞ MODU",L"БОЙОВИЙ РЕЖИМ",L"MODO BATALLA",L"MODO BATALHA",L"BOJOVÝ REŽIM",L"نمط القتال"},
    {L"MERCENARIES",L"佣兵模式",L"マーセナリーズ",L"傭兵模式",L"MERCENAIRES",L"SÖLDNER",L"MERCENARIOS",L"НАЁМНИКИ",L"용병 모드",L"MERCENARI",L"MERCENÁRIOS",L"NAJEMNICY",L"PARALI ASKERLER",L"НАЙМАНЦІ",L"MERCENARIOS",L"MERCENÁRIOS",L"ŽOLDÁCI",L"المرتزقة"},
    {L"Not yet available",L"暂未开放",L"現在は利用できません",L"暫未開放",L"Pas encore disponible",L"Noch nicht verfügbar",L"Aún no disponible",L"Пока недоступно",L"아직 이용할 수 없습니다",L"Non ancora disponibile",L"Ainda indisponível",L"Jeszcze niedostępne",L"Henüz kullanılamıyor",L"Поки недоступно",L"Aún no disponible",L"Ainda indisponível",L"Zatím nedostupné",L"غير متاح حاليًا"},
    {L"Wesker",L"威斯克",L"ウェスカー",L"威斯卡",L"Wesker",L"Wesker",L"Wesker",L"Вескер",L"웨스커",L"Wesker",L"Wesker",L"Wesker",L"Wesker",L"Вескер",L"Wesker",L"Wesker",L"Wesker",L"ويسكر"},
    {L"Racing",L"赛车服",L"レースクイーン",L"賽車服",L"Course",L"Rennanzug",L"Carreras",L"Гонки",L"레이싱",L"Da gara",L"Corrida",L"Wyścigowy",L"Yarış",L"Перегони",L"Carreras",L"Corrida",L"Závodní",L"السباق"},
    {L"Select",L"选择",L"選択",L"選擇",L"Choisir",L"Auswahl",L"Elegir",L"Выбор",L"선택",L"Seleziona",L"Seleção",L"Wybór",L"Seç",L"Вибір",L"Elegir",L"Seleção",L"Výběr",L"الاختيار"},
    {L"Confirm",L"确认",L"決定",L"確認",L"Valider",L"Bestätigen",L"Aceptar",L"Принять",L"확인",L"Conferma",L"Confirmar",L"Zatwierdź",L"Onayla",L"Прийняти",L"Aceptar",L"Confirmar",L"Potvrdit",L"تأكيد"},
    {L"Back",L"返回",L"戻る",L"返回",L"Retour",L"Zurück",L"Volver",L"Назад",L"뒤로",L"Indietro",L"Voltar",L"Wstecz",L"Geri",L"Назад",L"Volver",L"Voltar",L"Zpět",L"رجوع"},
    // Play style labels
    {L"EXIT GAME",L"退出游戏",L"ゲーム終了",L"退出遊戲",L"QUITTER LE JEU",L"SPIEL BEENDEN",L"SALIR DEL JUEGO",L"ВЫЙТИ ИЗ ИГРЫ",L"게임 종료",L"ESCI DAL GIOCO",L"SAIR DO JOGO",L"WYJDŹ Z GRY",L"OYUNDAN ÇIK",L"ВИЙТИ З ГРИ",L"SALIR DEL JUEGO",L"SAIR DO JOGO",L"UKONČIT HRU",L"الخروج من اللعبة"},
    {L"Classic",L"经典模式",L"クラシック",L"經典模式",L"Classique",L"Klassisch",L"Clásico",L"Классика",L"클래식",L"Classica",L"Clássico",L"Klasyczny",L"Klasik",L"Класичний",L"Clásico",L"Clássico",L"Klasický",L"كلاسيكي"},
    {L"Modern",L"现代模式",L"モダン",L"現代模式",L"Moderne",L"Modern",L"Moderno",L"Современный",L"모던",L"Moderna",L"Moderno",L"Nowoczesny",L"Modern",L"Сучасний",L"Moderno",L"Moderno",L"Moderní",L"حديث"},
    {L"Classic · Fixed cameras, 3D stick and tank controls",L"经典模式　固定视角，摇杆 3D 移动，方向键坦克式移动",L"クラシック　固定カメラ、スティックで3D移動、方向キーでラジコン操作",L"經典模式　固定視角，搖桿 3D 移動，方向鍵坦克式移動",L"Classique · Caméras fixes, stick 3D et commandes tank",L"Klassisch · Feste Kameras, 3D-Stick und Panzersteuerung",L"Clásico · Cámaras fijas, palanca 3D y control tipo tanque",L"Классика · Фиксированная камера, 3D-стик и танковое управление",L"클래식 · 고정 시점, 스틱 3D 이동 및 탱크 조작",L"Classica · Telecamere fisse, levetta 3D e comandi tank",L"Clássico · Câmeras fixas, direcional 3D e controle de tanque",L"Klasyczny · Stała kamera, drążek 3D i sterowanie czołgowe",L"Klasik · Sabit kamera, 3B çubuk ve tank kontrolleri",L"Класичний · Фіксована камера, 3D-стік і танкове керування",L"Clásico · Cámaras fijas, palanca 3D y control tipo tanque",L"Clássico · Câmaras fixas, manípulo 3D e controlo de tanque",L"Klasický · Pevná kamera, 3D páčka a tankové ovládání",L"كلاسيكي · كاميرا ثابتة وحركة ثلاثية الأبعاد بالعصا وتحكم تقليدي"},
    {L"Modern · Over-the-shoulder camera, free 3D movement and shooting",L"现代模式　第三人称越肩视角，自由 3D 移动和射击",L"モダン　肩越しの三人称視点で自由に移動・射撃",L"現代模式　第三人稱越肩視角，自由 3D 移動和射擊",L"Moderne · Vue à l’épaule, déplacement et tir libres en 3D",L"Modern · Schulterkamera, freie Bewegung und Schießen in 3D",L"Moderno · Vista al hombro, movimiento y disparo libres en 3D",L"Современный · Вид из-за плеча, свободное движение и стрельба в 3D",L"모던 · 어깨 너머 시점과 자유로운 3D 이동 및 사격",L"Moderna · Visuale da spalla, movimento e tiro liberi in 3D",L"Moderno · Visão de ombro, movimento e tiro livres em 3D",L"Nowoczesny · Widok zza ramienia, swobodny ruch i strzały w 3D",L"Modern · Omuz kamerası, 3B serbest hareket ve ateş",L"Сучасний · Вид з-за плеча, вільний рух і стрільба в 3D",L"Moderno · Vista al hombro, movimiento y disparo libres en 3D",L"Moderno · Vista de ombro, movimento e disparo livres em 3D",L"Moderní · Pohled přes rameno, volný pohyb a střelba ve 3D",L"حديث · رؤية فوق الكتف وحركة وإطلاق نار بحرية في فضاء ثلاثي الأبعاد"},
    {L"First person",L"第一人称",L"一人称",L"第一人稱",L"1re personne",L"Ego-Ansicht",L"Primera persona",L"От 1-го лица",L"1인칭",L"Prima persona",L"Primeira pessoa",L"Pierwsza osoba",L"Birinci şahıs",L"Від 1-ї особи",L"Primera persona",L"Primeira pessoa",L"První osoba",L"الشخص الأول"},
    {L"Third person · Classic",L"第三人称经典",L"三人称・クラシック",L"第三人稱經典",L"3e pers. classique",L"3. Person klassisch",L"3.ª pers. clásica",L"3-е лицо · Классика",L"3인칭 클래식",L"3ª pers. classica",L"3ª pessoa clássica",L"TPP klasyczny",L"Üçüncü şahıs klasik",L"3-я особа · Класика",L"3.ª pers. clásica",L"3.ª pessoa clássica",L"3. osoba klasická",L"الثالث الكلاسيكي"},
    {L"Third person · Modern",L"第三人称现代",L"三人称・モダン",L"第三人稱現代",L"3e pers. moderne",L"3. Person modern",L"3.ª pers. moderna",L"3-е лицо · Соврем.",L"3인칭 모던",L"3ª pers. moderna",L"3ª pessoa moderna",L"TPP nowoczesny",L"Üçüncü şahıs modern",L"3-я особа · Сучасний",L"3.ª pers. moderna",L"3.ª pessoa moderna",L"3. osoba moderní",L"الثالث الحديث"},
    {L"Mixed / unknown",L"混合／未记录",L"混在・記録なし",L"混合／未記錄",L"Mixte / inconnue",L"Gemischt / unbek.",L"Mixta / sin datos",L"Смеш. / нет данных",L"혼합 / 미기록",L"Mista / ignota",L"Mista / sem dados",L"Różne / brak danych",L"Karma / belirsiz",L"Змішана / невідома",L"Mixta / sin datos",L"Mista / sem dados",L"Smíšená / neznámá",L"مختلط أو غير مسجّل"},
};
static_assert(sizeof(catalog)/sizeof(catalog[0]) == unsigned(RecvxUiText::Count));
const wchar_t *players[][recvx_ui_columns] = {
    {L"Claire",L"克莱尔",L"クレア",L"克蕾兒",L"Claire",L"Claire",L"Claire",L"Клэр",L"클레어",L"Claire",L"Claire",L"Claire",L"Claire",L"Клер",L"Claire",L"Claire",L"Claire",L"كلير"}, {L"Chris",L"克里斯",L"クリス",L"克里斯",L"Chris",L"Chris",L"Chris",L"Крис",L"크리스",L"Chris",L"Chris",L"Chris",L"Chris",L"Кріс",L"Chris",L"Chris",L"Chris",L"كريس"},
    {L"Steve",L"史蒂夫",L"スティーブ",L"史提夫",L"Steve",L"Steve",L"Steve",L"Стив",L"스티브",L"Steve",L"Steve",L"Steve",L"Steve",L"Стів",L"Steve",L"Steve",L"Steve",L"ستيف"}, {L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L""}
};
// Same18 identities as McSaveFile messages216..233; wording is PC-localized.
const wchar_t *rooms[][recvx_ui_columns] = {
    {L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L"",L""},
    {L"Prison: front",L"监狱：管理室前",L"刑務所：正面",L"監獄：管理室前",L"Prison : entrée",L"Gefängnis: Eingang",L"Prisión: entrada",L"Тюрьма: вход",L"형무소 관리실 앞",L"Prigione: ingresso",L"Prisão: entrada",L"Więzienie: wejście",L"Hapishane: giriş",L"В’язниця: вхід",L"Prisión: entrada",L"Prisão: entrada",L"Věznice: vchod",L"السجن: المدخل"},
    {L"Palace: S.Room",L"公邸：秘书室",L"公邸：セーブルーム",L"公邸：秘書室",L"Palais : secrétariat",L"Palast: Sekretariat",L"Palacio: secretaría",L"Дворец: приёмная",L"공저 비서실",L"Palazzo: segreteria",L"Palácio: secretaria",L"Pałac: sekretariat",L"Saray: sekreterlik",L"Палац: приймальня",L"Palacio: secretaría",L"Palácio: secretaria",L"Palác: sekretariát",L"القصر: مكتب السكرتير"},
    {L"T. Facility: RR",L"训练所：休息室",L"訓練所：RR",L"訓練所：休息室",L"Centre : salle de repos",L"Übungsgelände: Ruheraum",L"Centro: sala de descanso",L"Центр: комната отдыха",L"훈련소 휴게실",L"Centro: sala relax",L"Centro: sala de descanso",L"Ośrodek: pokój socjalny",L"Merkez: dinlenme odası",L"Центр: кімната відпочинку",L"Centro: sala de descanso",L"Centro: sala de descanso",L"Středisko: odpočívárna",L"المركز: الاستراحة"},
    {L"Transport: cockpit",L"运输机：驾驶舱",L"輸送機：操縦室",L"運輸機：駕駛艙",L"Avion : cockpit",L"Transporter: Cockpit",L"Avión: cabina",L"Самолёт: кабина",L"수송기 조종실",L"Aereo: cabina",L"Avião: cabine",L"Samolot: kokpit",L"Uçak: kokpit",L"Літак: кабіна",L"Avión: cabina",L"Avião: cabina",L"Letoun: kokpit",L"الطائرة: قمرة القيادة"},
    {L"Ant. Base: CR",L"南极基地：所长室",L"南極基地：CR",L"南極基地：所長室",L"Base : bureau du directeur",L"Polarbasis: Leitung",L"Base: despacho del jefe",L"База: кабинет начальника",L"남극 기지 소장실",L"Base: direzione",L"Base: diretoria",L"Baza: gabinet szefa",L"Üs: müdür odası",L"База: кабінет директора",L"Base: oficina del director",L"Base: direção",L"Základna: ředitelna",L"القاعدة: مكتب المدير"},
    {L"T. Facility: CR",L"训练所：所长室",L"訓練所：CR",L"訓練所：所長室",L"Centre : direction",L"Übungsgelände: Leitung",L"Centro: despacho del jefe",L"Центр: кабинет начальника",L"훈련소 소장실",L"Centro: direzione",L"Centro: diretoria",L"Ośrodek: gabinet szefa",L"Merkez: müdür odası",L"Центр: кабінет директора",L"Centro: dirección",L"Centro: direção",L"Středisko: ředitelna",L"المركز: مكتب المدير"},
    {L"T. Facility: underground",L"训练所：地下墓地",L"訓練所：地下",L"訓練所：地下墓地",L"Centre : cimetière souterrain",L"Übungsgelände: Gruft",L"Centro: cripta",L"Центр: склеп",L"훈련소 지하 묘지",L"Centro: cripta",L"Centro: cripta",L"Ośrodek: krypta",L"Merkez: yer altı mezarlığı",L"Центр: склеп",L"Centro: cripta",L"Centro: cripta",L"Středisko: krypta",L"المركز: السرداب"},
    {L"Ant. Base: CR",L"南极基地：所长室",L"南極基地：CR",L"南極基地：所長室",L"Base : bureau du directeur",L"Polarbasis: Leitung",L"Base: despacho del jefe",L"База: кабинет начальника",L"남극 기지 소장실",L"Base: direzione",L"Base: diretoria",L"Baza: gabinet szefa",L"Üs: müdür odası",L"База: кабінет директора",L"Base: oficina del director",L"Base: direção",L"Základna: ředitelna",L"القاعدة: مكتب المدير"},
    {L"Ant. Base: SR",L"南极基地：配电室",L"南極基地：SR",L"南極基地：配電室",L"Base : salle électrique",L"Polarbasis: Schaltraum",L"Base: sala eléctrica",L"База: электрощитовая",L"남극 기지 배전실",L"Base: quadro elettrico",L"Base: sala elétrica",L"Baza: rozdzielnia",L"Üs: elektrik odası",L"База: електрощитова",L"Base: sala eléctrica",L"Base: quadro elétrico",L"Základna: rozvodna",L"القاعدة: غرفة الكهرباء"},
    {L"Prison: Obs. R",L"监狱：观察室",L"刑務所：監視室",L"監獄：觀察室",L"Prison : observation",L"Gefängnis: Beobachtung",L"Prisión: observación",L"Тюрьма: наблюдательная",L"형무소 감시실",L"Prigione: sorveglianza",L"Prisão: vigilância",L"Więzienie: dyżurka",L"Hapishane: gözetim",L"В’язниця: наглядова",L"Prisión: vigilancia",L"Prisão: vigilância",L"Věznice: dozorna",L"السجن: غرفة المراقبة"},
    {L"Ant. Base: L",L"南极基地：图书室",L"南極基地：L",L"南極基地：圖書室",L"Base : bibliothèque",L"Polarbasis: Bibliothek",L"Base: biblioteca",L"База: библиотека",L"남극 기지 도서실",L"Base: biblioteca",L"Base: biblioteca",L"Baza: biblioteka",L"Üs: kütüphane",L"База: бібліотека",L"Base: biblioteca",L"Base: biblioteca",L"Základna: knihovna",L"القاعدة: المكتبة"},
    {L"Starting Part 2",L"第二部分开始",L"後編開始",L"第二部分開始",L"Début de la 2e partie",L"Beginn von Teil 2",L"Inicio de la 2.ª parte",L"Начало второй части",L"후반부 시작",L"Inizio seconda parte",L"Início da parte 2",L"Początek części 2",L"2. bölüm başlangıcı",L"Початок другої частини",L"Inicio de la parte 2",L"Início da parte 2",L"Začátek druhé části",L"بداية الجزء الثاني"},
    {L"Chris's Story",L"克里斯篇",L"クリス編",L"克里斯篇",L"Histoire de Chris",L"Chris’ Geschichte",L"Historia de Chris",L"История Криса",L"크리스 편",L"Storia di Chris",L"História de Chris",L"Historia Chrisa",L"Chris’in hikâyesi",L"Історія Кріса",L"Historia de Chris",L"História do Chris",L"Chrisův příběh",L"قصة كريس"},
    {L"Airport: elevator",L"机场：升降机",L"空港：エレベーター",L"機場：升降機",L"Aéroport : ascenseur",L"Flughafen: Aufzug",L"Aeropuerto: ascensor",L"Аэропорт: лифт",L"공항 승강기",L"Aeroporto: ascensore",L"Aeroporto: elevador",L"Lotnisko: winda",L"Havalimanı: asansör",L"Аеропорт: ліфт",L"Aeropuerto: elevador",L"Aeroporto: elevador",L"Letiště: výtah",L"المطار: المصعد"},
    {L"Airport: elevator",L"机场：升降机",L"空港：エレベーター",L"機場：升降機",L"Aéroport : ascenseur",L"Flughafen: Aufzug",L"Aeropuerto: ascensor",L"Аэропорт: лифт",L"공항 승강기",L"Aeroporto: ascensore",L"Aeroporto: elevador",L"Lotnisko: winda",L"Havalimanı: asansör",L"Аеропорт: ліфт",L"Aeropuerto: elevador",L"Aeroporto: elevador",L"Letiště: výtah",L"المطار: المصعد"},
    {L"T. Facility: DR",L"训练所：模型展示室",L"訓練所：DR",L"訓練所：模型展示室",L"Centre : maquettes",L"Übungsgelände: Modellraum",L"Centro: maquetas",L"Центр: зал макетов",L"훈련소 모형 전시실",L"Centro: sala plastici",L"Centro: maquetes",L"Ośrodek: sala makiet",L"Merkez: maket odası",L"Центр: зала макетів",L"Centro: sala de maquetas",L"Centro: maquetas",L"Středisko: modely",L"المركز: قاعة المجسمات"},
    {L"T. Facility: DR",L"训练所：模型展示室",L"訓練所：DR",L"訓練所：模型展示室",L"Centre : maquettes",L"Übungsgelände: Modellraum",L"Centro: maquetas",L"Центр: зал макетов",L"훈련소 모형 전시실",L"Centro: sala plastici",L"Centro: maquetes",L"Ośrodek: sala makiet",L"Merkez: maket odası",L"Центр: зала макетів",L"Centro: sala de maquetas",L"Centro: maquetas",L"Středisko: modely",L"المركز: قاعة المجسمات"},
    {L"Residence: SR",L"宅邸：书房",L"屋敷：SR",L"宅邸：書房",L"Résidence : bureau",L"Residenz: Arbeitszimmer",L"Residencia: estudio",L"Особняк: кабинет",L"저택 서재",L"Villa: studio",L"Mansão: escritório",L"Rezydencja: gabinet",L"Konak: çalışma odası",L"Маєток: кабінет",L"Mansión: estudio",L"Mansão: escritório",L"Sídlo: pracovna",L"القصر الخاص: المكتب"}
};
unsigned column() { return unsigned(recvx_ui_language())-1u; }
bool installed(const wchar_t *face) {
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    LOGFONTW description = {}; description.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(description.lfFaceName,face);
    bool found = false;
    EnumFontFamiliesExW(dc,&description,[](const LOGFONTW *,const TEXTMETRICW *,DWORD,LPARAM p)->int {
        *reinterpret_cast<bool *>(p)=true; return 0;
    },reinterpret_cast<LPARAM>(&found),0);
    DeleteDC(dc); return found;
}
struct PrivateFonts {
    std::vector<std::wstring> paths;
    std::vector<std::wstring> sans_paths;
    bool ready=true;

    PrivateFonts() {
        const auto load=[&](const wchar_t *name,bool sans,bool required) {
            const auto path=recvx::paths::asset(std::filesystem::path(L"fonts")/name);
            if(!path.empty() && AddFontResourceExW(path.c_str(),FR_PRIVATE,nullptr)) {
                paths.push_back(path.wstring());
                if(sans)sans_paths.push_back(paths.back());
                return;
            }
            if(required) {
                std::fprintf(stderr,"PC UI bundled font missing or invalid: %ls\n",name);
                ready=false;
            }
        };
        for(const auto *name:{L"SourceHanSansCN-Regular.otf",L"SourceHanSansTW-Regular.otf",
                L"SourceHanSansJP-Regular.otf",L"SourceHanSansKR-Regular.otf",
                L"RecvxUISans-Regular.ttf",L"RecvxUISans-Bold.ttf",
                L"RecvxUIArabic-Regular.ttf",L"RecvxUIArabic-Bold.ttf"})load(name,true,true);
        for(const auto *name:{L"Tinos-Regular.ttf",L"Tinos-Bold.ttf",L"NanumMyeongjo-Bold.ttf",
                L"RecvxUISerifJP-Regular.otf",L"RecvxUIZhuqueFangsong-Regular.ttf",
                L"RecvxUIHanWangLiShu-Regular.ttf"})load(name,false,true);
        for(const auto *name:{L"RecvxUIKaiSC-Regular.ttf",L"RecvxUISerifSC-Regular.otf",
                L"RecvxUIMaShanZheng-Regular.ttf"})load(name,false,false);
    }
    ~PrivateFonts() {
        for(const auto &path:paths)RemoveFontResourceExW(path.c_str(),FR_PRIVATE,nullptr);
    }
};

const PrivateFonts &private_fonts() {
    static const PrivateFonts fonts;
    return fonts;
}
const wchar_t *font_face(RecvxUiLanguage language) {
    switch(language) {
    case RecvxUiLanguage::Chinese:return L"Recvx UI Zhuque Fangsong";
    case RecvxUiLanguage::TraditionalChinese:return L"Recvx UI Han Wang Li Shu";
    case RecvxUiLanguage::Japanese:return L"Recvx UI Serif JP";
    case RecvxUiLanguage::Korean:return L"NanumMyeongjo";
    case RecvxUiLanguage::Arabic:return L"Recvx UI Arabic";
    default:return L"Tinos";
    }
}
}

const std::vector<std::wstring> &recvx_ui_sans_paths() {
    return private_fonts().sans_paths;
}
const wchar_t *recvx_ui_sans_face(RecvxUiLanguage language) {
    switch(language) {
    case RecvxUiLanguage::Chinese:return L"Source Han Sans CN";
    case RecvxUiLanguage::TraditionalChinese:return L"Source Han Sans TW";
    case RecvxUiLanguage::Japanese:return L"Source Han Sans JP";
    case RecvxUiLanguage::Korean:return L"Source Han Sans KR";
    case RecvxUiLanguage::Arabic:return L"Recvx UI Arabic";
    default:return L"Recvx UI Sans";
    }
}
void recvx_ui_menu_style(RecvxUiLine &line,RecvxMenuRole role) {
    // Labels share the title family. Values, prose and actions inherit the
    // selected language's body font, including user overrides.
    line.sans=role==RecvxMenuRole::Title || role==RecvxMenuRole::Label;
    line.region=line.sans?RecvxUiRegion::Title:RecvxUiRegion::Message;
    line.weight=role==RecvxMenuRole::Title?700u:role==RecvxMenuRole::Label?600u:
        role==RecvxMenuRole::Button?500u:400u;
    line.check_coverage=true;
    line.menu_fit=true;
}

namespace {
RecvxUiLanguage line_language(const RecvxUiLine &line) {
    return line.language==RecvxUiLanguage::Automatic || unsigned(line.language)>recvx_ui_columns
        ? recvx_ui_language() : line.language;
}
RecvxUiFontStyle style_for(const RecvxUiLine &line,bool pad_symbols=true) {
    if (!line.face.empty()) return {line.face,L"",line.weight};
    const auto language=line_language(line);
    // The same pad label can appear alone, after LS/RS or inside a localized
    // sentence when the optional controller atlas is absent.
    if(pad_symbols && (line.text==L"×" || line.text.find_first_of(L"□○△↑↓←→")!=std::wstring::npos))
        return {recvx_ui_sans_face(language),L"",line.weight};
    const bool title_sans=line.sans && (line.region==RecvxUiRegion::Title || line.menu_fit);
    if(language==RecvxUiLanguage::Korean || language==RecvxUiLanguage::Arabic)
        return {title_sans ? recvx_ui_sans_face(language) : font_face(language),L"",
            line.menu_fit && (title_sans || language==RecvxUiLanguage::Arabic)?line.weight:700u};
    const unsigned profile=recvx_ui_language_extended(language)?0u:unsigned(language)-1u;
    const auto &defaults=configured_fonts.styles[profile][0];
    const auto &region=configured_fonts.styles[profile][unsigned(line.region)];
    RecvxUiFontStyle result=region;
    if(title_sans && line.region!=RecvxUiRegion::Title) {
        const auto &titles=configured_fonts.styles[profile][unsigned(RecvxUiRegion::Title)];
        if(result.face.empty())result.face=titles.face;
        if(!result.weight)result.weight=titles.weight;
    }
    // Title/menu lines retain the original sans family fallback even when the
    // language-wide Chinese default is a decorative serif/fangsong face.
    if(result.face.empty())result.face=title_sans ? recvx_ui_sans_face(language) : defaults.face;
    if(!result.weight)result.weight=defaults.weight;
    const bool chinese=language==RecvxUiLanguage::Chinese || language==RecvxUiLanguage::TraditionalChinese;
    if(result.face.empty())
        result.face=line.sans && !chinese ? recvx_ui_sans_face(language) : font_face(language);
    if(!result.weight)result.weight=profile==0u && !line.menu_fit ? 700u : line.weight;
    return result;
}
}
void recvx_ui_prose_face(RecvxUiLine &line) {
    // A menu path arrow or a circle in an explanation is not a pad label.
    // Pin both metrics for wrapped copies. Plate coverage can still fall back.
    auto style=style_for(line,false);
    line.face=std::move(style.face);
    line.weight=style.weight;
}
bool recvx_ui_font_setting(RecvxUiFonts &fonts,const std::string &name,const std::string &value) {
    if(name.rfind("font_",0)!=0)return false;
    std::string suffix=name.substr(5);unsigned language=0,prefix=2;
    if(suffix.rfind("zh_tw",0)==0){language=3;prefix=5;}
    else if(suffix.rfind("en",0)==0)language=0;
    else if(suffix.rfind("zh",0)==0)language=1;
    else if(suffix.rfind("ja",0)==0)language=2;
    else return false;
    suffix.erase(0,prefix);
    unsigned field=0;
    for(const auto &ending:{std::string("_file"),std::string("_weight")})
        if(suffix.size()>=ending.size() && suffix.compare(suffix.size()-ending.size(),ending.size(),ending)==0) {
            field=ending=="_file" ? 1u : 2u;suffix.resize(suffix.size()-ending.size());break;
        }
    unsigned region=0;while(region<unsigned(RecvxUiRegion::Count) && suffix!=recvx_ui_regions[region])++region;
    if(region==unsigned(RecvxUiRegion::Count))return false;
    auto &style=fonts.styles[language][region];
    if(field==2) {
        if(value.empty()){style.weight=0;return true;}
        if(value.size()>4 || value.find_first_not_of("0123456789")!=std::string::npos)return false;
        const unsigned weight=unsigned(std::stoul(value));if(weight<100 || weight>1000)return false;
        style.weight=weight;return true;
    }
    if(value.size()>32767)return false;
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0);
    if(!value.empty() && !count)return false;
    std::wstring decoded(size_t(count),L'\0');
    if(count && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),decoded.data(),count))return false;
    if(!field && decoded.size()>=LF_FACESIZE)return false;
    (field ? style.file : style.face)=std::move(decoded);return true;
}
bool recvx_ui_fonts_set(const RecvxUiFonts &fonts) {
    if(!private_fonts().ready)return false;
    RecvxUiFonts resolved=fonts;
    // Legacy default.ini named a Windows family. Preserve explicit files,
    // installed choices and region overrides, even in an older profile.
    auto &english=resolved.styles[0][0];
    if(english.file.empty() && !_wcsicmp(english.face.c_str(),L"Times New Roman") &&
       !installed(english.face.c_str()))english.face=L"Tinos";
    // Load all requested resources before replacing the current configuration.
    std::vector<std::wstring> loaded;
    for(const auto &language:resolved.styles)for(const auto &style:language) {
        if(style.file.empty() || std::find(loaded.begin(),loaded.end(),style.file)!=loaded.end())continue;
        if(!AddFontResourceExW(style.file.c_str(),FR_PRIVATE,nullptr)) {
#ifndef RECVX_DISTRIBUTION
            std::fprintf(stderr,"PC UI custom font load failed: %ls\n",style.file.c_str());
#else
            std::fputs("Custom font unavailable\n",stderr);
#endif
            for(const auto &file:loaded)RemoveFontResourceExW(file.c_str(),FR_PRIVATE,nullptr);
            return false;
        }
        loaded.push_back(style.file);
    }
    for(const auto &language:resolved.styles)for(const auto &style:language)if(!style.face.empty() && !installed(style.face.c_str())) {
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"PC UI font family unavailable: %ls\n",style.face.c_str());
#else
        std::fputs("PC UI font family unavailable\n",stderr);
#endif
        for(const auto &file:loaded)RemoveFontResourceExW(file.c_str(),FR_PRIVATE,nullptr);
        return false;
    }
    for(const auto &file:custom_font_files)RemoveFontResourceExW(file.c_str(),FR_PRIVATE,nullptr);
    custom_font_files=std::move(loaded);configured_fonts=std::move(resolved);++font_revision;return true;
}
// Pick one face for a whole plate run. GDI font linking alone is not
// sufficient for the outline metrics used by recvx_ui_raster.
void recvx_ui_plate_face(RecvxUiLine &line)
{
    const auto language=line_language(line);
    if(language!=RecvxUiLanguage::Chinese && language!=RecvxUiLanguage::TraditionalChinese &&
       language!=RecvxUiLanguage::Japanese && language!=RecvxUiLanguage::Korean)return;
    const auto style=style_for(line);
    HDC dc=CreateCompatibleDC(nullptr);
    if(!dc)return;
    const auto covers=[&](const wchar_t *family) {
        HFONT font=CreateFontW(-50,0,0,0,int(style.weight),FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,family);
        if(!font)return false;
        const auto previous=SelectObject(dc,font);
        std::vector<WORD> glyphs(line.text.size());
        const bool covered=GetGlyphIndicesW(dc,line.text.c_str(),int(line.text.size()),glyphs.data(),
            GGI_MARK_NONEXISTING_GLYPHS)!=GDI_ERROR &&
            std::none_of(glyphs.begin(),glyphs.end(),[](WORD glyph){return glyph==0xffffu || !glyph;});
        SelectObject(dc,previous);
        DeleteObject(font);
        return covered;
    };
    if(!covers(style.face.c_str())) {
        const auto *fallback=recvx_ui_sans_face(language);
        if(style.face!=fallback && covers(fallback)) {
            line.face=fallback;
            line.weight=style.weight;
        }
    }
    DeleteDC(dc);
}

uint64_t recvx_ui_font_revision() { return font_revision; }
bool recvx_ui_language_extended(RecvxUiLanguage language) {
    return unsigned(language)>recvx_ui_base_columns && unsigned(language)<=recvx_ui_columns;
}
const char *recvx_ui_language_code(RecvxUiLanguage language) {
    constexpr const char *codes[]={"auto","en","zh-CN","ja","zh-TW","fr","de","es","ru",
                                   "ko","it","pt-BR","pl","tr","uk","es-419","pt-PT","cs","ar"};
    static_assert(std::size(codes)==recvx_ui_columns+1);
    return codes[unsigned(language)];
}
static bool latin_american_spanish(const std::string &value) {
    for(const char *tag:{"es-419","es-mx","es-ar","es-bo","es-cl","es-co","es-cr","es-cu","es-do",
                         "es-ec","es-sv","es-gt","es-hn","es-ni","es-pa","es-py","es-pe","es-pr",
                         "es-uy","es-ve","es-us","es-bz"})
        if(value==tag)return true;
    return false;
}
bool recvx_ui_language_parse(const std::string &input, RecvxUiLanguage &language) {
    std::string value=input;
    for(char &c:value)if(c>='A' && c<='Z')c=char(c-'A'+'a');
    RecvxUiLanguage parsed;
    if (value.empty() || value=="auto") parsed=RecvxUiLanguage::Automatic;
    else if (value=="en" || value=="en-us" || value=="en-gb") parsed=RecvxUiLanguage::English;
    else if (value=="zh" || value=="zh-cn" || value=="zh-sg" || value=="zh-hans" ||
             value=="zh-hans-cn" || value=="zh-hans-sg" || value=="zh-hans-tw" ||
             value=="zh-hans-hk" || value=="zh-hans-mo") parsed=RecvxUiLanguage::Chinese;
    else if (value=="zh-tw" || value=="zh-hk" || value=="zh-mo" || value=="zh-hant" ||
             value=="zh-hant-cn" || value=="zh-hant-sg" || value=="zh-hant-tw" ||
             value=="zh-hant-hk" || value=="zh-hant-mo") parsed=RecvxUiLanguage::TraditionalChinese;
    else if (value=="fr" || value=="fr-fr" || value=="fr-ca") parsed=RecvxUiLanguage::French;
    else if (value=="de" || value=="de-de" || value=="de-at" || value=="de-ch") parsed=RecvxUiLanguage::German;
    else if (value=="es" || value=="es-es") parsed=RecvxUiLanguage::Spanish;
    else if (value=="ko" || value=="ko-kr") parsed=RecvxUiLanguage::Korean;
    else if (value=="it" || value=="it-it" || value=="it-ch") parsed=RecvxUiLanguage::Italian;
    else if (value=="pt" || value=="pt-br") parsed=RecvxUiLanguage::PortugueseBrazil;
    else if (value=="pt-pt") parsed=RecvxUiLanguage::PortuguesePortugal;
    else if (value=="pl" || value=="pl-pl") parsed=RecvxUiLanguage::Polish;
    else if (value=="tr" || value=="tr-tr") parsed=RecvxUiLanguage::Turkish;
    else if (value=="uk" || value=="uk-ua") parsed=RecvxUiLanguage::Ukrainian;
    else if (value=="cs" || value=="cs-cz") parsed=RecvxUiLanguage::Czech;
    else if (value=="ar" || value=="ar-sa" || value=="ar-eg" || value=="ar-ae") parsed=RecvxUiLanguage::Arabic;
    else if (latin_american_spanish(value)) parsed=RecvxUiLanguage::SpanishLatinAmerica;
    else if (value=="ru" || value=="ru-ru") parsed=RecvxUiLanguage::Russian;
    else if (value=="ja" || value=="ja-jp") parsed=RecvxUiLanguage::Japanese;
    else return false;
    language=parsed;return true;
}
RecvxUiLanguage recvx_ui_language_resolve(RecvxUiLanguage requested, const wchar_t *locale) {
    if (requested!=RecvxUiLanguage::Automatic) return requested;
    if (locale && (!_wcsicmp(locale,L"zh-TW") || !_wcsicmp(locale,L"zh-HK") ||
        !_wcsicmp(locale,L"zh-MO") || !_wcsicmp(locale,L"zh-Hant") || !_wcsnicmp(locale,L"zh-Hant-",8)))
        return RecvxUiLanguage::TraditionalChinese;
    if (locale && (!_wcsicmp(locale,L"zh") || !_wcsnicmp(locale,L"zh-",3))) return RecvxUiLanguage::Chinese;
    if (locale && (!_wcsicmp(locale,L"ja") || !_wcsnicmp(locale,L"ja-",3))) return RecvxUiLanguage::Japanese;
    if(locale) {
        std::string tag;
        for(const wchar_t *it=locale;*it && *it<128;++it)tag.push_back(char(*it));
        RecvxUiLanguage resolved;
        if(!tag.empty() && recvx_ui_language_parse(tag,resolved) && resolved!=RecvxUiLanguage::Automatic)
            return resolved;
    }
    for(unsigned i=recvx_ui_base_columns;i<recvx_ui_columns;++i) {
        const auto lang=RecvxUiLanguage(i+1);
        const auto code=recvx_ui_language_code(lang);
        const wchar_t prefix[]={wchar_t(code[0]),wchar_t(code[1]),0};
        if(locale && !_wcsnicmp(locale,prefix,2) && (!locale[2] || locale[2]==L'-'))return lang;
    }
    return RecvxUiLanguage::English;
}
void recvx_ui_language_set(RecvxUiLanguage requested) {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH]={};
    // UI language, not the user's regional date/number format.
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(),SORT_DEFAULT),locale,LOCALE_NAME_MAX_LENGTH,0);
    current=recvx_ui_language_resolve(requested,locale);
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"PC UI language: requested=%s system=%ls selected=%ls scope=native-text\n",
        requested==RecvxUiLanguage::Automatic ? "system" : "config",locale,recvx_ui_language_name());
#endif
}
RecvxUiLanguage recvx_ui_language() {
    if (current==RecvxUiLanguage::Automatic) recvx_ui_language_set(current);
    return current;
}
const wchar_t *recvx_ui_extended_label(const wchar_t *english) {
    const auto language=recvx_ui_language();
    if(!recvx_ui_language_extended(language) || !english || !*english)return english;
    struct Label {
        const wchar_t *key;
        const wchar_t *values[recvx_ui_columns-recvx_ui_base_columns];
    };
    static_assert(recvx_ui_columns-recvx_ui_base_columns==14u);
    static constexpr Label labels[]={
#include "extended_labels.inc"
    };
    const auto it=std::lower_bound(std::begin(labels),std::end(labels),english,
        [](const Label &row,const wchar_t *key){return std::wcscmp(row.key,key)<0;});
    if(it==std::end(labels) || std::wcscmp(it->key,english)!=0)return english;
    return it->values[unsigned(language)-recvx_ui_base_columns-1u];
}
const wchar_t *recvx_ui_language_name() {
    constexpr const wchar_t *names[]={L"en",L"zh-Hans",L"ja",L"zh-Hant",L"fr",L"de",L"es",L"ru",
                                      L"ko",L"it",L"pt-BR",L"pl",L"tr",L"uk",L"es-419",L"pt-PT",L"cs",L"ar"};
    static_assert(std::size(names)==recvx_ui_columns);
    return names[column()];
}
void recvx_ui_subtitles_set(RecvxSubtitleMode mode) { subtitle_mode=mode; }
bool recvx_ui_subtitles_enabled() {
    return subtitle_mode==RecvxSubtitleMode::Automatic ?
        recvx_ui_language()!=RecvxUiLanguage::English : subtitle_mode==RecvxSubtitleMode::On;
}
bool recvx_ui_language_traditional() {
    return recvx_ui_language()==RecvxUiLanguage::TraditionalChinese;
}
const wchar_t *recvx_ui_text(RecvxUiText id) {
    return unsigned(id)<unsigned(RecvxUiText::Count) ? catalog[unsigned(id)][column()] : L"";
}
const wchar_t *recvx_ui_player(unsigned player) { return player<4 ? players[player][column()] : L""; }
const wchar_t *recvx_ui_save_room(unsigned room) { return room<19 ? rooms[room][column()] : L""; }
std::wstring recvx_ui_key_text(RecvxUiText id,const std::wstring &key) {
    std::wstring text=recvx_ui_text(id);const auto pos=text.find(L"{key}");
    if (pos!=std::wstring::npos) text.replace(pos,5,key);return text;
}

namespace {
bool arabic_run(const wchar_t *s,size_t count) {
    // The language picker previews Arabic before the new locale is applied.
    return std::any_of(s,s+count,[](wchar_t c){return c>=0x0600 && c<=0x06ff;});
}
// Normalize this face once per size, independent of text and reveal. Its
// bold Arabic outlines span 1439 units per 1000 em before diacritics.
int ui_font_height(const std::wstring &face,int pixels,int samples) {
    const int em=pixels*samples;
    return face==L"Recvx UI Arabic" ? (std::max)(1,(em*4+2)/5) : em;
}
// Shape a complete logical line. Uniscribe owns visual order, joining,
// embedded Latin identifiers and the caret positions for ink and reveal.
struct ArabicLine {
    SCRIPT_STRING_ANALYSIS analysis=nullptr;
    ~ArabicLine(){if(analysis)ScriptStringFree(&analysis);}
    bool shape(HDC dc,const wchar_t *text,int count,SIZE &size) {
        SCRIPT_STATE state={};
        state.uBidiLevel=1;
        if(FAILED(ScriptStringAnalyse(dc,text,count,count+count/2+16,-1,SSA_GLYPHS|SSA_RTL|SSA_FALLBACK,
            0,nullptr,&state,nullptr,nullptr,nullptr,&analysis)))return false;
        const auto *extent=ScriptString_pSize(analysis);
        if(!extent)return false;
        size=*extent;
        return true;
    }
    bool span(int unit,int &left,int &right) const {
        if(FAILED(ScriptStringCPtoX(analysis,unit,FALSE,&left)) ||
           FAILED(ScriptStringCPtoX(analysis,unit,TRUE,&right)))return false;
        if(left>right)std::swap(left,right);
        return true;
    }
};
}
bool recvx_ui_paragraph(const RecvxUiLine &box,size_t visible_units,float density,
    std::vector<RecvxUiLine> &output,unsigned max_lines,unsigned line_gap,
    unsigned first_line_indent,bool vertically_centered,RecvxUiParagraphFlow flow,int *first_width) {
    if(!private_fonts().ready)return false;
    if(box.width<8 || box.height<8 || !box.pixels || box.pixels>96 ||
       !std::isfinite(density) || density<=0 || box.text.size()>32768 || line_gap>96 ||
       first_line_indent>unsigned(box.width-8))return false;
    const auto layout_begin=std::chrono::steady_clock::now();
    const auto style=style_for(box);
    const bool document=flow==RecvxUiParagraphFlow::Document;
    const bool subtitle=flow==RecvxUiParagraphFlow::Subtitle;
    const auto language=line_language(box);
    const bool japanese=language==RecvxUiLanguage::Japanese;
    const auto list_prefix=[](const std::wstring &value,size_t at) -> size_t {
        size_t end=at;
        while(end<value.size() && value[end]>=L'0' && value[end]<=L'9')++end;
        if(end>at && end<value.size() && wcschr(L".、）)",value[end]))++end;
        else if(at<value.size() && wcschr(L"•●▪*-",value[at]))end=at+1;
        else return 0;
        while(end<value.size() && value[end]==L' ')++end;
        return end-at;
    };
    // Preserve French narrow spaces and Russian nonbreaking particles in both
    // measurement and the source-to-reveal mapping, independent of CRT locale.
    const bool extended=recvx_ui_language_extended(language);
    const auto glue=[](wchar_t c){return c==0x00a0 || c==0x202f || c==0x2011;};
    const auto space_unit=[&](wchar_t c){return !(extended && glue(c)) && iswspace(c);};
    const auto keep_pair=[&](wchar_t a,wchar_t b) {
        if(!extended)return false;
        if(glue(a) || glue(b) || wcschr(L"«¿¡„(",a) || wcschr(L"»…!?,.;:)",b))return true;
        if((language==RecvxUiLanguage::German || language==RecvxUiLanguage::Czech ||
            language==RecvxUiLanguage::Polish) && (b==L'“' || b==L'”'))return true;
        if(wcschr(L"؟،؛",b))return true;
        const auto letter=[](wchar_t c){
            return (c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z') || (c>=L'0' && c<=L'9') ||
                   (c>=0xc0 && c<=0x024f) || (c>=0x0400 && c<=0x052f) ||
                   (c>=0x0620 && c<=0x06ff) || (c>=0xac00 && c<=0xd7a3) || c==L'’' || c==L'\'';
        };
        return letter(a) && letter(b);
    };
    // Retain source-unit visibility through whitespace normalization. Source
    // LINE is a soft wrap, while consecutive LINE controls are a paragraph.
    std::wstring text;std::vector<size_t> source_ends;
    for(size_t i=0;i<box.text.size();) {
        if(space_unit(box.text[i])) {
            unsigned breaks=0;
            while(i<box.text.size() && space_unit(box.text[i])) {
                if(box.text[i]==L'\n')++breaks;++i;
            }
            if(!text.empty() && i<box.text.size()) {
                const bool cjk=language!=RecvxUiLanguage::Korean &&
                      box.text[i]>=0x2e80 && text.back()>=0x2e80;
                // A single source newline inside ordinary document prose is a
                // soft wrap.  Only an explicit list start keeps a hard line
                // boundary; blank lines still mark paragraph boundaries.
                const bool hard=document && breaks && list_prefix(box.text,i);
                if(subtitle) {
                    if(!cjk){text+=L' ';source_ends.push_back(i);}
                } else if(breaks>=2 || hard || !cjk || breaks==0) {
                    text+=breaks>=2?(document?L'\v':L'\n'):hard?L'\n':L' ';source_ends.push_back(i);
                }
            }
        } else {text+=box.text[i++];source_ends.push_back(i);}
    }
    if(text.empty())return true;
    HDC dc=CreateCompatibleDC(nullptr);if(!dc)return false;
    // Match the actual rounded supersampled GDI font. At fractional DPI
    // hinted advances at 1x can fit a row which overflows at raster time.
    const int sample_scale=density>1.0f?2:3;
    const float measure_density=density*float(sample_scale);
    const auto measured=[&](size_t start,size_t end,int &width) {
        SIZE extent={};
        if(arabic_run(text.data()+start,end-start)) {
            ArabicLine run;
            if(!run.shape(dc,text.data()+start,int(end-start),extent))return false;
        } else if(!GetTextExtentPoint32W(dc,text.data()+start,int(end-start),&extent))return false;
        width=extent.cx;return true;
    };
    std::vector<RecvxUiLine> staged;bool fitted=false,ok=true;
    { // Fixed logical font size; only wrapping depends on content length.
        const int pixels=int(box.pixels);
        HFONT font=CreateFontW(-ui_font_height(style.face,int(std::lround(pixels*density)),sample_scale),0,0,0,
            int(style.weight),box.italic?TRUE:FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,style.face.c_str());
        if(!font){DeleteDC(dc);return false;}
        const auto previous=SelectObject(dc,font);staged.clear();
        int y=box.y;const int pitch=pixels+int(line_gap);
        size_t start=0;bool paragraph_first=true;int hanging=0;
        while(start<text.size() && ok) {
            if(text[start]==L'\n' || text[start]==L'\v') {
                if(text[start]==L'\v' || !document)y+=pitch/2;
                ++start;paragraph_first=true;hanging=0;continue;
            }
            const size_t paragraph=text.find_first_of(L"\n\v",start);
            const size_t limit=paragraph==std::wstring::npos?text.size():paragraph;
            const size_t marker=document && paragraph_first?list_prefix(text,start):0;
            if(marker) {
                int width=0;
                if(!measured(start,start+marker,width)){ok=false;break;}
                hanging=int(std::ceil(width/measure_density));
            }
            const bool label=document && paragraph_first &&
                ((paragraph!=std::wstring::npos && text[paragraph]==L'\v' &&
                  limit-start<=((language==RecvxUiLanguage::Chinese || language==RecvxUiLanguage::TraditionalChinese)?16u:60u) &&
                  !wcschr(L"。！？….!?؟",text[limit-1])) ||
                 (limit>start && wcschr(L"：:",text[limit-1])));
            const int indent=paragraph_first?(marker || label?0:int(first_line_indent)):hanging;
            const int available=int(std::floor((box.width-8-indent)*measure_density));
            size_t low=start+1,high=limit,fit=start;
            while(low<=high) {
                const size_t mid=low+(high-low)/2;int width=0;
                if(!measured(start,mid,width)){ok=false;break;}
                if(width<=available){fit=mid;low=mid+1;}else high=mid-1;
            }
            if(!ok)break;
            if(fit==start)break;
            size_t end=fit;
            if(japanese && !document && !subtitle && fit<limit) {
                // Prefer complete item names/clauses in the fixed two-row
                // panel. A katakana compound is indivisible when it fits a
                // row; exceptionally long compounds may use the hard wrap.
                long best=LONG_MAX;
                for(size_t cut=start+1;cut<=fit;++cut) {
                    const wchar_t left=text[cut-1],right=text[cut];
                    if(wcschr(L"、。！？）」』】,.!?;:",right) ||
                       wcschr(L"（「『【(",left) ||
                       (right>=0xdc00 && right<=0xdfff))continue;
                    if(left>=0x30a0 && left<=0x30ff && right>=0x30a0 && right<=0x30ff)continue;
                    const auto latin=[](wchar_t c) {
                        return (c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z') ||
                            (c>=L'0' && c<=L'9') || c==L'\'' || c==L'-';
                    };
                    if(latin(left) && latin(right))continue;
                    int a=0,b=0;
                    if(!measured(start,cut,a) || !measured(cut,limit,b)){ok=false;break;}
                    if(max_lines && (staged.size()+1u>=max_lines ||
                       b>available*int(max_lines-staged.size()-1u)))continue;
                    const long pause=wcschr(L"、。！？）」』】,!?",left)?0:
                        wcschr(L"はがをにでとへも",left)?available/4:
                        left==L' '?available/3:available;
                    const long score=pause+(b<=available?std::abs(a-b)/3:available-a)+
                        (a<available/3?available:0);
                    if(score<best){best=score;end=cut;}
                }
            }
            // Subtitle-only layout: a complete fitting utterance stays on one
            // line. Otherwise prefer a clause/word boundary over a hard wrap;
            // avoid breaking personal names and Japanese katakana compounds.
            if(flow==RecvxUiParagraphFlow::Subtitle && fit<limit) {
                long best=LONG_MAX;
                for(size_t cut=start+1;cut<=fit;++cut) {
                    const wchar_t left=text[cut-1],right=text[cut];
                    if((right>=0xdc00 && right<=0xdfff) ||
                       wcschr(L"，。！？、；：）》」』】”…,.!?;:",right) ||
                       wcschr(L"（《「『【“(",left))continue;
                    const auto latin_unit=[](wchar_t c) {
                        return (c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z') ||
                            (c>=L'0' && c<=L'9') || c==L'\'' || c==L'-';
                    };
                    const bool latin=latin_unit(left) && latin_unit(right);
                    const bool katakana=left>=0x30a0 && left<=0x30ff && right>=0x30a0 && right<=0x30ff;
                    if(keep_pair(left,right) || latin || katakana || left==L'·' || right==L'·')continue;
                    int a=0,b=0;
                    if(!measured(start,cut,a) || !measured(cut,limit,b)){ok=false;break;}
                    if(max_lines && (staged.size()+1u>=max_lines ||
                       b>available*int(max_lines-staged.size()-1u)))continue;
                    // Use natural punctuation first, then spaces and Japanese
                    // particles. Balance only when the remainder fits one row.
                    long penalty=available;
                    if(wcschr(L"，、；：。！？,;:!?",left))penalty=0;
                    else if(left==L' ' || right==L' ')penalty=available/5;
                    else if(wcschr(L"はがをにでとへも",left))penalty=available/3;
                    else {
                        for(const auto *phrase:{L"因为",L"因為",L"为了",L"為了",L"然而",L"不过",L"不過",
                            L"但是",L"可是",L"以及",L"而且",L"已经",L"已經",L"来到",L"來到",
                            L"引发",L"引發",L"一同",L"似乎",L"——",L"而",
                            L"与",L"與",L"和",L"却",L"卻"})
                            if(text.compare(cut,wcslen(phrase),phrase)==0){penalty=available/3;break;}
                    }
                    const long balance=b<=available?std::abs(a-b)/3:available-a;
                    const long orphan=a<available/3?available:0;
                    const long score=penalty+balance+orphan;
                    if(score<best){best=score;end=cut;}
                }
            }
            // A two-line annotation should read as two phrases rather than a
            // full-width first line followed by a tiny orphaned tail.
            if((flow==RecvxUiParagraphFlow::Inventory || flow==RecvxUiParagraphFlow::Caption) &&
               !japanese && staged.empty() && fit<limit && limit==text.size()) {
                long best=LONG_MAX;
                for(size_t cut=start+1;cut<=fit;++cut) {
                    if(keep_pair(text[cut-1],text[cut]) || (text[cut]>=0xdc00 && text[cut]<=0xdfff))continue;
                    int left=0,right=0;
                    if(!measured(start,cut,left) || !measured(cut,limit,right)){ok=false;break;}
                    if(right>available)continue;
                    const bool pause=wcschr(L"，、；：。！？,;:!?",text[cut-1])!=nullptr;
                    const bool space=text[cut-1]==L' ' || text[cut]==L' ';
                    const bool cjk=text[cut-1]>=0x2e80 || text[cut]>=0x2e80;
                    if(!pause && !space && !cjk)continue;
                    const long score=std::abs(left-right)+(pause?0:space?available/3:available);
                    if(score<best){best=score;end=cut;}
                }
            }
            if(end<limit) {
                const auto word_unit=[](wchar_t c) {
                    return (c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z') ||
                        (c>=L'0' && c<=L'9') || c==L'\'' || c==L'-';
                };
                // Backtrack only inside a Latin word. A space earlier in a CJK
                // sentence (for example around a quoted command) is not a wrap.
                if(keep_pair(text[end-1],text[end]) || (word_unit(text[end-1]) && word_unit(text[end]))) {
                    const auto space=text.rfind(L' ',end);
                    if(space!=std::wstring::npos && space>start)end=space;
                }
                // Keep Japanese/Chinese closing punctuation with the preceding
                // glyph and opening punctuation with the following glyph.
                const wchar_t *closing=extended?L"»“”…,.!?;:)؟،؛":L"，。！？、；：）》」』】”…,.!?;:";
                const wchar_t *opening=extended?L"«¿¡„(":L"（《「『【“(";
                while(end>start+1 && (wcschr(closing,text[end]) || wcschr(opening,text[end-1])))--end;
                if(end>start && text[end-1]>=0xd800 && text[end-1]<=0xdbff)--end;
            }
            while(end>start && text[end-1]==L' ')--end;
            if(end<=start){ok=false;break;}
            if(first_width && staged.empty()) {
                int width=0;
                if(!measured(start,end,width)){ok=false;break;}
                *first_width=int(std::ceil(width/measure_density));
            }
            RecvxUiLine line=box;line.text=text.substr(start,end-start);
            line.ink_colors.clear();
            if(box.ink_colors.size()==box.text.size())
                for(size_t i=start;i<end;++i)
                    line.ink_colors.push_back(box.ink_colors[source_ends[i]-1]);
            if(flow==RecvxUiParagraphFlow::Subtitle) {
                // Presentation only: retain source/catalog punctuation for all
                // non-subtitle callers. Keep ellipses and emotional marks.
                while(!line.text.empty() && wcschr(L"。，、.,،",line.text.back())) {
                    if(line.text.back()==L'.' && line.text.size()>=2 &&
                       line.text[line.text.size()-2]==L'.')break;
                    line.text.pop_back();
                }
            }
            if(!arabic_run(line.text.data(),line.text.size()))line.x+=indent;
            line.width-=indent;
            line.y=y;line.height=pixels+10;line.pixels=unsigned(pixels);
            line.advances.clear();line.visible_units=0;
            for(size_t i=start;i<end && source_ends[i]<=visible_units;++i)++line.visible_units;
            if(flow==RecvxUiParagraphFlow::Subtitle)
                line.visible_units=(std::min)(line.visible_units,line.text.size());
            staged.push_back(std::move(line));y+=pitch;start=end;paragraph_first=false;
            while(start<limit && text[start]==L' ')++start;
        }
        SelectObject(dc,previous);DeleteObject(font);
        if(ok && start==text.size() && (!max_lines || staged.size()<=max_lines) &&
           (staged.empty() || staged.back().y+staged.back().height<=box.y+box.height)) {
            fitted=true;
        }
    }
    DeleteDC(dc);
    if(!ok || !fitted) {
        std::fprintf(stderr,"Native text fixed-size paragraph overflow: region=%u pixels=%u box=%d/%d/%d/%d lines=%zu limit=%u\n",
            unsigned(box.region),box.pixels,box.x,box.y,box.width,box.height,staged.size(),max_lines);
        return false;
    }
    if(vertically_centered && !staged.empty()) {
        // Inventory annotations always reserve two rows so a single line
        // occupies the same first row as a two-line description.
        const int measured_height=staged.back().y+staged.back().height-box.y;
        const int block_height=flow==RecvxUiParagraphFlow::Inventory ?
            (std::max)(measured_height,2*int(box.pixels)+int(line_gap)+10) : measured_height;
        const int offset=(box.height-block_height)/2;
        for(auto &line:staged)line.y+=offset;
    }
    output.insert(output.end(),staged.begin(),staged.end());
    const double elapsed_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-layout_begin).count();
    if(elapsed_ms>50.0)std::fprintf(stderr,"Native text slow layout: region=%u units=%zu density=%.3f elapsed_ms=%.3f\n",
        unsigned(box.region),box.text.size(),density,elapsed_ms);
    return true;
}

#include "input_badges.inc"
#include "menu_filigree.inc"

bool recvx_ui_raster(unsigned width,unsigned height,const std::vector<RecvxUiLine> &logical_lines,RecvxUiBitmap &output,float density) {
    if(!private_fonts().ready)return false;
    if (!width || !height || width>2048 || height>1024 || logical_lines.size()>512 ||
        !std::isfinite(density) || density<=0) return false;
#ifndef RECVX_DISTRIBUTION
    const float requested_density=density;
#endif
    density=(std::min)({density,4096.0f/float(width),4096.0f/float(height)});
    const auto scaled=[&](int n){return int(std::lround(float(n)*density));};
    std::vector<RecvxUiLine> lines=logical_lines;
    for(auto &line:lines) {
        if(unsigned(line.region)>=unsigned(RecvxUiRegion::Count) || !line.pixels || line.pixels>96 ||
            line.width<8 || line.height<8 || !std::isfinite(line.horizontal_scale) ||
            line.horizontal_scale<0.25f || line.horizontal_scale>4.0f)return false;
        if(line.check_coverage && !line.text.empty())recvx_ui_plate_face(line);
        auto style=style_for(line);
        line.weight=style.weight;
        line.face=std::move(style.face);
        line.x=scaled(line.x);line.y=scaled(line.y);line.width=scaled(line.width);line.height=scaled(line.height);
        line.pixels=unsigned((std::max)(1,scaled(int(line.pixels))));line.letter_spacing=scaled(line.letter_spacing);
        if(!line.advances.empty() && line.advances.size()!=line.text.size())return false;
    }
    width=unsigned((std::max)(1,scaled(int(width))));height=unsigned((std::max)(1,scaled(int(height))));
    const int inset=(std::max)(1,scaled(3));
    RecvxUiBitmap bitmap;bitmap.width=width;bitmap.height=height;bitmap.font=font_face(recvx_ui_language());
#ifndef RECVX_DISTRIBUTION
    static unsigned previous_width=0,previous_height=0;
    if(width!=previous_width || height!=previous_height) {
        std::fprintf(stderr,"PC UI text raster: texture=%ux%u density=%.3f requested=%.3f language=%ls revision=%llu\n",
            width,height,density,requested_density,recvx_ui_language_name(),static_cast<unsigned long long>(font_revision));
        previous_width=width;previous_height=height;
    }
#endif
    bitmap.rgba.resize(size_t(width)*height*4u);
    const bool panel=std::any_of(lines.begin(),lines.end(),[](const RecvxUiLine &item) {
        return item.prompt=="menu.gilding";
    });
    if(panel)recvx_menu_gilding(bitmap,density);
    // Grayscale supersampling avoids ClearType color fringes on transparent UI.
    const unsigned scale=density>1.0f ? 2u : 3u;
    const unsigned raster_width=width*scale,raster_height=height*scale;
    std::vector<uint8_t> coverage_mask(size_t(width)*height);
    HDC dc=CreateCompatibleDC(nullptr); if (!dc) return false;
    BITMAPINFO info={};info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(raster_width),-LONG(raster_height),1,32,BI_RGB,0,0,0,0,0};
    void *bits=nullptr;HBITMAP dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if (!dib || !bits) { if (dib) DeleteObject(dib);DeleteDC(dc);return false; }
    auto old_bitmap=SelectObject(dc,dib);bool ok=true;
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
    for (auto &line:lines) {
        if (line.text.empty()) continue;
        if(line.prompt.compare(0,4,"pad.")==0) {
            const auto &picture=pad_art::picture(line.prompt);
            if(paint_image(bitmap,picture,0,0,picture.width,picture.height,line.x,line.y,line.width,line.height,
                           0,line.height,line.color>>24))continue;
        }
#ifdef RECVX_INPUT_ART
        if(line.key_offset==std::wstring::npos && !line.prompt.empty() && line.prompt.front()!='+') {
            const int height_px=(std::min)(line.height,scaled(14));
            if(artwork::paint_prompt(bitmap,line.prompt,line.x,line.y+(line.height-height_px-scaled(3))/2,
                line.width,height_px,line.color>>24))continue;
        }
#endif
        if (line.text.size()>2048) {ok=false;break;}
        int pixels=int(line.pixels);HFONT font=nullptr;HGDIOBJ old_font=nullptr;
        const auto &face=line.face;
        // Font size is a layout contract, independent of content length.
        SIZE extent={};TEXTMETRICW metrics={};
        ArabicLine shaped;
        const bool rtl=arabic_run(line.text.data(),line.text.size());
        int ink_top=0,ink_bottom=0;bool has_ink=false;
        {
            font=CreateFontW(-ui_font_height(face,pixels,int(scale)),0,0,0,
                line.weight > 1000 ? 1000 : int(line.weight),line.italic?TRUE:FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,face.c_str());
            if (!font) {ok=false;break;}
            old_font=SelectObject(dc,font);
            SetTextCharacterExtra(dc,rtl ? 0 : line.letter_spacing*int(scale));
            ok=rtl ? shaped.shape(dc,line.text.data(),int(line.text.size()),extent) :
                GetTextExtentPoint32W(dc,line.text.c_str(),int(line.text.size()),&extent)!=0;
            ok=ok && GetTextMetricsW(dc,&metrics)!=0;
            // Font cell metrics include ascender/descender padding (notably
            // CJK fonts). Test actual outlines against the row, never shrink
            // a fixed-size glyph merely to accommodate that empty padding.
            const MAT2 transform={{0,1},{0,0},{0,0},{0,1}};
            for(wchar_t unit:line.text) {
                GLYPHMETRICS glyph={};
                if(GetGlyphOutlineW(dc,UINT(unit),GGO_METRICS,&glyph,0,nullptr,&transform)==GDI_ERROR) {
                    ok=false;break;
                }
                if(!glyph.gmBlackBoxX || !glyph.gmBlackBoxY)continue;
                const int top=-glyph.gmptGlyphOrigin.y;
                const int bottom=top+int(glyph.gmBlackBoxY);
                ink_top=has_ink?(std::min)(ink_top,top):top;
                ink_bottom=has_ink?(std::max)(ink_bottom,bottom):bottom;has_ink=true;
            }
            if(!line.advances.empty()) {
                // Round source positions once. Rounding each gap independently
                // can push the end of an English choice prompt past its own box.
                int logical=0,physical=0;
                for(auto &gap:line.advances) {
                    logical+=gap;
                    const int next=scaled(logical);
                    gap=(next-physical)*int(scale);
                    physical=next;
                }
                extent.cx=physical*int(scale);
            }
        }
        const int glyph_height=ink_bottom-ink_top;
        // Allow joined letters to use the row's inner leading. Keep the
        // same vertical interval for admission, raster and reveal clipping.
        const int row_top=rtl ? 1 : scaled(1);
        const int row_bottom=rtl ? 1 : scaled(4);
        const int height_limit=rtl ? line.height-row_top-row_bottom : line.height-2*inset;
        // Preserve the shared menu font size for long translated labels. Move
        // the unscaled run left inside the scratch DIB if its column is near
        // the right edge. Its final ink remains in the original column.
        int scratch_shift=0;
        if((panel || line.menu_fit) && extent.cx>0 && line.width>2*inset &&
           (line.prompt.empty() || line.prompt.front()!='+') &&
           line.ink_colors.empty() && line.advances.empty()) {
            const float fit=float((line.width-2*inset)*int(scale))/float(extent.cx);
            if(fit<line.horizontal_scale) {
                line.horizontal_scale=(std::max)(0.25f,fit*0.998f);
                const int raw=int(std::ceil(float(line.width)/line.horizontal_scale));
                scratch_shift=std::clamp(line.x+raw-int(width),0,(std::max)(line.x,0));
            }
        }
        const int max_width=(line.width-2*inset)*int(scale),max_height=height_limit*int(scale);
        const bool too_wide=float(extent.cx)*line.horizontal_scale>float(max_width);
        if (!font || !ok || too_wide || glyph_height>max_height) {
            std::fprintf(stderr,"Native text fixed-size line overflow: region=%u pixels=%u box=%d/%d/%d/%d extent=%ld/%ld density=%.3f samples=%u limit=%d/%d horizontal=%.3f reason=%s\n",
                unsigned(line.region),line.pixels,line.x,line.y,line.width,line.height,
                extent.cx,long(glyph_height),density,scale,max_width,max_height,line.horizontal_scale,
                !font || !ok?"metrics":too_wide?"width":"height");
            if (font) {SetTextCharacterExtra(dc,0);SelectObject(dc,old_font);DeleteObject(font);} ok=false;break;
        }
        const int clear_top=(std::max)(0,line.y)*int(scale);
        const int clear_bottom=(std::min)(int(height),line.y+line.height)*int(scale);
        if (clear_bottom>clear_top) memset(static_cast<uint8_t *>(bits)+size_t(clear_top)*raster_width*4u,
            0,size_t(clear_bottom-clear_top)*raster_width*4u);
        RECT rect={(line.x+scaled(2))*int(scale),(line.y+row_top)*int(scale),
            (line.x+int(std::floor(float(line.width-inset)/line.horizontal_scale)))*int(scale),(line.y+line.height-row_bottom)*int(scale)};
        // Rasterize the full shaped line at its final position. Only its prefix
        // is visible; centering and the fixed font size never depend on reveal.
        const int saved_dc=SaveDC(dc);
        if (!saved_dc) {
            SetTextCharacterExtra(dc,0);SelectObject(dc,old_font);DeleteObject(font);ok=false;break;
        }
        if(scratch_shift)SetViewportOrgEx(dc,-scratch_shift*int(scale),0,nullptr);
        if (!rtl && line.visible_units<line.text.size()) {
            const int available=int(rect.right-rect.left)-extent.cx;
            const int origin=int(rect.left)+(line.centered ? available/2 : line.right_aligned ? available : 0);
            SIZE prefix={};
            if (line.visible_units && !GetTextExtentPoint32W(dc,line.text.c_str(),int(line.visible_units),&prefix)) {
                RestoreDC(dc,saved_dc);SetTextCharacterExtra(dc,0);SelectObject(dc,old_font);DeleteObject(font);ok=false;break;
            }
            IntersectClipRect(dc,rect.left,rect.top,
                line.visible_units ? origin+prefix.cx : rect.left,rect.bottom);
        }
        const int spare=int(rect.right-rect.left)-extent.cx;
        const int badge_side=(std::min)(int(line.pixels),(glyph_height+int(scale)-1)/int(scale)+scaled(1));
        const int badge_space=(line.key_offset==std::wstring::npos && !line.prompt.empty() && line.prompt.front()=='+') ?
            (std::min)((std::max)(0,spare),(badge_side+scaled(5))*int(scale)) : 0;
        const int origin_x=int(rect.left)+(line.centered ? (spare+badge_space)/2 :
            (line.right_aligned || (rtl && !line.source_anchor)) ? spare : 0);
        if(line.caret) {
            int end=extent.cx;
            if(rtl && FAILED(ScriptStringCPtoX(shaped.analysis,int(line.text.size())-1,TRUE,&end))) {
                RestoreDC(dc,saved_dc);SetTextCharacterExtra(dc,0);SelectObject(dc,old_font);
                DeleteObject(font);ok=false;break;
            }
            const float offset=float(origin_x+end)/float(scale)-float(line.x);
            bitmap.caret_x=(float(line.x)+offset*line.horizontal_scale)/density;
        }
        // Color boundaries use the same GDI measurement as the intact line.
        // This preserves proportional Latin advances and fixed CJK layout.
        std::vector<std::pair<int,uint32_t>> ink_runs;
        if(rtl) {
            HRGN visible=nullptr;
            const bool partial=line.visible_units<line.text.size();
            if(partial) {
                visible=CreateRectRgn(0,0,0,0);
                if(!visible)ok=false;
            }
            for(size_t at=0;ok && at<line.text.size();++at) {
                int left=0,right=0;
                if(!shaped.span(int(at),left,right)){ok=false;break;}
                if(left==right)continue;
                if(visible && at<line.visible_units) {
                    HRGN cell=CreateRectRgn(origin_x+left,rect.top,origin_x+right,rect.bottom);
                    if(!cell || CombineRgn(visible,visible,cell,RGN_OR)==ERROR)ok=false;
                    if(cell)DeleteObject(cell);
                }
                if(line.ink_colors.size()==line.text.size()) {
                    const int edge=int(std::lround(float(line.x)+
                        (float(origin_x+left)/float(scale)-float(line.x))*line.horizontal_scale));
                    ink_runs.emplace_back(edge,line.ink_colors[at]);
                }
            }
            if(visible) {
                if(ExtSelectClipRgn(dc,visible,RGN_AND)==ERROR)ok=false;
                DeleteObject(visible);
            }
            std::stable_sort(ink_runs.begin(),ink_runs.end(),[](const auto &a,const auto &b){return a.first<b.first;});
        } else if(line.ink_colors.size()==line.text.size()) {
            for(size_t at=0;at<line.text.size();++at) {
                if(at && line.ink_colors[at]==line.ink_colors[at-1])continue;
                SIZE prefix={};
                if(at && !GetTextExtentPoint32W(dc,line.text.data(),int(at),&prefix)) {
                    ok=false;break;
                }
                const int edge=int(std::lround(float(line.x)+
                    (float(origin_x+prefix.cx)/float(scale)-float(line.x))*line.horizontal_scale));
                ink_runs.emplace_back(edge,line.ink_colors[at]);
            }
        }
        if(!ok) {
            RestoreDC(dc,saved_dc);SetTextCharacterExtra(dc,0);
            SelectObject(dc,old_font);DeleteObject(font);break;
        }
        const int glyph_y=int(rect.top)+(int(rect.bottom-rect.top)-glyph_height)/2;
        const int origin_y=glyph_y-ink_top-metrics.tmAscent;
        if(lines.size()==1u)bitmap.baseline=float(glyph_y-ink_top)/float(scale);
        const auto units=(std::min)(line.visible_units,line.text.size());
#ifdef RECVX_INPUT_ART
        // Resolve the binding in the intact line, including RTL visual order.
        // Only mask the key glyphs when the atlas can actually replace them.
        const size_t start=line.key_offset;
        if(start<line.text.size() && !line.prompt.empty() &&
           line.prompt.size()<=line.text.size()-start && line.visible_units>start) {
            const size_t end=start+line.prompt.size();
            int left=extent.cx,right=0;
            bool measured=true;
            if(rtl) {
                for(size_t at=start;at<end;++at) {
                    int lo=0,hi=0;
                    if(!shaped.span(int(at),lo,hi)){measured=false;break;}
                    left=(std::min)(left,lo);
                    right=(std::max)(right,hi);
                }
            } else {
                SIZE before={},after={};
                measured=(!start || GetTextExtentPoint32W(dc,line.text.data(),int(start),&before)) &&
                    GetTextExtentPoint32W(dc,line.text.data(),int(end),&after);
                left=before.cx;
                right=after.cx;
            }
            if(measured && right>left && artwork::paint_prompt(bitmap,line.prompt,
               (origin_x+left)/int(scale),glyph_y/int(scale)+(glyph_height/int(scale)-badge_side)/2,
               (right-left)/int(scale),badge_side,line.color>>24))
                ExcludeClipRect(dc,origin_x+left,rect.top,origin_x+right,rect.bottom);
        }
#endif
        if(rtl)ok=SUCCEEDED(ScriptStringOut(shaped.analysis,origin_x,origin_y,ETO_CLIPPED,&rect,0,0,FALSE));
        else ok=ExtTextOutW(dc,origin_x,origin_y,ETO_CLIPPED,&rect,line.text.c_str(),UINT(units),
            line.advances.empty()?nullptr:line.advances.data())!=0;
        GdiFlush();RestoreDC(dc,saved_dc);SetTextCharacterExtra(dc,0);SelectObject(dc,old_font);DeleteObject(font);if (!ok) break;
        const auto *mask=static_cast<const uint8_t *>(bits);
        const int ink_x=origin_x/int(scale);
#ifdef RECVX_INPUT_ART
        if(line.key_offset==std::wstring::npos && !line.prompt.empty() && line.prompt.front()=='+' && line.visible_units) {
            artwork::paint_prompt(bitmap,line.prompt.substr(1),ink_x-badge_space/int(scale),
                glyph_y/int(scale)+(glyph_height/int(scale)-badge_side)/2,(std::max)(0,badge_space/int(scale)-scaled(5)),
                badge_side,line.color>>24);
        }
#endif
        const int ink_y=glyph_y/int(scale);
        const int ink_width=(int(extent.cx)+int(scale)-1)/int(scale);
        const int ink_height=(glyph_height+int(scale)-1)/int(scale);
        // Both edges use destination pixels. With a right-aligned origin the
        // unscaled left edge can cut off the end of a compressed Arabic run.
        const int first_x=(std::max)({0,line.x,
            line.x+int(std::floor(float(ink_x-line.x)*line.horizontal_scale))-3});
        const int last_x=(std::min)({int(width),line.x+line.width,
            line.x+int(std::ceil(float(ink_x-line.x+ink_width+4)*line.horizontal_scale))});
        const int first_y=(std::max)({0,line.y,ink_y-2});
        const int last_y=(std::min)({int(height),line.y+line.height,ink_y+ink_height+4});
        // Every pixel in this ink box is overwritten below. Bound lookups to
        // this box so per-glyph source-positioned runs need no full-frame clear.
        for (int y=first_y;y<last_y;++y) for (int x=first_x;x<last_x;++x) {
            unsigned sum=0;
            for (unsigned sy=0;sy<scale;++sy) for (unsigned sx=0;sx<scale;++sx) {
                const float source_x=line.horizontal_scale==1.0f?float(x*int(scale)+int(sx)):
                    float(line.x*int(scale))+
                    (float(x*int(scale)+int(sx))-float(line.x*int(scale)))/line.horizontal_scale;
                const float sample_x=source_x-float(scratch_shift*int(scale));
                if(sample_x<0.0f || sample_x>=float(raster_width))continue;
                const size_t i=((size_t(y)*scale+sy)*raster_width+size_t(sample_x))*4u;
                sum+=(std::max)(mask[i],(std::max)(mask[i+1],mask[i+2]));
            }
            coverage_mask[size_t(y)*width+unsigned(x)]=uint8_t((sum+scale*scale/2u)/(scale*scale));
        }
        auto coverage=[&](int x,int y)->unsigned {
            return x<first_x || y<first_y || x>=last_x || y>=last_y ? 0 : coverage_mask[size_t(y)*width+unsigned(x)];
        };
        for (int y=first_y;y<last_y;++y)
            for (int x=first_x;x<last_x;++x) {
                const unsigned fill=coverage(x,y);
                // Options and clean atlas runs request plain ink. Avoid nine
                // neighbours per pixel, including whitespace and blank rows.
                if(!line.decorated && !fill)continue;
                unsigned outline=0;
                if(line.decorated)for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
                    outline=(std::max)(outline,coverage(x+dx,y+dy));
                const unsigned shadow=line.decorated ? coverage(x-2,y-2)*3u/4u : 0u;
                // Compose antialiased layers back to front. Coverage remains
                // grayscale; only the deliberately colored outline/shadow
                // differs from the source-authored fill (including highlights).
                const unsigned outline_over_shadow=outline+shadow*(255u-outline)/255u;
                const unsigned coverage_alpha=fill+outline_over_shadow*(255u-fill)/255u;
                uint32_t ink_color=line.color;
                for(const auto &run:ink_runs) {
                    if(x<run.first)break;
                    ink_color=run.second;
                }
                const unsigned opacity=(ink_color>>24)&255u;
                const unsigned alpha=coverage_alpha*opacity/255u;
                if (!alpha) continue;
                const size_t i=(size_t(y)*width+unsigned(x))*4u;
                // Source-over with straight-alpha output, including repeated source rows.
                const unsigned previous=bitmap.rgba[i+3]*(255u-alpha)/255u;
                const unsigned combined=alpha+previous;
                for (unsigned channel=0;channel<3;++channel) {
                    const unsigned tint=(ink_color>>(16u-8u*channel))&255u;
                    // Dark coffee #5C4030, gray-black #202020.
                    const unsigned coffee[3]={92u,64u,48u},gray_black[3]={32u,32u,32u};
                    const unsigned edge=coffee[channel]*outline+
                        gray_black[channel]*shadow*(255u-outline)/255u;
                    const unsigned ink=tint*fill+edge*(255u-fill)/255u;
                    bitmap.rgba[i+channel]=uint8_t((std::min)(255u,
                        (ink*opacity/255u+bitmap.rgba[i+channel]*previous)/combined));
                }
                bitmap.rgba[i+3]=uint8_t(combined);
            }
    }
    SelectObject(dc,old_bitmap);DeleteObject(dib);DeleteDC(dc);
    if (ok) output=std::move(bitmap);return ok;
}
bool recvx_ui_text_prepare(recvx::QuadRenderer &renderer,unsigned slot,RecvxUiTextTexture &owner,
    const std::vector<RecvxUiLine> &lines,unsigned width,unsigned height) {
    const auto prepare_begin=std::chrono::steady_clock::now();
    const float density=renderer.ui_pixel_density();
    std::wstring key=recvx_ui_language_name();key+=L":"+std::to_wstring(width)+L":"+std::to_wstring(height)+
        L":"+std::to_wstring(density)+L":"+std::to_wstring(font_revision);
    for (const auto &line:lines) {
        key+=L"|"+std::to_wstring(line.text.size())+L":"+line.text+L":"+
            std::to_wstring(line.x)+L":"+std::to_wstring(line.y)+L":"+std::to_wstring(line.width)+L":"+
            std::to_wstring(line.height)+L":"+std::to_wstring(line.pixels)+L":"+
            std::to_wstring(line.color)+L":"+std::to_wstring(line.centered)+L":"+
            std::to_wstring(line.sans)+L":"+std::to_wstring(line.weight)+L":"+
            std::to_wstring(line.letter_spacing)+L":"+std::to_wstring(line.visible_units)+L":"+std::to_wstring(unsigned(line.region))+L":"+std::to_wstring(line.horizontal_scale)+L":"+line.face+L":"+std::to_wstring(line.decorated)+L":"+std::to_wstring(line.source_anchor)+L":"+std::to_wstring(line.right_aligned)+L":"+std::to_wstring(line.check_coverage)+L":"+std::to_wstring(line.key_offset);
        if(line.caret)key+=L":caret";
        if(line.italic)key+=L":italic";
        if(line.menu_fit)key+=L":menu";
        if(line.language!=RecvxUiLanguage::Automatic)key+=L":lang"+std::to_wstring(unsigned(line.language));
        if(!line.prompt.empty())key+=L"@"+std::wstring(line.prompt.begin(),line.prompt.end());
        for(auto value:line.advances)key+=L","+std::to_wstring(value);
        for(auto value:line.ink_colors)key+=L";"+std::to_wstring(value);
    }
    if (owner.key!=key || !renderer.texture_available(slot)) {
        RecvxUiBitmap bitmap;
        if (!recvx_ui_raster(width,height,lines,bitmap,density) ||
            !renderer.texture_slot(slot,bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size())) return false;
        owner.caret_x=bitmap.caret_x;
        owner.key=std::move(key);
        const double elapsed_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-prepare_begin).count();
        if(elapsed_ms>50.0)std::fprintf(stderr,"Native text slow raster-upload: slot=%u lines=%zu density=%.3f texture=%ux%u elapsed_ms=%.3f\n",
            slot,lines.size(),density,bitmap.width,bitmap.height,elapsed_ms);
    }
    return true;
}
bool recvx_ui_text_draw(recvx::QuadRenderer &renderer,unsigned slot,RecvxUiTextTexture &owner,
    const std::vector<RecvxUiLine> &lines,unsigned width,unsigned height) {
    if(!recvx_ui_text_prepare(renderer,slot,owner,lines,width,height))return false;
    const recvx::Quad q={0,0,float(width),float(height),0,0,1,1,{1,1,1,1}};
    return renderer.select_texture(slot) && renderer.draw(q,true,true);
}
