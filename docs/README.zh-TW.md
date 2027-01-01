# RECVX Native · 繁體中文

[简体中文](README.zh-CN.md) · **繁體中文** · [English](README.en.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [العربية](README.ar.md) · [Čeština](README.cs.md) · [Deutsch](README.de.md) · [Español (España)](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Français](README.fr.md) · [Italiano](README.it.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [Українська](README.uk.md)

**惡靈古堡：聖女密碼 完全版** · v1.0.99 · Windows x64

重返洛克福特島。在 Windows 上以經典的固定視角探索，或切換到越肩視角，親自瞄準敵人。

**觀看專案介紹** · [Bilibili (中文)](https://www.bilibili.com/video/BV1AESJziEuV/) · [YouTube (英文)](https://www.youtube.com/watch?v=9jsOD5zvxcE)

[下載 Windows 版](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [選用擴充包](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [玩家指南 ↗](https://recvx.com/?lang=zh-TW#features)

> 187 MB · 需自備美版 PS2 光碟映像檔（ISO，`SLUS-20184`）

**[版本說明 · v1.0.99](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99)**　修正開櫃後改造 Glock 17 或攻擊水中喪屍時可能退出的問題。讀取倉庫快照或重試會恢復繼承的敵人音效。裝彈可用擴充背包最後兩格的彈藥。一般受擊後持續按住瞄準和射擊即可續射。

恢復喪屍背部的 C4，改善掃描光、玻璃前後的爆炸顯示及跳過開門時的音樂淡出。編輯右欄設定時，滑鼠經過左欄不會切頁。 升級前請備份存檔與自訂快照目錄。新版可讀取舊快照。繼承其他房間敵人音效的快照使用格式 3，需 v1.0.99 以上版本。打字機存檔格式不變。

[八幅家主肖像的修復](https://recvx.com/?lang=zh-TW#portraits) · [現代存檔與歷史](https://recvx.com/?lang=zh-TW#history)

## 從美版 PS2 到 Windows 原生版

從固定鏡頭、越肩瞄準到打字機存檔與進房快照，以下依玩法介紹 v1.0.99 的特色。文中的快捷鍵皆為預設值，若已改過按鍵，請以遊戲內的提示為準。部分內容涉及敵人與劇情演出。

## 畫面與音效

### 解析度與畫面比例

視窗大小與場景算圖解析度可分別設定，支援無邊框全螢幕。可選用 480p 到 4K 的預設值，或自行輸入尺寸。除了原本的 4:3，同時安裝 `ui` 和 `textures` 包即可使用 16:9。部分固定鏡頭已配合寬螢幕重新取景。素材不足時會改用 4:3。畫面更新率可不限，或設在 30–240 FPS 之間，遊戲邏輯仍每秒更新 30 次。

### 光影與霧氣

固定鏡頭會依機位調淡霧氣，越肩視角則採用房間平均值。關閉此功能即可恢復原版霧氣。開啟增強照明後，燈具會照亮周圍環境，四種品質設定可同時計算最多 3、4、6 或 8 個局部光源。角色可選柔和的輪廓陰影或原版陰影。手電筒獨立控制。

### 畫質與色調

預設使用 Direct3D 11，支援材質過濾、非等向性過濾、MSAA、FXAA、TAA 與 FSR 1。DLSS、DLAA、XeSS 需搭配相容的硬體、驅動程式與執行階段元件。使用時間性反鋸齒時請關閉 MSAA。可調整曝光、暗部、對比、飽和度、銳利度與介面亮度，也能恢復原始色調。

### 高畫質影片與選單

`movies` 包提供 1080p、約 59.94 FPS 的高畫質 CG，保留影片比例並與原版音軌同步。缺少對應檔案時會播放原版影片。`ui` 包更新選單、道具圖示和介面貼圖，`audio` 包可換用日版標題語音。可選立體聲或單聲道。

### 音樂鑑賞

在「音樂鑑賞」中收藏曲目、拖曳進度列，或按左右鍵跳轉 10 秒。支援清單循環及背景播放，部分曲目附同步歌詞。

## 視角與操作

### 經典與現代模式

劇情模式中按 `F10` 切換。經典模式下，可用左搖桿或數字鍵盤的 8、5、4、6 依畫面方向移動。方向鍵和 WASD 仍以角色面向為準。現代模式用 `WASD` 或左搖桿移動，滑鼠或右搖桿轉動鏡頭。按住滑鼠右鍵瞄準、左鍵射擊，控制器則用 `LT/RT` 或 `L2/R2`。瞄準時可換肩避開牆角遮擋，`MR-7` 可開啟瞄準鏡調整倍率。

### 快速切換武器與探索

現代模式中輕按 1–4 或方向鍵切換武器，長按編輯欄位，選空欄即可卸下武器。按 R 裝填彈藥，T 開關手電筒。在電腦終端機可直接輸入英文字母和數字，按 Backspace 刪除、Enter 送出、Esc 離開。

### 控制器與按鍵配置

經典與現代模式可分別儲存鍵鼠和控制器的配置，每個動作最多可設三組按鍵。可調整滑鼠靈敏度、搖桿死區、扳機觸發門檻，並選擇按住或點按奔跑。支援控制器震動與按鍵圖示。系統辨識到 PS5 DualSense 後，現代模式的自適應扳機會依武器改變瞄準和射擊時的阻力，可與震動分開關閉。

### 語言與字幕

安裝程式、啟動器和遊戲支援 18 種語言，可跟隨 Windows 顯示語言。遊戲語言也能獨立設定。安裝 `text` 包可取得譯文與字幕。自動模式下，英文預設不顯示字幕，其他語言有對應台詞時便會顯示。也可手動開關。

### 自定義操作

開啟「操作」，先選經典或現代模式，再選鍵盤與滑鼠或控制器。每個動作有三個按鍵欄，可以給同一個動作安排不同的按鍵。選中一欄，確認後按下新鍵。想清空這一欄，再輸入一次相同的鍵即可。改好後記得儲存。

| 自定義操作 | 經典模式操作 | 現代模式操作 |
| --- | --- | --- |
| 瞄準 | `X / RMB` | `RMB / Q` |
| 瞄準 + 射擊或揮刀 | `C / J / LMB` | `LMB / E` |
| 換彈 | `R` | `R` |
| 互動／調查 | `J / Space / C` | `F / Space` |
| 跑步 | `V` | `Shift` |
| 瞄準 + 換肩 | — | `Shift` |
| 瞄準 + 射擊模式 | `B` | `B` |
| 瞄準 + 開關 MR-7 狙擊鏡 | — | `MMB / V` |
| 瞄準 + 切換目標 | `Shift` | `Mouse 4 / C` |
| 手電筒 | — | `T` |
| 道具欄 | `Z / O` | `Tab / O` |
| 地圖 | `Tab / I` | `M` |
| 設定／暫停選單 | `LCtrl / Esc / Pause` | `Esc / LCtrl / Pause` |
| 跳過劇情 | `LCtrl / Z` | `Esc / Space` |
| 跳過開門或樓梯 | `Space / C / J` | `Space / F / Esc` |

## 存檔與遊戲流程

### 打字機與進房快照

使用打字機仍需消耗色帶。劇情模式可另開現代存檔，快照不消耗色帶。讀取快照會回到剛進房的那一刻，即使在戰鬥後才儲存，房內的戰鬥與拾取也要重來。

### 手動與自動存檔欄位

按右 Alt 加主鍵盤 1–7 儲存，右 Ctrl 加 0–9 讀取。用減號和加號切換欄位，`F7` 儲存、`F8` 讀取目前欄位。自動快照依序寫入 8、9、0，寫滿後最新紀錄一律放在 0。預設不允許手動覆寫自動欄位。

### 開門、樓梯與劇情

開門及上下樓梯的動畫可完整播放、手動略過或自動略過，預設為手動。按 `F4` 切換模式。另可略過開場或自動略過劇情。無法直接略過的演出會快轉，到需要操作時交還控制權。

## 現代存檔與歷史

劇情模式下，在「增強設定 → 現代存檔」開啟功能並儲存設定。新安裝時預設關閉，啟用後進房就會自動儲存。手動存檔也會記錄進房時的狀態。即使打完一場戰鬥才存檔，讀取時仍會回到入口。快照不耗色帶，重要進度可另用打字機儲存。

可以操控角色時按 F2，或暫停後選「遊戲管理 → 讀取現代存檔」。依房間名稱、編號或備註搜尋，再比對縮圖、遊戲時長和本機儲存時間。可篩選同一工作階段或版本。想再次穿過某扇門，請先收藏出發房間的記錄。

用 − 和 + 切換欄位，F7 儲存、F8 直接讀取。右 Alt 加主鍵盤 1–7 指定儲存，右 Ctrl 加 0–9 直接讀取。自動存檔依序寫入 8、9、0，寫滿後新檔進入 0，較早的記錄移入歷史。預設共保留 10 份，也可選 3、30、100 或無限。手動存檔和收藏另計。

清理只會移除符合篩選條件、已歸檔且未收藏的自動存檔。只寫備註無法防止清理。分享時請傳送「匯出」產生的 .rqz，私人備註會留在本機。匯入後到收藏中手動讀取。備份請退出遊戲，複製整個 saves/states/，包括 history/ 和 exports/。

## 挑戰與戰鬥

### 敵人血量與傷害數字

在「輔助功能」中可持續顯示敵人血量，或只在受傷後顯示約 3 秒。血量與傷害數字預設關閉，開啟血量會連帶開啟數字，之後可個別設定。

### 困難模式

開始新遊戲時可選困難。以普通難度為基準，殭屍的初始體力約為 1.7 倍，部分敵人的接觸傷害提高約 20%。各種敵人和頭目分別調整。中毒、劇情即死與特殊擊倒條件仍依原有規則處理。

### 戰鬥模式與傭兵模式

戰鬥模式可用第一人稱、經典第三人稱或現代第三人稱挑戰清場，三種玩法分別計時。在 v1.0.99 選取傭兵模式後只會播放提示音，無法進入。

### 槍械與隨機爆頭

對殭屍和殭屍犬，每發命中的子彈都會判定一次。關閉手槍強化後，克蕾兒的手槍有 5% 機率爆頭，改裝後為 10%。克里斯的手槍為 7%，改裝後為 15%，`M-100P` 為 8%。手槍強化優先於隨機判定，可按 `F5` 切換總開關，或依敵人種類個別設定。部分頭目仍須多次命中。

### 命中與斷肢效果

爆頭後能看見頭部缺損與頸部斷面。硫酸彈致死時有專屬的頭部與腿部效果。殭屍斷腿後，殘肢會留在地上，爬行時可能留下拖痕。按 `F6` 切換這些視覺效果，傷害不變。獵殺者致命攻擊的斬首演出可單獨關閉。

## 速通與練習

### 內建 LiveSplit 計時器

採用 livesplit-core，可同時查看遊戲時間、實際經過時間、練習計時與自動分段。可選精簡或完整面板、供擷取用的獨立視窗，或兩者一起顯示。隱藏面板後仍會計時。可依章節、頭目或房間分段，另有小刀、火箭筒和 S 級等路線。自訂路線會在下一局讀取 `personal/route.txt`。

### 無敵、生命保護與無限彈藥

無敵優先於生命保護。生命保護會保留受擊動作。滿血保護可防止中毒，30 HP 和 1 HP 兩檔仍會中毒，也能治療，普通傷害不會讓體力低於設定值。三檔都能防止即死。無限彈藥可獨立開啟。

### 編輯道具欄

角色可正常操作時，可依分類尋找武器、彈藥、藥品或關鍵物品，替換道具或調整數量，再確認套用。離開設定會捨棄尚未套用的修改。雙格道具需要兩個空位。加入劇情道具不會觸發事件或擴充背包。

### 移動至指定房間

依區域、房間、場景版本與原始入口選擇目的地，也能預覽相鄰房間。移動後保留目前角色與劇情進度，跨章節可能影響事件觸發。套用道具修改或傳送後，本局視為練習，不計成績與獎勵。自動存檔設定不變，建議先另存一份。

## 角色與原版光碟特典

### 替換玩家與劇情角色外觀

玩家和劇情角色可分別換裝。克蕾兒、賽車服克蕾兒、克里斯、史提夫和威斯卡可使用各自的動作與語音，其餘玩家模型沿用劇情角色的動作與語音。換裝會保留道具和劇情進度，部分角色還能單獨穿脫外套。

### Wii 版九種外觀

匯入 Wii 美版《惡靈古堡：黑暗面編年史》`SBDE08 Rev 0` 的 RVZ 檔。克蕾兒、克里斯和史提夫各有兩套，另有亞弗雷德、禮服版亞蕾克西亞與第一型態亞蕾克西亞。啟動器中的選擇僅在本次啟動生效，若要保留設定，請在遊戲內儲存。

### Dreamcast 美版初版

第一片光碟提供史提夫的初版髮型與頭像、威斯卡的戰鬥模式照片及結算圖。加裝 `dc-hd` 包即可使用高畫質照片。第二片可還原威斯卡與亞蕾克西亞的初版對決及後續戰鬥銜接。每片的 CUE 和三個 BIN 音軌檔須放在同一資料夾。缺少對應資源時沿用 PS2 版。

## 安裝指南

建議使用 Windows 10 或 11 x64、支援 Direct3D 11 功能等級 11_0 的顯示卡及 Visual C++ v14 x64。請預留 20 GB，另需轉換用的暫存空間。

[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [SHA256SUMS.txt](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/SHA256SUMS.txt) · [Verify-SHA256.cmd](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/Verify-SHA256.cmd) · [Visual C++ x64](https://aka.ms/vc14/vc_redist.x64.exe)

1. 將 EXE 和下方兩個驗證檔案存入同一個資料夾。執行 `Verify-SHA256.cmd`，確認畫面顯示「SHA-256 OK」。
2. 執行安裝程式，選擇有寫入權限的資料夾，並指定您依法從自有的美版 PS2 光碟製作的 ISO 檔。其他光碟映像檔可略過。
3. 依需求選取擴充包。透過桌面捷徑或 `NativeLauncher.exe` 開啟啟動器，設定語言與解析度，再啟動遊戲。

[Gitee · v1.0.99](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99) · .7z.001 + .7z.002 · 將 Gitee 的兩個分割檔和兩個驗證檔放在同一個資料夾。執行 Verify-SHA256.cmd，確認顯示 SHA-256 OK 後，用 7-Zip 開啟 .001 解壓縮。

## 選用擴充包

[開啟 Google 雲端硬碟](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · 勾選想要的功能，再依清單從 Google 雲端硬碟下載對應的 ZIP 檔。請保留原始檔名，無需解壓縮。日後也能透過啟動器加裝。

- **翻譯文字與字幕**  `recvx-text-v1.0.89.zip`
- **16:9 寬螢幕與高畫質介面**  `recvx-ui-v1.0.0.zip` + `recvx-textures-v1.0.0.zip`
- **高畫質 CG 影片**  `recvx-movies-v1.0.0.zip`
- **日版標題畫面語音**  `recvx-audio-v1.0.0.zip`
- **Dreamcast 高畫質照片**  `recvx-dc-hd-v1.0.0.zip`
- **高清場景與角色**  `recvx-hd-textures-v1.2.0.zip` · 5.53 GiB

與高清介面及寬螢幕背景分開安裝，請另留至少 6 GiB。按 F11 暫時切換原版與高清貼圖。

高畫質包部分細節素材來自 JuanchoTexHD / JuanchoTex HD · RE-ENHANCE

若要使用高畫質照片，請先匯入 Dreamcast 美版初版的第 1 片光碟。

## 常見問題

### 需要模擬器嗎？

不需要。遊戲可直接在 Windows 上執行。安裝程式會從您自備的美版 PS2 光碟映像檔匯入遊戲資料。

### 如何加入其他版本的內容？

在啟動器中匯入 Dreamcast 美版初版的 CUE 檔，每個 CUE 檔須搭配三個 BIN 軌道檔，即可加入角色細節與另一版的對決場景。匯入 Wii 美版《惡靈古堡：黑暗面編年史》的 RVZ 檔（`SBDE08 Rev 0`），可取得九種角色外觀。

### 如何保留存檔與設定？

關閉遊戲與啟動器，備份 saves 資料夾、`config.ini` 和 `launcher.lang`。安裝時選擇原有的公開版安裝資料夾。

## 從原始碼建置

Python 3.11+ · Visual Studio 2026 / MSVC x64 · Windows SDK · CMake 4.2+

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

[default.ini](../native/config/default.ini) · [SDK](../deps/manifests/runtime-packages.json) · [GitHub](https://github.com/alexpad308/recvx-native) · [Gitee](https://gitee.com/Alexpad/recvx-native) · [回報問題與提供意見 ↗](https://github.com/alexpad308/recvx-native/issues)

本專案由玩家自發製作，與 CAPCOM 無隸屬關係，亦未獲官方認可。遊戲素材及商標的權利歸各自的權利人所有。

[GPL-3.0-or-later](../LICENSE) · [NOTICE](../NOTICE.md) · [關於使用 Claude 的請求](../CLAUDE.md)
