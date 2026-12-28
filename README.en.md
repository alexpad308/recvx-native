# RECVX Native

[简体中文](docs/README.zh-CN.md) · [繁體中文](docs/README.zh-TW.md) · [English](docs/README.en.md) · [日本語](docs/README.ja.md) · [한국어](docs/README.ko.md) · [العربية](docs/README.ar.md) · [Čeština](docs/README.cs.md) · [Deutsch](docs/README.de.md) · [Español (España)](docs/README.es.md) · [Español (Latinoamérica)](docs/README.es-419.md) · [Français](docs/README.fr.md) · [Italiano](docs/README.it.md) · [Polski](docs/README.pl.md) · [Português (Brasil)](docs/README.pt-BR.md) · [Português (Portugal)](docs/README.pt-PT.md) · [Русский](docs/README.ru.md) · [Türkçe](docs/README.tr.md) · [Українська](docs/README.uk.md)

**Resident Evil CODE: Veronica X for Windows** · v1.0.19 · Windows x64 · Direct3D 11

Explore Rockfort Island with the original fixed cameras or switch to an over-the-shoulder view. RECVX Native runs directly on Windows without a console emulator.

[Download for Windows](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [Optional packs on Google Drive](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Build from source](#build-from-source)

> **You need a US PS2 disc image in ISO format (SLUS-20184).** Make a copy from your own disc where permitted. The installer and repository contain no disc images. Dreamcast and Wii discs are optional.

## [Release notes · v1.0.19](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19)

- **Countdowns and prompts.** Fixed errors that could interrupt the gas sequence or the white flash at the end of a self-destruct countdown. Corrected the English security monitor prompt at affected display scales.
- **Inventory and shortcuts.** Removed stray text on empty inventory pages. Assign separate shortcuts to copies of the same weapon, distinguished by ammunition and inventory order. Existing bindings still load.
- **Classic controls.** Move relative to the screen with the left stick or numpad `8 / 5 / 4 / 6`. Running is the default. Tap Run while moving to walk, or run straight up to a crate to push it. The D-pad, arrow keys and WASD retain tank controls.
- **Music gallery.** Play tracks from your imported game data in Settings. Save favorites, seek, loop the playlist, keep music playing in the background and follow synced lyrics for the lullaby.
- **Combat and ranks.** Aim, then hold Fire to keep attacking at the weapon’s normal rate. The bow gun’s three-bolt spread is tighter. On Hard, zombie encounters have been rebalanced, and a normally lethal standard hit leaves you at 1 HP if you had more than 1 HP. The top rank now reads S, with no change to scoring or rewards.
- **Fixes.** Fixed a potential crash during a Bandersnatch grab, trouble using stairs while poisoned and missing item prompts. Improved dog pathfinding in the tank courtyard, 4:3 HD menus, cutscene subtitles, sound timing and weapon grips in alternate outfits.

## Features

**[Full guide and default controls](docs/README.en.md)** · [Project website](https://recvx.com/?lang=en)

- **Picture and sound** — Set rendering and window size separately. Choose 4K, widescreen and HD movies, tune local lights and fog, or play in 4:3 with the original shadows. Soft silhouettes follow the characters.
- **Controls and languages** — F10 switches between fixed and shoulder cameras. Remap mouse, keyboard and controller inputs separately. Swap shoulders, equip quick-slot weapons and feel weapon-specific resistance on PS5 DualSense triggers. The game, launcher and installer can follow Windows in 18 languages.
- **Saves and pacing** — Keep the typewriter or enable ribbon-free room-entry snapshots. Skip doors and stairs manually or automatically. Cutscene skipping is a separate setting.
- **Combat** — Hard adjusts enemy health and damage. Random critical hits, handgun boosts and the visual effects for headshots and severed limbs have separate controls. Battle Game offers three views. The Mercenaries cannot be entered in v1.0.19.
- **Speedrunning and practice** — The built-in LiveSplit timer splits automatically. Practice with invincibility, HP protection or infinite ammo. Inventory edits and room travel mark the run as practice, disabling records and rewards.
- **Characters and extras** — Change player and NPC appearances independently. Import nine Wii looks or restore Steve’s hair, Wesker’s photos and the original Dreamcast confrontation with Alexia.

## Install and play

Recommended: Windows 10 or 11 x64, a GPU supporting Direct3D 11 feature level 11_0, and the [Visual C++ v14 x64 runtime](https://aka.ms/vc14/vc_redist.x64.exe). Allow 20 GB of free space plus temporary space for conversion.

1. Download `recvx-native-public-119-setup.exe`, `SHA256SUMS.txt` and `Verify-SHA256.cmd` into one folder. Run the verification script and check for `SHA-256 OK`.
2. Run the installer. Select a language and a dedicated writable folder. Select your US PS2 ISO on the disc page.
3. Select any optional ZIPs on the two enhancement pages. Keep their original names and leave them compressed. The localized desktop shortcut is selected by default.
4. Confirm the destination and install. Open the shortcut or run `NativeLauncher.exe`. Choose the game language, window size and rendering resolution, then start the game.

To update an installation, close the game and launcher, back up `saves/`, `config.ini` and `launcher.lang`, then select the existing public installation folder. Keep the imported disc data. Use `recvx-text-v1.0.18.zip` for text and v1.0.0 for the other five packs.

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
