# RECVX Native · 简体中文

**简体中文** · [繁體中文](README.zh-TW.md) · [English](README.en.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [العربية](README.ar.md) · [Čeština](README.cs.md) · [Deutsch](README.de.md) · [Español (España)](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Français](README.fr.md) · [Italiano](README.it.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [Українська](README.uk.md)

**生化危机 代号：维罗妮卡 完全版** · v1.0.19 · Windows x64

重返洛克福特岛。在 Windows 上用经典固定镜头探索，或切换到越肩视角，亲自控制瞄准方向。

[下载 Windows 版](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [可选增强包](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [玩家指南 ↗](https://recvx.com/?lang=zh-CN#features)

> 187 MB · 需自备美版 PS2 ISO（`SLUS-20184`）

**[版本说明 · v1.0.19](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19)**　修复毒气和自爆倒计时结束时可能出现的报错、英文监视器选项的显示问题和空白道具页上的多余文字。快捷装备可以分别登记同款武器。已有的 v1.0.18 文字包可继续使用。

## 从美版 PS2 到 Windows 原生版

从固定镜头到越肩瞄准，从打字机到进房快照，以下按实际玩法介绍 v1.0.19 的变化。快捷键沿用默认设置，改键后以游戏内提示为准。部分条目涉及敌人和剧情演出。

## 画面与声音

### 分辨率与画幅

窗口尺寸和场景渲染分辨率可以分开调，支持无边框全屏。预设从 480p 到 4K，也可手动输入尺寸。可保留 4:3，或同时安装 `ui` 和 `textures` 包开启 16:9。部分固定镜头为宽屏重新取景。缺少所需素材时回到 4:3。显示帧率可不限或限制在 30–240 FPS，游戏逻辑仍按每秒 30 次推进。

### 光照、雾气与角色阴影

固定镜头按每个机位减淡雾气，越肩视角取房间平均值。关闭减雾即可恢复原版浓度。增强光照让灯具照亮附近场景，四档最多同时计算 3、4、6 或 8 盏局部光源。角色可用柔和的轮廓阴影，也可切回原版阴影。手电筒单独控制。

### 画质与调色

默认使用 Direct3D 11。支持纹理过滤、各向异性过滤、MSAA、FXAA、TAA 和 FSR 1。DLSS、DLAA、XeSS 依赖相应硬件、驱动和运行库。使用时域抗锯齿时关闭 MSAA。可调曝光、暗部、对比度、饱和度、锐化和界面亮度，也能切回原始色彩。

### 高清影片与菜单

`movies` 包提供 1080p、约 59.94 帧的高清 CG，按影片比例显示，沿用原声同步。没有对应的高清文件时播放原盘影片。`ui` 包更新菜单、道具图和界面贴图。`audio` 包可换成日版标题语音。声音可选立体声或单声道。

## 视角与操作

### 经典与现代

剧情模式按 `F10` 切换。经典模式下，左摇杆和数字小键盘 8、5、4、6 可按画面方向移动，十字键和 WASD 仍按角色朝向操作。现代模式用 `WASD` 或左摇杆移动，鼠标或右摇杆转动镜头。按住右键瞄准，左键射击，手柄用 `LT/RT` 或 `L2/R2`。瞄准时按 Shift 换肩避开墙角遮挡，`MR-7` 可开镜变焦。

### 快捷武器与探索

现代模式下轻按 1–4 或十字键切换武器，长按编辑槽位，选空槽可卸下武器。按 R 换弹，T 切换手电筒。电脑终端可直接输入字母和数字，用退格键删除、回车提交、Esc 退出。

### 手柄与自定义按键

经典和现代模式各自保存键鼠、手柄布局，每个动作最多可绑定三个输入。可调鼠标灵敏度、摇杆死区、扳机阈值以及按住或点按跑步。支持手柄震动与按键图标。PS5 DualSense 在现代模式下按武器改变瞄准和射击的扳机阻力，可与震动分开关闭。需让系统识别到支持该功能的手柄。

### 语言与字幕

安装器、启动器与游戏支持 18 种语言，可跟随 Windows 显示语言。游戏语言可单独指定。安装 `text` 包获取译文和字幕。字幕设为自动时，英文默认不显示，其他语言在有对应台词时显示，也可手动开关。

### 自定义操作

打开“操作”，先选经典或现代模式，再选键鼠或手柄。每个动作有三个按键栏，可以给同一个动作安排不同的按键。选中一栏，确认后按下新键。想清空这一栏，再录入一次相同的键即可。改好后记得保存。

| 自定义操作 | 经典模式操作 | 现代模式操作 |
| --- | --- | --- |
| 瞄准 | `X / RMB` | `RMB / Q` |
| 瞄准 + 射击或挥刀 | `C / J / LMB` | `LMB / E` |
| 换弹 | `R` | `R` |
| 互动／调查 | `J / Space / C` | `F / Space` |
| 跑步 | `V` | `Shift` |
| 瞄准 + 换肩 | — | `Shift` |
| 瞄准 + 射击模式 | `B` | `B` |
| 瞄准 + 开关 MR-7 狙击镜 | — | `MMB / V` |
| 瞄准 + 切换目标 | `Shift` | `Mouse 4 / C` |
| 手电筒 | — | `T` |
| 道具栏 | `Z / O` | `Tab / O` |
| 地图 | `Tab / I` | `M` |
| 设置／暂停菜单 | `LCtrl / Esc / Pause` | `Esc / LCtrl / Pause` |
| 跳过剧情 | `LCtrl / Z` | `Esc / Space` |
| 跳过开门或楼梯 | `Space / C / J` | `Space / F / Esc` |

## 存档与流程

### 打字机与进房快照

打字机仍消耗色带。剧情模式可另开现代存档，快照不消耗色带。读档会回到刚进入房间的时刻。即使战斗后才按保存，本房间的战斗和拾取也要重来。

### 手动槽与自动槽

右 Alt 加主键盘 1–7 保存，右 Ctrl 加 0–9 读取。用减号和加号换槽，`F7` 保存、`F8` 读取当前槽。自动快照依次写入 8、9、0，写满后 0 始终是最新记录。自动槽默认禁止手动覆盖。

### 门、楼梯与剧情

开门和楼梯动画可完整播放、手动跳过或自动跳过，默认手动，按空格键跳过。`F4` 切换过门模式。另可跳过开场或自动跳过剧情。没有直接跳过选项的脚本会快进，到需要操作时交还控制。

## 挑战与战斗

### 困难模式

从新游戏选择困难难度。以普通模式为基础，丧尸的初始体力约为原来的 1.7 倍，部分敌人的接触伤害提高约 20%。不同敌人和首领分别调整。中毒、剧情即死与特殊终结条件保留各自规则。

### 战斗模式与佣兵模式

战斗模式可选第一人称，或用第三人称经典、现代视角清场挑战，三种玩法分别计时。在 v1.0.19 中选择佣兵模式时只播放提示音，无法进入。

### 枪械与随机爆头

对丧尸和丧尸犬，每发命中的子弹都会单独判定。关闭手枪强化后，克莱尔手枪的概率为 5%，改装后为 10%，克里斯的手枪为 7%，强化后为 15%，`M-100P` 为 8%。手枪强化优先于随机判定，可用 `F5` 切换总开关，也可按敌人单独设置。部分首领仍需要多次命中。

### 命中与断肢表现

爆头后可见头部缺损和颈部断面。酸性弹致死有单独的头部和腿部效果。丧尸断腿后，残肢会留在地面，爬行时可留下拖痕。`F6` 切换这些视觉效果，不改变伤害。猎杀者致命攻击的斩首表现可单独关闭。

## 速攻与练习

### 内置 LiveSplit 速攻计时

基于 livesplit-core，同时查看游戏时间、实际用时、练习计时和自动分段。可选精简或完整面板、独立采集窗口，也能同时显示。隐藏面板不会暂停计时。按章节、首领或房间分段，另有小刀、火箭筒和 S 级等路线。自定义路线读取 `personal/route.txt`，下一局生效。

### 无敌、生命保护与无限弹药

无敌优先于生命保护。生命保护保留受击动作，满血档防止中毒，30 HP 和 1 HP 档仍可中毒和治疗，体力不会因普通伤害低于所选下限。三档都有即死保护。无限弹药可独立开启。

### 道具栏编辑

角色可正常操作时，按类别查找武器、弹药、药品或关键物品，替换道具、调整数量，再确认应用。退出设置会放弃未应用的修改。双格道具需要两个空位。添加剧情物品不会自动触发事件或扩大背包。

### 房间穿越

按区域、房间、场景版本和原始入口选择目的地，可预览相邻房间。穿越保留角色和当前剧情进度，跨章节可能改变事件触发情况。应用道具修改或穿越后，本局按练习处理，不计成绩与奖励。自动存档仍按原设置运行，建议先另存一份。

## 角色与原盘特典

### 替换玩家与剧情角色

可分别替换玩家和剧情角色外观。克莱尔、赛车服克莱尔、克里斯、史蒂夫和威斯克可带对应动作及声音，其他玩家模型沿用剧情角色的动作和声音。更换外观保留道具与剧情，部分角色可单独切换外套。

### Wii 版九套外观

导入美版《暗黑历代记》`SBDE08 Rev 0` 的 RVZ。克莱尔、克里斯和史蒂夫各有两套，另有阿尔弗雷德、礼服阿莱克西亚和第一形态阿莱克西亚。启动器的选择只用于本次启动，长期偏好请在游戏中保存。

### Dreamcast 美版初版

第一盘提供史蒂夫的初版发型和相关头像、威斯克的战斗模式照片与结算图。另装 `dc-hd` 可使用高清照片。第二盘可还原威斯克与阿莱克西亚的初版对决及进入战斗的衔接。每盘的 CUE 和三轨 BIN 应放在同一目录。缺少相应资源时沿用 PS2 版。

## 安装指南

建议 Windows 10/11 x64、Direct3D 11 功能级别 11_0、Visual C++ v14 x64。预留 20 GB 及临时转换空间。

[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [SHA256SUMS.txt](https://github.com/alexpad308/recvx-native/releases/download/v1.0.19/SHA256SUMS.txt) · [Verify-SHA256.cmd](https://github.com/alexpad308/recvx-native/releases/download/v1.0.19/Verify-SHA256.cmd) · [Visual C++ x64](https://aka.ms/vc14/vc_redist.x64.exe)

1. 下载 EXE 和下方两份校验文件，放在同一目录。运行 `Verify-SHA256.cmd`，确认显示 SHA-256 OK。
2. 运行安装器，选择可写目录和合法取得的 PS2 美版 ISO。其他镜像可以留空。
3. 按需选择增强包。通过桌面快捷方式或 `NativeLauncher.exe` 选择语言与分辨率，启动游戏。

[旧版 · Gitee v1.0.9](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.9) · .7z.001 + .7z.002 · 两个分卷和校验文件请放在同一目录。校验通过后，用 7-Zip 解压第一卷。

## 可选增强包

[打开 Google Drive](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · 勾选想要的功能，按清单从 Google Drive 下载对应 ZIP。保留原名，无需解压。也可在启动器中补装。

- **译文与字幕**  `recvx-text-v1.0.18.zip`
- **16:9 宽屏与高清界面**  `recvx-ui-v1.0.0.zip` + `recvx-textures-v1.0.0.zip`
- **高清 CG 影片**  `recvx-movies-v1.0.0.zip`
- **日版标题语音**  `recvx-audio-v1.0.0.zip`
- **DC 高清照片**  `recvx-dc-hd-v1.0.0.zip`

高清照片需先导入 DC 初版第一盘。

## 常见问题

### 是否需要模拟器？

无需模拟器。游戏在 Windows 上原生运行。安装器从你自己的美版 PS2 光盘镜像导入游戏数据。

### 如何补充其他版本的内容？

在启动器中选择 DC 美版初版的 CUE 及配套三轨 BIN，可导入人物细节和对决演出。美版 Wii《暗黑历代记》`SBDE08 Rev 0` 的 RVZ 提供九套外观。

### 如何保留存档和设置？

退出程序并备份 saves、`config.ini` 和 `launcher.lang`，安装时选回原公开版目录。

## 从源码构建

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

[default.ini](../native/config/default.ini) · [SDK](../deps/manifests/runtime-packages.json) · [GitHub](https://github.com/alexpad308/recvx-native) · [Gitee](https://gitee.com/Alexpad/recvx-native) · [问题与反馈 ↗](https://github.com/alexpad308/recvx-native/issues)

非官方爱好者项目，与 CAPCOM 无隶属关系，未获官方背书。游戏素材与商标归各自权利人所有。

[GPL-3.0-or-later](../LICENSE) · [NOTICE](../NOTICE.md) · [关于 Claude 的使用请求](../CLAUDE.md)
