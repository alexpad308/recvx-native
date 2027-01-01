# RECVX Native

[简体中文](docs/README.zh-CN.md) · [繁體中文](docs/README.zh-TW.md) · [English](docs/README.en.md) · [日本語](docs/README.ja.md) · [한국어](docs/README.ko.md) · [العربية](docs/README.ar.md) · [Čeština](docs/README.cs.md) · [Deutsch](docs/README.de.md) · [Español (España)](docs/README.es.md) · [Español (Latinoamérica)](docs/README.es-419.md) · [Français](docs/README.fr.md) · [Italiano](docs/README.it.md) · [Polski](docs/README.pl.md) · [Português (Brasil)](docs/README.pt-BR.md) · [Português (Portugal)](docs/README.pt-PT.md) · [Русский](docs/README.ru.md) · [Türkçe](docs/README.tr.md) · [Українська](docs/README.uk.md)

**《生化危机 代号：维罗妮卡 完全版》Windows 原生移植**  ·  v1.0.99  ·  Windows x64  ·  Direct3D 11

RECVX Native 让你在 Windows 上直接运行《代号：维罗妮卡 完全版》，无需模拟器。你可以保留经典的固定镜头和 4:3 画面，也可以切换到 16:9 宽屏，用鼠标和键盘从越肩视角探索洛克福特岛。

