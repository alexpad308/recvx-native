#include "platform/pc/modern/app/host_overlay.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
using Microsoft::WRL::ComPtr;



// BEGIN OFFLINE TRADITIONAL HOST TEXT
namespace {
const wchar_t *traditional_host_text[][2] = {
    {L"原版场景与角色",L"原版場景與角色"},
    {L"高清场景与角色",L"高畫質場景與角色"},
    {L"高清贴图包不可用，沿用原图",L"高畫質貼圖包無法使用，沿用原圖"},
    {L"无法传送：当前没有运行中的游戏。",L"目前沒有進行中的遊戲，無法傳送。"},
    {L"拒绝传送：正在门转场中。",L"正在過門，暫時無法傳送。"},
    {L"拒绝传送：上一次传送还没完成。",L"上一次傳送尚未完成。"},
    {L"FPS行位：-1首行，0..31依次向下",L"FPS 行位：-1 首行，0..31 依序向下"},
    {L"声音输出可选 stereo 立体声或 mono 单声道。",L"聲音輸出可選 stereo 立體聲或 mono 單聲道。"},
    {L"高清影片：true/false；下部影片生效，缺失或无效时使用原版",L"高畫質影片：true/false；下一部影片生效，缺少或無效時使用原版"},
    {L"对白/解说字幕：true/false",L"對話與旁白字幕：true/false"},
    {L"文本目录文件，重启生效",L"文字目錄檔案，重新啟動後生效"},
    {L"调色 LUT 文件，留空关闭，重启生效",L"調色 LUT 檔案，留空關閉，重新啟動後生效"},
    {L"软复位键，None 禁用",L"軟重設按鍵，None 停用"},
    {L"帧率显示快捷键，None 禁用",L"幀率顯示快捷鍵，None 停用"},
    {L"过门模式快捷键，None 禁用",L"過門模式快捷鍵，None 停用"},
    {L"手枪强化快捷键，None 禁用",L"手槍強化快捷鍵，None 停用"},
    {L"爆头表现快捷键，None 禁用",L"爆頭效果快捷鍵，None 停用"},
    {L"人物阴影光源/方向调试绘制与文字：true/false",L"人物陰影光源與方向的偵錯圖形及文字：true/false"},
    {L"切换操作角色或外观。按 Home 关闭控制台后生效，切换成功后可重新打开并用 save 保存。original 恢复剧情角色。",L"切換操作角色或外觀。按 Home 關閉主控台後生效，切換成功後可重新開啟並用 save 儲存。original 恢復劇情角色。"},
    {L"鼠标镜头与瞄准灵敏度，25–300%",L"滑鼠視角與瞄準靈敏度，25–300%"},
    {L"经典跑步切换，关闭为长按",L"經典模式切換跑步，關閉為長按"},
    {L"现代跑步切换，关闭为长按",L"現代模式切換跑步，關閉為長按"},
    {L"现代模式按武器调整自适应扳机阻力",L"現代模式依武器調整自適應扳機阻力"},
    {L"进房快照默认右 Ctrl 加 0–9 读档，右 Alt 加 1–7 存档。",L"進房快照預設右 Ctrl 加 0–9 讀取，右 Alt 加 1–7 儲存。"},
    {L"越肩视角、自由移动和摇杆瞄准。true/false",L"越肩視角、自由移動與搖桿瞄準。true/false"},
    {L"切换越肩视角。默认 F10，None 禁用",L"切換越肩視角。預設 F10，None 停用"},
    {L"跳过开门：off 关闭 / manual 手动 / auto 自动",L"跳過開門：off 關閉 / manual 手動 / auto 自動"},
    {L"用键盘直接输入终端密码（true/false）",L"用鍵盤直接輸入終端機密碼（true/false）"},
    {L"自动跳过剧情，无法直接跳过时快进（true/false）",L"自動跳過劇情，無法直接跳過時快轉（true/false）"},
    {L"现代模式短按 1–4 或十字键切换，空槽卸装，长按编辑",L"現代模式短按 1–4 或方向鍵切換，空欄卸下，長按編輯"},
    {L"显示速攻计时与房间分段",L"顯示速通計時與房間分段"},
    {L"选择游戏内面板、独立窗口或同时显示 (compact|full|window|both)",L"選擇遊戲內面板、獨立視窗或同時顯示 (compact|full|window|both)"},
    {L"下一局生效。战斗模式单独分段。自定义读取 personal/route.txt (chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom)",L"下一局生效。戰鬥模式獨立分段。自訂路線讀取 personal/route.txt (chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom)"},
    {L"设置游戏内计时面板的位置 (right|left)",L"設定遊戲內計時面板的位置 (right|left)"},
    {L"调节游戏内面板的不透明度 (90|100|75|60|45)",L"調整遊戲內面板的不透明度 (90|100|75|60|45)"},
    {L"下一局联动本机相同路线的 LiveSplit",L"下一局連動本機相同路線的 LiveSplit"},
    {L"暗黑历代记 克莱尔（0/1/2）",L"黑暗編年史 克蕾兒（0/1/2）"},
    {L"暗黑历代记 克里斯（0/1/2）",L"黑暗編年史 克里斯（0/1/2）"},
    {L"暗黑历代记 史蒂夫（0/1/2）",L"黑暗編年史 史提夫（0/1/2）"},
    {L"暗黑历代记 阿尔弗雷德（0/1）",L"黑暗編年史 阿爾弗雷德（0/1）"},
    {L"暗黑历代记 阿莱克西亚 · 裙装（0/1）",L"黑暗編年史 亞蕾克西亞 · 裙裝（0/1）"},
    {L"暗黑历代记 阿莱克西亚 · 第一形态（0/1）",L"黑暗編年史 亞蕾克西亞 · 第一形態（0/1）"},
    {L"下次进房使用初版对决（true/false）",L"下次進房使用初版對決（true/false）"},
    {L"克莱尔剧情服装（auto/default/alternate）",L"克蕾兒劇情服裝（auto/default/alternate）"},
    {L"初版史蒂夫发型和配图，下次载入资源生效（true/false）",L"初版史提夫髮型與圖片，下次載入資源生效（true/false）"},
    {L"初版威斯克选人照和结算图（true/false）",L"初版威斯卡選人照與結算圖（true/false）"},
    {L"下次启动跳过标志和开场影片（true/false）",L"下次啟動跳過標誌與開場影片（true/false）"},
    {L"已接入敌人的全局手枪测试。各敌人的命中阈值见独立项帮助。关闭后按独立开关生效。",L"所有已支援敵人的手槍測試。命中門檻請見各敵人的說明。關閉後依個別設定。"},
    {L"无敌，免受攻击和即死，优先于锁血。true/false",L"無敵，免受攻擊和即死，優先於鎖血。true/false"},
    {L"off 关闭，full 始终满血并免疫中毒，caution 橙血保底（30），one 1 血保底。两种保底均可中毒，开启后均防即死。",L"off 關閉，full 維持滿血並免疫中毒，caution 保留 30 點，one 保留 1 點。兩種保底均可中毒，啟用後均防即死。"},
    {L"无限弹，射击不消耗已装弹药。true/false",L"無限彈藥，射擊不消耗已裝填的彈藥。true/false"},
    {L"丧尸/犬类概率致死：true/false（handgun_kills优先）",L"喪屍與犬類隨機致死：true/false（handgun_kills 優先）"},
    {L"增强场景光照（true/false）",L"增強場景光照（true/false）"},
    {L"局部光源数量（low/medium/high/ultra）",L"局部光源數量（low/medium/high/ultra）"},
    {L"按镜头减淡雾气：true/false",L"依鏡頭減淡霧氣：true/false"},
    {L"silhouette人物轮廓 / original原版（互斥，默认silhouette）",L"silhouette 人物輪廓 / original 原版（互斥，預設 silhouette）"},
    {L"猎杀者首狩断头效果：true/false",L"獵殺者致命攻擊的斷頭效果：true/false"},
    {L"手柄默认键位。auto 跟随系统，jp 圆圈确认，us 叉确认。自定义键位优先。",L"控制器預設按鍵。auto 跟隨系統，jp 圓圈確認，us 叉號確認。自訂按鍵優先。"},
    {L"手柄震动可选 true 或 false，自适应扳机单独设置。",L"控制器震動可選 true 或 false，自適應扳機另行設定。"},
    {L"画面水平位置 -10 到 10，正值向右，0 居中。",L"畫面水平位置 -10 到 10，正值向右，0 置中。"},
    {L"画面垂直位置 -10 到 10，正值向下，0 居中。",L"畫面垂直位置 -10 到 10，正值向下，0 置中。"},
    {L"画幅：16:9（默认）或 4:3。缺少高清素材时使用 4:3。",L"畫面比例：16:9（預設）或 4:3。缺少高畫質素材時使用 4:3。"},
    {L"影片调色边缘柔化聚焦：true/false",L"影片調色邊緣柔化聚焦：true/false"},
    {L"显示自动快照提示与底部预览。（true/false）",L"顯示自動快照提示與底部預覽。（true/false）"},
    {L"快照目录，相对当前INI；下次请求使用新目录",L"快照目錄，相對於目前的 INI，下次請求使用新目錄"},
    {L"读取进房快照，默认右 Ctrl 加数字键。None 禁用。",L"讀取進房快照，預設右 Ctrl 加數字鍵。None 停用。"},
    {L"保存进房快照，默认右 Alt 加数字键。None 禁用。",L"儲存進房快照，預設右 Alt 加數字鍵。None 停用。"},
    {L"快照操作组合键；Plus/Minus包含小键盘；None禁用",L"快照操作組合鍵；Plus/Minus 包含數字鍵盤；None 停用"},
    {L"清晰度。负值柔化，正值锐化。FSR 1 下不额外锐化",L"清晰度。負值柔化，正值銳化。FSR 1 下不額外銳化"},
    {L"画面调节，按 INI 范围校验",L"畫面調整，依 INI 範圍檢查"},
    {L"旧版初始键位，classic_keys 中的独立动作优先。",L"舊版初始按鍵，classic_keys 中的獨立動作優先。"},
    {L"旧版初始键位，modern_keys 中的独立动作优先。",L"舊版初始按鍵，modern_keys 中的獨立動作優先。"},
    {L"旧版手电筒初始键位，优先使用 modern_keys.light",L"舊版手電筒初始按鍵，優先使用 modern_keys.light"},
    {L"旧版换弹初始键位，优先使用 modern_keys.reload",L"舊版換彈初始按鍵，優先使用 modern_keys.reload"},
    {L"旧版手柄初始键位，独立动作优先。",L"舊版控制器初始按鍵，獨立動作優先。"},
    {L"保存后生效",L"儲存後生效"},
    {L"重启后生效",L"重新啟動後生效"},
    {L"当前界面不能操作快照。",L"目前畫面無法操作快照。"},
    {L"已排队传送：",L"已排入傳送佇列："},
    {L"goto <章节> <房间> 传送到该房间；不带参数列出章节。",L"goto <章節> <房間> 傳送到該房間；不帶參數列出章節。"},
    {L"匹配过多，请缩小范围。",L"結果過多，請縮小範圍。"},
    {L"没有匹配该英文名或 RM 编号的房间。",L"沒有符合該英文名稱或 RM 編號的房間。"},
    {L"goto <章节> 列出房间；goto <章节> <房间> 传送到 POS 0；goto <场景> <房间> <入口> 直接指定；goto <词> 搜索英文名或 RM 编号。",L"goto <章節> 列出房間；goto <章節> <房間> 傳送到 POS 0；goto <場景> <房間> <入口> 直接指定；goto <詞> 搜尋英文名稱或 RM 編號。"},
    {L"goto：先列章节，goto <章节> <房间> 传送到 POS 0，goto <场景> <房间> <入口> 精确指定，goto <词> 搜索英文名或 RM 编号。模式和入口限制与房间穿越相同，穿越后本局按练习处理。",L"goto：先列章節，goto <章節> <房間> 傳送到 POS 0，goto <場景> <房間> <入口> 精確指定，goto <詞> 搜尋英文名稱或 RM 編號。限制與房間移動相同，傳送後本局視為練習。"},
    {L" 可选角色和外观：",L" 可選角色與外觀："},
    {L"请回到可自由操作的状态，等待切换完成后再保存。",L"請回到可自由操作的狀態，等待切換完成後再儲存。"},
    {L"无法切换到：",L"無法切換至："},
    {L"现代存档不可用",L"現代存檔無法使用"},
    {L"正在跳过…",L"正在跳過…"},
    {L"切换失败，已保留原外观。",L"切換失敗，已保留原外觀。"},
    {L"外观已切换，配置写入失败。",L"外觀已切換，設定寫入失敗。"},
    {L"已切换角色外观",L"已切換角色外觀"},
    {L"已到达目标房间",L"已抵達目標房間"},
    {L"all=false 时，三次有效手枪命中致死。",L"all=false 時，三次有效手槍命中致死。"},
    {L"all=false 时，一次有效手枪命中致死。",L"all=false 時，一次有效手槍命中致死。"},
    {L"三个独立键位，用逗号分隔。可用 F,Mouse4,None 或 WheelUp，None 清空对应位置，default 恢复本行默认键位。",L"三個獨立按鍵，以逗號分隔。可用 F,Mouse4,None 或 WheelUp，None 清除該欄，default 恢復本行預設按鍵。"},
    {L"三个实体按键，用逗号分隔。可用 button4,pov_up,None，None 清空对应位置，default 恢复本行默认键位。",L"三個實體按鍵，以逗號分隔。可用 button4,pov_up,None，None 清除該欄，default 恢復本行預設按鍵。"},
    {L"练习",L"練習"},
    {L"克莱尔",L"克蕾兒"},
    {L"经典",L"經典"},
    {L"阿尔弗雷德与暴君",L"阿爾弗雷德與暴君"},
    {L"喷气机起飞",L"噴射機起飛"},
    {L"角色选择",L"角色選擇"},
    {L"诺斯费拉图",L"諾斯費拉圖"},
    {L"阿莱克西亚终战",L"亞蕾克西亞終戰"},
    {L"大厅的阿莱克西亚",L"大廳的亞蕾克西亞"},
    {L"巨虫",L"巨蟲"},
    {L"克里斯与威斯克",L"克里斯與威斯卡"},
    {L"威斯克与克莱尔 1",L"威斯卡與克蕾兒 1"},
    {L"威斯克与克莱尔 2",L"威斯卡與克蕾兒 2"},
    {L"威斯克与克莱尔 3",L"威斯卡與克蕾兒 3"},
    {L"当前无法穿越房间",L"目前無法穿越房間"},
    {L"当前模式下无法选择该房间或入口。",L"目前模式下無法選擇該房間或入口。"},
    {L"（仅预览）",L"（僅預覽）"},
    {L"已进入练习房间",L"已進入練習房間"},
    {L"房间切换超时",L"房間切換逾時"},
    {L"穿越已取消，请检查操控状态和入口",L"穿越已取消，請檢查操控狀態和入口"},
    {L"正在读档…",L"正在讀檔…"},
    {L"读档成功",L"讀檔成功"},
    {L"存档成功",L"存檔成功"},
    {L"已自动存档",L"已自動存檔"},
    {L"读档失败",L"讀檔失敗"},
    {L"存档失败",L"存檔失敗"},
    {L"自动存档失败",L"自動存檔失敗"},
    {L"槽位 %u",L"欄位 %u"},
    {L"最新自动存档",L"最新自動存檔"},
    {L"没有可用的自动存档",L"沒有可用的自動存檔"},
    {L"空槽位",L"空欄位"},
    // Room atlas and chapter labels for save notices and the teleport directory.
    {L"B.O.W.保管仓库",L"B.O.W.保管倉庫"},
    {L"书房",L"書房"},
    {L"仓库",L"倉庫"},
    {L"会议室",L"會議室"},
    {L"会议室前走廊",L"會議室前走廊"},
    {L"作业室",L"作業室"},
    {L"候机室",L"候機室"},
    {L"克莱尔·南极基地",L"克蕾兒·南極基地"},
    {L"克莱尔·洛克福特",L"克蕾兒·洛克福特"},
    {L"克里斯·南极基地",L"克里斯·南極基地"},
    {L"公邸大厅",L"公邸大廳"},
    {L"公邸泊船处",L"公邸泊船處"},
    {L"准备室",L"準備室"},
    {L"办公室",L"辦公室"},
    {L"北侧地下水道",L"北側地下水道"},
    {L"北侧走廊",L"北側走廊"},
    {L"医务室",L"醫務室"},
    {L"医疗楼前通道",L"醫療樓前通道"},
    {L"升降平台停放处",L"升降平台停放處"},
    {L"南侧地下水道",L"南側地下水道"},
    {L"南极大厅",L"南極大廳"},
    {L"南极直升机坪",L"南極直升機坪"},
    {L"喷泉广场",L"噴泉廣場"},
    {L"囚犯楼前通道",L"囚犯樓前通道"},
    {L"囚犯楼寝室",L"囚犯樓寢室"},
    {L"囚犯楼集会室",L"囚犯樓集會室"},
    {L"图书室",L"圖書室"},
    {L"地下监禁室",L"地下監禁室"},
    {L"地下通风室",L"地下通風室"},
    {L"地下配电室",L"地下配電室"},
    {L"墙壁",L"牆壁"},
    {L"处刑室",L"處刑室"},
    {L"备品仓库",L"備品倉庫"},
    {L"备品仓库前通道",L"備品倉庫前通道"},
    {L"大厅前庭",L"大廳前庭"},
    {L"守卫塔前广场",L"守衛塔前廣場"},
    {L"实验体水下保管室",L"實驗體水下保管室"},
    {L"寝室前走廊",L"寢室前走廊"},
    {L"工作人员室",L"工作人員室"},
    {L"战斗游戏",L"戰鬥遊戲"},
    {L"战车下方通道",L"戰車下方通道"},
    {L"战车停放处",L"戰車停放處"},
    {L"房间",L"房間"},
    {L"所长室",L"所長室"},
    {L"所长室前通道",L"所長室前通道"},
    {L"拷问室",L"拷問室"},
    {L"拷问室前通道",L"拷問室前通道"},
    {L"指挥室",L"指揮室"},
    {L"断头台前广场",L"斷頭台前廣場"},
    {L"机场电梯",L"機場電梯"},
    {L"机库",L"機庫"},
    {L"武器及药品仓库",L"武器及藥品倉庫"},
    {L"潜艇内部",L"潛艇內部"},
    {L"潜艇泊船处",L"潛艇泊船處"},
    {L"灭菌室",L"滅菌室"},
    {L"牢狱",L"牢獄"},
    {L"生物实验室",L"生物實驗室"},
    {L"电力供应室",L"電力供應室"},
    {L"电梯",L"電梯"},
    {L"电梯通道",L"電梯通道"},
    {L"病毒保存库",L"病毒保存庫"},
    {L"监视室",L"監視室"},
    {L"石桥",L"石橋"},
    {L"私邸大厅",L"私邸大廳"},
    {L"私邸客厅",L"私邸客廳"},
    {L"秘书室",L"秘書室"},
    {L"竖井通道",L"豎井通道"},
    {L"肖像画室",L"肖像畫室"},
    {L"蚁冢室",L"蟻冢室"},
    {L"警卫室",L"警衛室"},
    {L"警卫室前走廊",L"警衛室前走廊"},
    {L"训练场",L"訓練場"},
    {L"试炼室",L"試煉室"},
    {L"货物分拣室",L"貨物分揀室"},
    {L"货舱",L"貨艙"},
    {L"赌场酒吧",L"賭場酒吧"},
    {L"车库",L"車庫"},
    {L"车库旁通道",L"車庫旁通道"},
    {L"运输机",L"運輸機"},
    {L"运输机停泊处",L"運輸機停泊處"},
    {L"连接通道",L"連接通道"},
    {L"遗传学研究室",L"遺傳學研究室"},
    {L"配电室前通道",L"配電室前通道"},
    {L"采掘室",L"採掘室"},
    {L"金属加工室",L"金屬加工室"},
    {L"钟乳洞",L"鐘乳洞"},
    {L"铁桥",L"鐵橋"},
    {L"阿尔弗雷德寝室",L"阿爾弗雷德寢室"},
    {L"阿莱克西亚室",L"亞蕾克西亞室"},
    {L"阿莱克西亚寝室",L"亞蕾克西亞寢室"},
    {L"阿莱克西亚研究室",L"亞蕾克西亞研究室"},
    {L"隐藏房间",L"隱藏房間"},
    {L"隐藏走廊",L"隱藏走廊"},
    {L"隐藏通道",L"隱藏通道"},
    {L"集会广场",L"集會廣場"},
    {L"集货室",L"集貨室"},
    {L"驾驶舱",L"駕駛艙"},
    {L"存档损坏",L"存檔損毀"},
    {L"存档不兼容",L"存檔不相容"},
    {L"文件不可用",L"檔案無法使用"},
    {L"槽位无效",L"欄位無效"},
    {L"正在处理存档请求",L"正在處理存檔請求"},
    {L"关闭控制台后执行",L"關閉主控台後執行"},
    {L"启用现代存档后，手动用 1–7 槽，自动用 8、9、0 槽。",L"啟用現代存檔後，手動用 1–7 欄，自動用 8、9、0 欄。"},
    {L"进房自动快照依次写入 8、9、0 槽。写满后，0 槽最新。（true/false）",L"進房自動快照依序寫入 8、9、0 欄。寫滿後，0 欄最新。（true/false）"},
    {L"禁止手动覆盖自动槽 8、9、0。（true/false）",L"禁止手動覆寫自動欄位 8、9、0。（true/false）"},
    {L"state save/load [0..9] | load latest | slot 0..9 | prev | next | list | info [0..9]。进房快照手动用 1–7 槽，自动用 8、9、0 槽。关闭控制台后执行存读请求。",L"state save/load [0..9] | load latest | slot 0..9 | prev | next | list | info [0..9]。進房快照手動用 1–7 欄，自動用 8、9、0 欄。關閉主控台後執行存讀請求。"},
    {L"自动存档槽已保护",L"自動存檔欄位已受保護"},
    {L"尚无可保存的房间入口",L"尚無可儲存的房間入口"},
    {L"当前房间暂不支持存档",L"目前房間暫不支援存檔"},
    {L"存档队列已满",L"存檔佇列已滿"},
    {L"无法分配存档请求",L"無法配置存檔請求"},
    {L"HOME / Esc：关闭 | help [命令或设置项] | list [前缀] | get 键 | set 键 值 | save 保存 | clear 清屏 | exit 关闭 | 上下：历史 | PgUp/PgDn：翻滚 | Tab：补全",L"HOME / Esc：關閉 | help [命令或設定項] | list [前綴] | get 鍵 | set 鍵 值 | save 儲存 | clear 清屏 | exit 關閉 | 上下：歷史 | PgUp/PgDn：翻滾 | Tab：補全"},
    {L"FXAA抗锯齿：true/false",L"FXAA抗鋸齒：true/false"},
    {L"INI已被外部修改，拒绝覆盖，外部修改已保留。",L"INI已被外部修改，拒絕覆寫，外部修改已保留。"},
    {L"MSAA采样：1/2/4/8",L"MSAA採樣：1/2/4/8"},
    {L"clear：清空控制台输出。",L"clear：清空主控台輸出。"},
    {L"exit：关闭控制台，释放按键后恢复游戏输入。",L"exit：關閉主控台，釋放按鍵後恢復遊戲輸入。"},
    {L"get 键：读取当前有效值，包含待重启的修改。",L"get 鍵：讀取當前有效值，包含待重啟的修改。"},
    {L"help [命令或键]：显示当前语言的命令或设置说明。",L"help [命令或鍵]：顯示當前語言的命令或設定說明。"},
    {L"list [前缀]：列出支持的键及数值，例如 list controller.",L"list [前綴]：列出支持的鍵及數值，例如 list controller."},
    {L"save：校验后原子保存到本次使用的INI；重启项下次启动生效，保护外部编辑。",L"save：校驗後原子儲存到本次使用的INI；重啟項下次啟動生效，保護外部編輯。"},
    {L"set 键 值：按完整INI校验；即时应用或暂存待重启设置，不自动写盘。",L"set 鍵 值：按完整INI校驗；即時應用或暫存待重啟設定，不自動寫盤。"},
    {L"丧尸/犬类概率致死：true/false（手枪必爆头优先）",L"喪屍/犬類概率致死：true/false（手槍必爆頭優先）"},
    {L"動画色調補正：true/false",L"動畫色調補正：true/false"},
    {L"各向异性过滤：1/2/4/8/16",L"各向異性過濾：1/2/4/8/16"},
    {L"呈现帧率上限：0（无限制）、30..240",L"呈現幀率上限：0（無限制）、30..240"},
    {L"命令格式无效，输入 help 查看帮助。",L"命令格式無效，輸入 help 查看幫助。"},
    {L"图形接口：d3d11/d3d12/vulkan",L"圖形接口：d3d11/d3d12/vulkan"},
    {L"场景渲染尺寸：宽x高或INI预设",L"場景渲染尺寸：寬x高或INI預設"},
    {L"场景纹理过滤：authored/nearest/linear",L"場景紋理過濾：authored/nearest/linear"},
    {L"场景调色：true/false",L"場景調色：true/false"},
    {L"已保存到当前INI，重启项下次启动生效。",L"已儲存到當前INI，重啟項下次啟動生效。"},
    {L"帧率",L"幀率"},
    {L"影片调色：true/false",L"影片調色：true/false"},
    {L"手枪测试：丧尸爆头/犬一枪/沙虫三枪：true/false",L"手槍測試：喪屍爆頭/犬一槍/沙蟲三槍：true/false"},
    {L"手柄",L"控制器"},
    {L"手柄序号：0..15",L"控制器序號：0..15"},
    {L"手柄游戏输入：true/false",L"控制器遊戲輸入：true/false"},
    {L"手柄驱动：auto/xinput/directinput",L"控制器驅動：auto/xinput/directinput"},
    {L"扳机阈值：1..99%",L"扳機閾值：1..99%"},
    {L"按钮/方向帽/轴映射；参见config.ini",L"按鈕/方向帽/軸映射；參見config.ini"},
    {L"描画API：d3d11/d3d12/vulkan",L"描畫API：d3d11/d3d12/vulkan"},
    {L"描画FPS表示：true/false",L"描畫FPS表示：true/false"},
    {L"描画上限：0（無制限）、30..240",L"描畫上限：0（無制限）、30..240"},
    {L"摇杆死区：0..50%",L"搖桿死區：0..50%"},
    {L"摇杆轴：x/y/z/rx/ry/rz/slider0/slider1；负号反向",L"搖桿軸：x/y/z/rx/ry/rz/slider0/slider1；負號反向"},
    {L"数值无效或INI设置冲突，未应用；使用 help 键 查看范围。时域AA要求MSAA1，FSR1要求时域关闭。",L"數值無效或INI設定衝突，未應用；使用 help 鍵 查看範圍。時域AA要求MSAA1，FSR1要求時域關閉。"},
    {L"无法保存INI（无当前文件或写入失败），修改仍保留在本会话。",L"無法儲存INI（無當前文件或寫入失敗），修改仍保留在本會話。"},
    {L"无边框全屏：true/false",L"無邊框全屏：true/false"},
    {L"时域抗锯齿：off/taa/dlss/dlaa/xess",L"時域抗鋸齒：off/taa/dlss/dlaa/xess"},
    {L"显示实际呈现帧率：true/false",L"顯示實際呈現幀率：true/false"},
    {L"未知帮助主题：",L"未知幫助主題："},
    {L"未知设置项：",L"未知設定項："},
    {L"爆头表现：true/false",L"爆頭表現：true/false"},
    {L"生化危机：代号维罗妮卡 完全版",L"生化危機：聖女密碼 完全版"},
    {L"画面数值参数；范围按INI校验",L"畫面數值參數；範圍按INI校驗"},
    {L"界面语言：auto、en、zh-CN、zh-TW、ja、fr、de、es、ru、ko、it、pt-BR、pl、tr、uk、es-419、pt-PT、cs、ar",L"介面語言：auto、en、zh-CN、zh-TW、ja、fr、de、es、ru、ko、it、pt-BR、pl、tr、uk、es-419、pt-PT、cs、ar"},
    {L"空间放大：off/fsr1",L"空間放大：off/fsr1"},
    {L"窗口尺寸：宽x高或INI预设",L"視窗尺寸：寬x高或INI預設"},
    {L"自动跳过开门：true/false",L"自動跳過開門：true/false"},
    {L"输入切换提示：true/false",L"輸入切換提示：true/false"},
    {L"输入提示行位：-1首行，0..31依次向下",L"輸入提示行位：-1首行，0..31依次向下"},
    {L"输入方式：",L"輸入方式："},
    {L"键盘",L"鍵盤"},
    {L"键盘游戏输入：true/false",L"鍵盤遊戲輸入：true/false"},
    {L"（保存并重启生效）",L"（儲存並重啟生效）"},
    {L"（即时生效）",L"（即時生效）"},
    {L"（已应用）",L"（已應用）"},
    {L"（待生效；请保存并重启）",L"（待生效；請儲存並重啟）"},
    {L"切换当前玩家的显示模型。original 恢复剧情角色外观。",L"切換目前玩家的顯示模型。original 恢復劇情角色外觀。"},
    {L" 可选外观：",L" 可選外觀："},
    {L"（等待切换）",L"（等待切換）"},
    {L"玩家外观正在等待切换，请在完成后保存。",L"玩家外觀正在等待切換，請在完成後儲存。"},
    {L"无法切换玩家外观：",L"無法切換玩家外觀："},
};
}
// END OFFLINE TRADITIONAL HOST TEXT

