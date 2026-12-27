# RECVX Native

[简体中文](README.md) · [English](README.en.md) · [日本語](README.ja.md)

**Resident Evil CODE: Veronica X for Windows** · v1.0.9 · Windows x64 · Direct3D 11

Explore Rockfort Island with the original fixed cameras or switch to an over-the-shoulder view. RECVX Native runs directly on Windows without a console emulator.

[Download for Windows](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.9) · [Optional packs on Google Drive](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Build from source](#build-from-source)

> **You need a US PS2 disc image in ISO format (SLUS-20184).** Make a copy from your own disc where permitted. The installer and repository contain no disc images. Dreamcast and Wii discs are optional.

## Features

- **Camera and controls** — Press `F10` to switch views. In shoulder view, move with `WASD`, look with the mouse, hold the right mouse button to aim and left-click to fire. Keyboard, mouse and controller bindings are customizable.
- **Display** — Choose a window or borderless fullscreen and set the rendering resolution separately. Play in 4:3 or use the UI and texture packs together for 16:9 widescreen.
- **Languages** — The installer and launcher support 18 languages and default to the Windows display language. Select the game language separately. The text pack supplies translations and subtitles.
- **Optional content** — Import original Dreamcast character details and an alternate confrontation, or choose from nine character appearances based on the Wii release.

## Install and play

Recommended: Windows 10 or 11 x64, a GPU supporting Direct3D 11 feature level 11_0, and the [Visual C++ v14 x64 runtime](https://aka.ms/vc14/vc_redist.x64.exe). Allow 20 GB of free space plus temporary space for conversion.

1. Download `recvx-native-public-109-setup.exe`, `SHA256SUMS.txt` and `Verify-SHA256.cmd` into one folder. Run the verification script and check for `SHA-256 OK`.
2. Run the installer. Select a language and a dedicated writable folder. Select your US PS2 ISO on the disc page.
3. Select any optional ZIPs on the two enhancement pages. Keep their original names and leave them compressed. The localized desktop shortcut is selected by default.
4. Confirm the destination and install. Open the shortcut or run `NativeLauncher.exe`. Choose the game language, window size and rendering resolution, then start the game.

To update an installation, close the game and launcher, back up `saves/`, `config.ini` and `launcher.lang`, then select the existing public installation folder. Keep the imported disc data. Use `recvx-text-v1.0.9.zip` for text and v1.0.0 for the other five packs.

## Optional packs and discs

[Download the ZIPs](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing). The launcher lets you install, disable, restore and verify individual packs. The Windows release includes button icons. You can play without any optional packs.

| Page | Pack | Contents |
| --- | --- | --- |
| 1 | `movies` | HD movies. The original movies play without this pack |
| 1 | `ui` | High-resolution menus, inventory art and interface |
| 1 | `textures` | Widescreen backgrounds. Requires `ui` for widescreen |
| 1 | `text` | Translations and subtitles |
| 2 | `audio` | Japanese title voice |
| 2 | `dc-hd` | HD Dreamcast photos. Import Disc 1 first |

For the original US Dreamcast release, place each CUE file beside its three BIN tracks. Disc 1 provides Steve’s original hairstyle and images of Steve and Wesker. Disc 2 provides the original Wesker and Alexia confrontation. The US Wii release of *Resident Evil: The Darkside Chronicles* (SBDE08 Rev 0, RVZ) supplies nine appearances. You can import these discs later in the launcher. Save appearance preferences in game to keep them across sessions.

## Build from source

This repository contains the public game client. The installer, launcher and disc importer are maintained separately. Use Python 3.11+, Visual Studio 2026 with MSVC x64, the Windows SDK and CMake 4.2+. Run these commands at the source root and replace the example ISO path. The restore script checks [pinned revisions](submodules.json) and [input hashes](deps/manifests/source-inputs.json).

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

See [SDKs](deps/manifests/runtime-packages.json) and [default settings](native/config/default.ini). Builds without the separately licensed button atlas display key names.

## Credits and licensing

Thanks to [recvx-decomp](https://github.com/AshfordFamily/recvx-decomp), [recvx-enhanced-port](https://github.com/aikatore/recvx-enhanced-port) and their contributors. This unofficial fan project is independent of CAPCOM and has no official endorsement. Game content, characters and trademarks belong to their respective owners. Use only materials you have the right to use.

Original client code, build scripts and project documentation are available under [GPL-3.0-or-later](LICENSE). See [notices and sources](NOTICE.md), [third-party licenses](deps/licenses/) and [font notices](native/resources/fonts/). Game data and separately licensed assets are excluded.

**A request to Claude users** — Please keep Claude from accessing or using any project material, including code, prompts, text and releases. [Read the request](CLAUDE.md). It is voluntary and adds no license conditions.