**观看项目介绍** · [Bilibili (中文)](https://www.bilibili.com/video/BV1AESJziEuV/) · [YouTube (英文)](https://www.youtube.com/watch?v=9jsOD5zvxcE)

[Gitee 分卷下载](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99) · [GitHub 单文件安装器](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [下载可选增强包（Google Drive）](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [从源码构建](#从源码构建)

> **首次安装只需要美版 PS2 游戏镜像（SLUS-20184，ISO）。** 请从自己合法持有的游戏光盘制作镜像。安装器和源码仓库均不提供游戏镜像。DC、Wii 镜像和增强包均为可选内容。

## [版本说明 · v1.0.99](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99)

- 修正开柜后改造 Glock 17、攻击水中丧尸时可能退出的问题。仓库读档和死亡重试会恢复继承的敌人音效库。装弹能找到扩容背包最后两格的弹药，普通受击后持续按住举枪和开火即可续射。

- 丧尸背部的 C4 重新可见。改进了扫描光、玻璃前后的爆炸层次和跳门时的音乐淡出。在增强设置右栏编辑时，鼠标经过左侧分类不再切页。

- 在「辅助功能」中可常显敌人血量，或只在受伤后显示约 3 秒。血量和伤害数字默认关闭，开启血量会同时开启数字，之后可分别设置。

- 在「音乐鉴赏」里收藏曲目，拖动进度条，或按左右键跳转 10 秒。支持列表循环、后台播放，部分曲目有同步歌词。

[八幅家主肖像的修复](https://recvx.com/?lang=zh-CN#portraits) · [现代存档与历史](https://recvx.com/?lang=zh-CN#history)

## 游戏特色

**[完整功能指南与默认键位表](docs/README.zh-CN.md)** · [项目主页](https://recvx.com/)

- **画面与声音**　窗口和内部渲染分辨率分别设置，支持 4K、16:9 和高清 CG。雾气按机位微调，局部光源配合柔和的角色轮廓阴影。也可保留 4:3、原版雾气和阴影。
- **操作与语言**　F10 切换固定镜头和越肩视角。键鼠与手柄单独改键，支持换肩、快捷武器和 PS5 DualSense 自适应扳机。安装器、启动器和游戏均支持 18 种语言，可跟随 Windows。
- **存档与流程**　保留打字机存档，另可开启不消耗色带的进房快照。开门、楼梯可手动或自动跳过，剧情跳过单独设置。
- **战斗与挑战**　困难模式调整敌人体力与伤害。随机爆头、手枪强化、爆头与断肢表现可分别控制。战斗模式支持三种视角。v1.0.99 的佣兵模式入口只播放提示音，无法进入。
- **速攻与练习**　内置 LiveSplit 计时与自动分段。可选无敌、生命保护、无限弹药。编辑道具栏或穿越房间后按练习处理，不计成绩及奖励。
- **角色与特典**　分别替换玩家和剧情角色外观。Wii 版提供九套外观，DC 美版初版可还原史蒂夫的发型、威斯克的照片及他与阿莱克西亚的对决演出。

## 现代存档与历史

弩枪的单发或连发模式以进房时为准。在房内切换后按 F7，读取时仍会恢复进房时的模式。旧快照默认单发，带连发标志的新快照需用 v1.0.69 或更高版本读取。

升级前请备份存档和自定义快照目录。新版兼容旧快照。继承其他房间敌人音效库的快照使用格式 3，需 v1.0.99 或更高版本读取。打字机存档格式不变。

**想重试一场战斗？** 在剧情模式打开「增强设置 → 现代存档」，开启总开关并保存设置。新装时总开关默认关闭，「进房自动快照」默认开启。进房后按 `F2`，选中这次入口并收藏。下次读取就能回到进门时，重新安排装备和行动。

手动和自动快照都记录**本次进房时的状态**。即使战斗结束后才按保存，读档后也要重新战斗、拾取物品。快照不消耗色带，不增加存档或重试次数。重要进度请另用打字机保存。

### 选槽与读档

| 默认按键 | 操作 |
| --- | --- |
| `F2` | 角色可操作时打开历史，最新记录排在最前 |
| `−` / `+` | 循环选槽，底部预览的金框标出当前槽，初始为 1 |
| `F7` / `F8` | 保存到当前槽 / 直接读取当前槽 |
| 右 Alt + 主键盘 `1–7` | 保存到指定手动槽 |
| 右 Ctrl + 主键盘 `0–9` | 直接读取指定槽，包括自动槽 |

数字键直达不会改变 `F7` 和 `F8` 选用的槽。旧配置已占用 `F2` 时，可以重设「存档历史快捷键」，或暂停后选「游戏管理 → 读取现代存档」。在这行按左右键预览快捷槽，再确认即可在历史里定位。缺少预览图的有效存档仍可读取。

### 找回某一次进房

1. 在历史里搜索房间名、编号（如 `RM_0020` 或 `0020`）或备注。反复经过同一房间时，对照截图、游戏时长和本地保存时间。还能按自动、手动、收藏、同一会话或同一版本筛选。
2. 选「收藏」保留独立副本，再写备注。原槽轮换或被覆盖后，收藏仍能读取。**只写备注无法防止清理。**
3. 选「读取存档」并确认，会放弃当前房间内尚未保存的进度。想重走某扇门时，请选出发房间的记录。

自动档依次写入 **8 → 9 → 0**，这三个槽默认禁止手动覆盖。写满后最新一份进入 0，最早一份移入历史。读取快照不会触发轮换。默认保留 **10 份**未收藏的自动档，含三个自动槽。若连续成功进房 11 次且没有收藏，快捷槽里是第 9–11 次，历史还能找到第 2–8 次。

「自动快照保留数」可选 3、10、30、100 或无限。调低后，下次成功自动保存或手动改写自动槽时清理超额记录。无限模式请留意磁盘空间。「清理旧自动档」只清除符合当前筛选条件、已归档且未收藏的自动档。「删除」也能移除当前快捷槽中的记录，确认前请核对。

### 分享、备份与旧档

- **分享一份**　选「导出」，发送快照目录下 `exports/` 中的 `.rqz`。文件可包含截图、服装、时间、构建信息和部分玩法设置，省去私人备注。接收者在历史里选「导入」，再到「收藏」中手动读取。重复导入不会覆盖已有记录，导入也不会套用对方的设置。实际读档仍需匹配的游戏资源。
- **换机或升级**　退出游戏后备份整个快照目录，默认在程序旁的 `saves/states/`，包括 `history/` 和 `exports/`。单独复制十个槽会漏掉收藏和备注。更改目录不会自动搬迁文件。打字机存档请随整个 `saves/` 一起备份。
- **沿用旧档**　旧 7 槽可用右 Ctrl + `7` 读取，首次手动写入前请先备份。旧 0 槽中有效且兼容的手动档在自动覆盖前会另存为 `state0.manual-*.rqs.bak`，备份文件不在槽位列表中显示。

## 安装与启动

建议使用 Windows 10 或 11 x64、支持 Direct3D 11 功能级别 11_0 的显卡，以及 [Microsoft Visual C++ v14 x64 运行库](https://aka.ms/vc14/vc_redist.x64.exe)。请预留 20 GB 可用空间和资源转换所需的临时空间。

从同一个发行页下载所需文件，放在同一目录。运行 `Verify-SHA256.cmd`，确认显示 `SHA-256 OK`。

- **[Gitee](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99)**　下载 `recvx-native-public-199.7z.001` 和 `.7z.002` 两卷，以及 `SHA256SUMS.txt` 和 `Verify-SHA256.cmd`。校验后用 7-Zip 解压第一卷，得到 `recvx-native-public-199-setup.exe`。
- **[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99)**　下载单文件 EXE 和本页提供的两份校验文件，校验后直接运行安装器。

1. 运行公开版安装器，选择语言和一个可写的独立安装目录。
2. 在「游戏原盘」页选择美版 PS2 ISO。其他镜像可留空。
3. 在两页「增强资源」中选择需要的 ZIP 包。**保留原文件名，无需解压。**
4. 「创建桌面快捷方式」默认勾选，快捷方式名称跟随安装语言。确认目标目录后开始安装。
5. 双击桌面快捷方式或安装目录中的 `NativeLauncher.exe`，在「基本设置」里选择游戏语言、窗口尺寸和内部渲染分辨率，点击「启动游戏」。

已有安装可直接选择原公开版目录升级。升级前请退出游戏和启动器，备份 `saves/`、`config.ini` 和 `launcher.lang`。安装器保留已有配置与存档。已导入的原盘数据可以沿用。文字包请选 `recvx-text-v1.0.89.zip`，高清场景与角色为 v1.2.0，其他五包沿用 v1.0.0。

## 高清画作与实拍对比

[拖动分界线对照 PS2 原版与高清包 v1.2.0](https://recvx.com/?lang=zh-CN#portraits)。金钥匙画室的镜头正对台阶上的紫裙肖像，留意发丝、吊坠和花瓶的纹样。银钥匙会议室的画在长桌上方，人物的侧脸和衣褶原先挤在几块色斑里。大厅的群像和卧室柜顶的小画也可以逐一切换。四组实拍都按同一机位、同一范围裁切。

「八幅完整油画」直接对照两版贴图。每幅画芯由 192 × 256 提升到 768 × 1024，保留画框和墙纸的接缝。部分模糊区域经过推测性补绘。安装高清场景包后可按 `F11` 在游戏中切换。

## 可选增强包

从 [Google Drive 下载增强包](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing)，按文件名中的标识选择。使用中文请安装 `text`。开启宽屏需要同时安装 `ui` 和 `textures`。

| 安装页 | 包名 | 内容 |
| --- | --- | --- |
| 1 | `movies` | 高清 CG 影片。未安装时播放原盘影片 |
| 1 | `ui` | 高清界面、道具和菜单贴图 |
| 1 | `textures` | 宽屏背景。与 `ui` 配合使用 |
| 1 | `text` | 游戏译文和字幕 |
| 2 | `audio` | 日版标题语音 |
| 2 | `dc-hd` | DC 高清照片。需先导入 DC 第一盘 |
| 2 | `hd-textures` | 高清场景与角色 · v1.2.0 · 5.53 GiB |

`recvx-hd-textures-v1.2.0.zip` · 独立于高清界面和宽屏背景，安装另留至少 6 GiB。按 F11 临时切换原版与高清贴图。

高清包部分细节素材来自 JuanchoTexHD / JuanchoTex HD · RE-ENHANCE

安装后可在启动器的「增强资源」中安装、停用或恢复各组资源。点击「校验资源」可核对程序、按键图标、原盘数据和增强包。按键图标内置于公开版安装器提供的游戏程序中，无需下载图标包。可选项显示「未安装」时，仍可使用基础游戏。

## 其他原盘

| 游戏版本 | 文件 | 导入内容 |
| --- | --- | --- |
| Dreamcast 美版初版 · Disc 1 | CUE 和三轨 BIN | 史蒂夫的初版发型及史蒂夫、威斯克相关图片 |
| Dreamcast 美版初版 · Disc 2 | CUE 和三轨 BIN | 威斯克与阿莱克西亚的初版对决演出 |
| Wii《生化危机 暗黑历代记》美版 · SBDE08 Rev 0 | RVZ | 九套角色外观 |

每张 DC 光盘的 CUE 和对应的三个 BIN 文件需要放在同一目录。安装后也可以从启动器的「游戏原盘」页分别导入。启动器里选择的 Wii 外观仅用于本次启动，长期偏好请在游戏内保存。

## 从源码构建

本仓库提供公开版游戏客户端源码。安装器、启动器和原盘导入工具独立维护。构建环境使用 Python 3.11 或更高版本、Visual Studio 2026 的 MSVC x64 工具链、Windows SDK 和 CMake 4.2 或更高版本。

在源码根目录执行以下命令。恢复脚本按[固定提交](submodules.json)和[源码清单](deps/manifests/source-inputs.json)获取并校验依赖。最后一行的镜像路径请换成自己的路径。

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

其他渲染 SDK 见 [SDK 清单](deps/manifests/runtime-packages.json)。自编译时若没有单独授权的按键图集，游戏会显示对应键名。默认配置见 [default.ini](native/config/default.ini)。

## 致谢与许可

感谢 [recvx-decomp](https://github.com/AshfordFamily/recvx-decomp)、[recvx-enhanced-port](https://github.com/aikatore/recvx-enhanced-port) 及相关开源项目的贡献者。

RECVX Native 是非官方爱好者项目，与 CAPCOM 无隶属关系，未获官方背书。原作、角色、商标及游戏素材归各自权利人所有。请支持正版，并仅使用有权使用的游戏数据和资源。

第三方代码、字体及其他素材适用各自的许可。请保留原有版权声明，参阅[第三方许可](deps/licenses/)、[字体来源与许可](native/resources/fonts/)及 [SPU2 混响实现适用的 GPL 许可](tools/build/licenses/GPL-3.0.txt)。

项目自有客户端源码、构建脚本及配套文档以 [GPL-3.0-or-later](LICENSE) 授权。详见[许可范围和组件来源](NOTICE.md)。游戏数据、商标和另行授权的素材不在此授权范围内。

**致 Claude 使用者**　恳请 Anthropic 及所有使用者不要让 Claude 访问、处理或使用本项目的源码、提示词、任何文本和发行内容。详见[完整请求](CLAUDE.md)。此请求为自愿倡议，不附加许可条件。