const wchar_t *recvx_host_localized(const wchar_t *en,const wchar_t *zh,const wchar_t *ja)
{
    if(recvx_ui_language_traditional()) {
        for(const auto &pair:traditional_host_text)if(!wcscmp(pair[0],zh))return pair[1];
        return zh;
    }
    return recvx_ui_language()==RecvxUiLanguage::Chinese?zh:
        recvx_ui_language()==RecvxUiLanguage::Japanese?ja:recvx_ui_extended_label(en);
}
const wchar_t *recvx_native_window_title()
{
    if(recvx_ui_language_traditional())return L"惡靈古堡: 聖女密碼 完全版";
    return recvx_host_localized(L"Resident Evil Code: Veronica X",
        L"生化危机：代号维罗妮卡 完全版",L"Biohazard Code: Veronica 完全版");
}

bool recvx_host_text_raster(const std::wstring &text,unsigned pixels,unsigned max_width,RecvxUiBitmap &out)
{
    if(text.empty() || text.size()>4096 || pixels<12 || pixels>160 || max_width<32 || max_width>16384)return false;
    // Keep software text resources on their creating thread. Recreating the
    // D2D factory/target for changing FPS or shadow labels repeatedly loads and
    // unloads WARP; Windows debugger module events suspend every game thread.
    // Member order releases all COM resources before balancing the apartment.
    struct RasterResources {
        struct Apartment {
            HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
        } apartment;
        ComPtr<IDWriteFactory3> write;
        ComPtr<IDWriteFontCollection1> fonts;
        ComPtr<ID2D1Factory> draw;
        ComPtr<IWICImagingFactory> imaging;
        ComPtr<IWICBitmap> bitmap;
        ComPtr<ID2D1RenderTarget> target;
        ComPtr<ID2D1SolidColorBrush> brush;
        unsigned width=0,height=0;
    };
    static thread_local RasterResources resources;
    if(FAILED(resources.apartment.result) && resources.apartment.result!=RPC_E_CHANGED_MODE)return false;
    auto &write=resources.write;auto &draw=resources.draw;auto &imaging=resources.imaging;
    ComPtr<IDWriteTextFormat> format;ComPtr<IDWriteTextLayout> layout;
    auto failed=[](HRESULT result) {if(FAILED(result))fprintf(stderr,"Host text raster HRESULT=0x%08lx\n",(unsigned long)result);return FAILED(result);};
    if((!write && failed(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory3),
            reinterpret_cast<IUnknown **>(write.GetAddressOf())))) ||
       (!draw && failed(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,draw.GetAddressOf()))) ||
       (!imaging && failed(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&imaging)))))return false;
    // GDI process-private families are not part of the DirectWrite system
    // collection. Build the overlay collection once per raster thread.
    if(!resources.fonts) {
        ComPtr<IDWriteFontSetBuilder> builder;
        if(failed(write->CreateFontSetBuilder(&builder)))return false;
        for(const auto &path:recvx_ui_sans_paths()) {
            ComPtr<IDWriteFontFaceReference> ref;
            if(failed(write->CreateFontFaceReference(path.c_str(),nullptr,0,DWRITE_FONT_SIMULATIONS_NONE,&ref)) ||
               failed(builder->AddFontFaceReference(ref.Get())))return false;
        }
        ComPtr<IDWriteFontSet> set;
        if(failed(builder->CreateFontSet(&set)) ||
           failed(write->CreateFontCollectionFromFontSet(set.Get(),&resources.fonts)))return false;
    }
    const auto face=recvx_ui_sans_face(recvx_ui_language());
    const auto locale=recvx_ui_language_extended(recvx_ui_language())?recvx_ui_language_name():
        recvx_ui_language_traditional()?L"zh-TW":recvx_host_localized(L"en-US",L"zh-CN",L"ja-JP");
    const unsigned pad=(std::max)(4u,pixels/3u),height=pixels+pad*2u+4u;
    if(failed(write->CreateTextFormat(face,resources.fonts.Get(),DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,float(pixels),locale,&format)) ||
       failed(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP)) ||
       failed(write->CreateTextLayout(text.c_str(),UINT32(text.size()),format.Get(),float(max_width>pad*2u?max_width-pad*2u:1u),
            float(height),&layout)))return false;
    // Start Arabic sentences on the right, but anchor the resulting ink at
    // the left of the cropped texture. Commands and numeric rows stay LTR.
    if(recvx_ui_language()==RecvxUiLanguage::Arabic) {
        const auto first=text.find_first_not_of(L" ");
        if(first!=std::wstring::npos && text[first]>=0x0600 && text[first]<=0x06ff &&
           (failed(layout->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT)) ||
            failed(layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING))))return false;
    }
    // Tail overflow is clipped. Console editing selects a horizontal viewport;
    // output is wrapped into individual rows by its owner before publication.
    DWRITE_TEXT_METRICS metrics={};
    if(failed(layout->GetMetrics(&metrics)))return false;
    const unsigned width=(std::min)(max_width,(std::max)(32u,unsigned(std::ceil(metrics.widthIncludingTrailingWhitespace))+pad*2u));
    if(!resources.target || width>resources.width || height>resources.height) {
        unsigned capacity=(std::max)(256u,resources.width);
        while(capacity<width)capacity*=2u; // Bounded by the validated 16384 pixel limit.
        const unsigned capacity_height=(std::max)(height,resources.height);
        ComPtr<IWICBitmap> bitmap;ComPtr<ID2D1RenderTarget> target;ComPtr<ID2D1SolidColorBrush> brush;
        if(failed(imaging->CreateBitmap(capacity,capacity_height,GUID_WICPixelFormat32bppPBGRA,WICBitmapCacheOnLoad,&bitmap)) ||
           failed(draw->CreateWicBitmapRenderTarget(bitmap.Get(),D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_SOFTWARE,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&target)) ||
           failed(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&brush)))return false;
        resources.brush=brush;resources.target=target;resources.bitmap=bitmap;
        resources.width=capacity;resources.height=capacity_height;
        fprintf(stderr,"Host text raster target: capacity=%ux%u owner=thread-retained software=true\n",capacity,capacity_height);
    }
    auto &bitmap=resources.bitmap;auto &target=resources.target;auto &brush=resources.brush;
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->BeginDraw();target->Clear(D2D1::ColorF(UINT32(0),0.0f));
    target->DrawTextLayout(D2D1::Point2F(float(pad),float(pad)),layout.Get(),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    const HRESULT drawn=target->EndDraw();
    if(drawn==D2DERR_RECREATE_TARGET) {
        resources.brush.Reset();resources.target.Reset();resources.bitmap.Reset();
        resources.width=resources.height=0;
    }
    if(failed(drawn))return false;
    ComPtr<IWICBitmapLock> lock;WICRect rect={0,0,INT(width),INT(height)};
    if(failed(bitmap->Lock(&rect,WICBitmapLockRead,&lock)))return false;
    UINT stride=0,size=0;BYTE *data=nullptr;
    if(failed(lock->GetStride(&stride)) || failed(lock->GetDataPointer(&size,&data)) ||
        stride<size_t(width)*4u || size_t(stride)*(height-1u)+size_t(width)*4u>size)return false;
    out.width=width;out.height=height;out.font=face;out.rgba.resize(size_t(width)*height*4u);
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
        const unsigned coverage=data[size_t(y)*stride+x*4u+3u];
        // White ink over a faint black box. Store straight alpha for D3D11.
        const unsigned alpha=coverage+(96u*(255u-coverage)+127u)/255u;
        const auto tint=uint8_t((coverage*255u+alpha/2u)/alpha);
        const auto at=(size_t(y)*width+x)*4u;
        out.rgba[at]=out.rgba[at+1]=out.rgba[at+2]=tint;out.rgba[at+3]=uint8_t(alpha);
    }
    return true;
}

