# RECVX Native

[简体中文](docs/README.zh-CN.md) · [繁體中文](docs/README.zh-TW.md) · [English](docs/README.en.md) · [日本語](docs/README.ja.md) · [한국어](docs/README.ko.md) · [العربية](docs/README.ar.md) · [Čeština](docs/README.cs.md) · [Deutsch](docs/README.de.md) · [Español (España)](docs/README.es.md) · [Español (Latinoamérica)](docs/README.es-419.md) · [Français](docs/README.fr.md) · [Italiano](docs/README.it.md) · [Polski](docs/README.pl.md) · [Português (Brasil)](docs/README.pt-BR.md) · [Português (Portugal)](docs/README.pt-PT.md) · [Русский](docs/README.ru.md) · [Türkçe](docs/README.tr.md) · [Українська](docs/README.uk.md)

**《生化危机 代号：维罗妮卡 完全版》Windows 原生移植**  ·  v1.0.19  ·  Windows x64  ·  Direct3D 11

RECVX Native 让你在 Windows 上直接运行《代号：维罗妮卡 完全版》，无需模拟器。你可以保留经典的固定镜头和 4:3 画面，也可以切换到 16:9 宽屏，用鼠标和键盘从越肩视角探索洛克福特岛。

[下载公开版安装器](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [下载可选增强包（Google Drive）](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [从源码构建](#从源码构建)

> **首次安装只需要美版 PS2 游戏镜像（SLUS-20184，ISO）。** 请从自己合法持有的游戏光盘制作镜像。安装器和源码仓库均不提供游戏镜像。DC、Wii 镜像和增强包均为可选内容。

## [版本说明 · v1.0.19](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19)

- **倒计时与演出**　修复实验室毒气倒计时归零、自爆倒计时结束后白屏阶段可能报错退出的问题。修正部分缩放比例下英文监视器调查选项的文字显示。
- **道具与快捷装备**　清除空白道具页上的多余文字。同款武器可分别登记到快捷栏，按弹种及背包顺序区分。原有快捷设置仍可读取。
- **经典操作**　用左摇杆或数字小键盘 `8 / 5 / 4 / 6` 按画面方向移动。默认跑步，移动时轻按跑步键切换走跑，也能直接跑向箱柜并推移。十字键、方向键和 WASD 保留原来的坦克式操作。
- **音乐鉴赏**　在设置中播放已导入的游戏音乐，支持收藏、拖动进度、列表循环、后台播放和摇篮曲同步歌词。
- **战斗与评价**　瞄准后按住射击即可按武器原有节奏连续攻击。弩枪三箭散角收窄，切换指令与改装手枪共用“连发／单发”。困难剧情调整了丧尸配置，HP 高于 1 时，普通致命攻击会留下 1 HP。通关最高评价显示为 S，评分与奖励条件不变。
- **问题修复**　修复长手怪抓取时可能报错退出、中毒时上下楼梯异常和部分道具提示缺失。改善坦克院子里丧尸犬的寻路，修正部分 4:3 高清界面、过场字幕、音效时机和换装后的持枪姿势。

## 游戏特色

**[完整功能指南与默认键位表](docs/README.zh-CN.md)** · [项目主页](https://recvx.com/)

- **画面与声音**　窗口和内部渲染分辨率分别设置，支持 4K、16:9 和高清 CG。雾气按机位微调，局部光源配合柔和的角色轮廓阴影。也可保留 4:3、原版雾气和阴影。
- **操作与语言**　F10 切换固定镜头和越肩视角。键鼠与手柄单独改键，支持换肩、快捷武器和 PS5 DualSense 自适应扳机。安装器、启动器和游戏均支持 18 种语言，可跟随 Windows。
- **存档与流程**　保留打字机存档，另可开启不消耗色带的进房快照。开门、楼梯可手动或自动跳过，剧情跳过单独设置。
- **战斗与挑战**　困难模式调整敌人体力与伤害。随机爆头、手枪强化、爆头与断肢表现可分别控制。战斗模式支持三种视角。v1.0.19 的佣兵模式入口只播放提示音，无法进入。
- **速攻与练习**　内置 LiveSplit 计时与自动分段。可选无敌、生命保护、无限弹药。编辑道具栏或穿越房间后按练习处理，不计成绩及奖励。
- **角色与特典**　分别替换玩家和剧情角色外观。Wii 版提供九套外观，DC 美版初版可还原史蒂夫的发型、威斯克的照片及他与阿莱克西亚的对决演出。

## 安装与启动

建议使用 Windows 10 或 11 x64、支持 Direct3D 11 功能级别 11_0 的显卡，以及 [Microsoft Visual C++ v14 x64 运行库](https://aka.ms/vc14/vc_redist.x64.exe)。请预留 20 GB 可用空间和资源转换所需的临时空间。

从发行页下载 `recvx-native-public-119-setup.exe`、`SHA256SUMS.txt` 和 `Verify-SHA256.cmd`，放在同一目录。双击校验脚本，确认显示 `SHA-256 OK`。

1. 运行公开版安装器，选择语言和一个可写的独立安装目录。
2. 在「游戏原盘」页选择美版 PS2 ISO。其他镜像可留空。
3. 在两页「增强资源」中选择需要的 ZIP 包。**保留原文件名，无需解压。**
4. 「创建桌面快捷方式」默认勾选，快捷方式名称跟随安装语言。确认目标目录后开始安装。
5. 双击桌面快捷方式或安装目录中的 `NativeLauncher.exe`，在「基本设置」里选择游戏语言、窗口尺寸和内部渲染分辨率，点击「启动游戏」。

已有安装可直接选择原公开版目录升级。升级前请退出游戏和启动器，备份 `saves/`、`config.ini` 和 `launcher.lang`。安装器保留已有配置与存档。已导入的原盘数据可以沿用。文字包请选 `recvx-text-v1.0.18.zip`，其他五包为 v1.0.0。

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