void RecvxHostOverlay::put(const std::string &id,const std::wstring &text,int row,double seconds,bool bottom,bool immediate)
{
    if(id.empty() || text.empty() || row< -1 || row>31 || seconds<0)return;
    auto &line=rows_[id];const auto now=Clock::now();
    if(!line.visible)line.born=now;
    line.text=text;line.row=row;line.bottom=bottom;line.duration=seconds;line.updated=now;line.visible=true;
    if(immediate)line.opacity=1.0f;
}
void RecvxHostOverlay::hide(const std::string &id)
{
    const auto found=rows_.find(id);if(found!=rows_.end())found->second.visible=false;
}
void RecvxHostOverlay::clear_prefix(const std::string &prefix)
{
    for(auto &entry:rows_)if(entry.first.compare(0,prefix.size(),prefix)==0)entry.second.visible=false;
}
bool RecvxHostOverlay::draw(recvx::QuadRenderer &renderer,unsigned width,unsigned height)
{
    const unsigned pixels=unsigned((std::max)(16l,(std::min)(120l,std::lround(double(height)/54.0))));
    const unsigned margin=(std::max)(8u,pixels/2u),step=pixels+(pixels/3u)*2u+8u;
    const unsigned language=unsigned(recvx_ui_language());const auto now=Clock::now();
    bool occupied[recvx::QuadRenderer::host_overlay_texture_capacity]={};
    int bottom_top=int(height);
    for(const auto &entry:rows_) {
        const auto &r=entry.second;
        if(r.slot)occupied[r.slot-1]=true;
        if(r.bottom && (r.visible || r.opacity>0))bottom_top=(std::min)(bottom_top,
            int(height)-int(margin)-int(step)*(r.row+2));
    }
    bool top_rows[33]={},bottom_rows[33]={};
    for(auto it=rows_.begin();it!=rows_.end();) {
        auto &r=it->second;
        const double elapsed=std::chrono::duration<double>(now-r.updated).count();
        if(r.duration>0 && elapsed>=r.duration)r.visible=false;
        const double delta=std::chrono::duration<double>(now-r.born).count();
        // born is also the last draw clock once the first opacity step occurs.
        r.born=now;
        r.opacity=(std::max)(0.0f,(std::min)(1.0f,r.opacity+float((std::min)(delta,0.1)*(r.visible?7.0:-5.0))));
        if(!r.visible && r.opacity<=0) {
            if(r.slot) {renderer.release_texture(recvx::QuadRenderer::host_overlay_texture_slot+r.slot-1);occupied[r.slot-1]=false;}
            it=rows_.erase(it);continue;
        }
        if(!r.slot) {
            unsigned slot=0;while(slot<recvx::QuadRenderer::host_overlay_texture_capacity && occupied[slot])++slot;
            if(slot==recvx::QuadRenderer::host_overlay_texture_capacity)return false;
            r.slot=slot+1;occupied[slot]=true;
        }
        const unsigned max_width=width>margin*2u?width-margin*2u:32u;
        const auto slot=recvx::QuadRenderer::host_overlay_texture_slot+r.slot-1;
        if(r.cached_text!=r.text || r.width!=max_width || r.pixels!=pixels || r.language!=language || !renderer.texture_available(slot)) {
            RecvxUiBitmap bitmap;
            if(!recvx_host_text_raster(r.text,pixels,max_width,bitmap) ||
                !renderer.texture_slot(slot,bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size()))return false;
            r.cached_text=r.text;r.width=max_width;r.pixels=pixels;r.language=language;
            r.texture_width=bitmap.width;r.texture_height=bitmap.height;
        }
        int index=r.row+1;
        auto *used=r.bottom?bottom_rows:top_rows;
        while(index<33 && used[index])++index;
        if(index==33) {++it;continue;}
        used[index]=true;
        const int y=r.bottom?int(height)-int(margin)-int(r.texture_height)-index*int(step):int(margin)+index*int(step);
        if(y>=0 && unsigned(y)+r.texture_height<=height &&
            (r.bottom || y+int(r.texture_height)+int(margin)<=bottom_top)) {
            const recvx::Quad q={float(margin),float(y),float(margin+r.texture_width),float(y+int(r.texture_height)),
                0,0,1,1,{1,1,1,r.opacity}};
            if(!renderer.select_texture(slot) || !renderer.draw(q,true,false))return false;
        }
        ++it;
    }
    return true;
}
