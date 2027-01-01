# RECVX Native

[简体中文](../docs/README.zh-CN.md) · [繁體中文](../docs/README.zh-TW.md) · [English](../docs/README.en.md) · [日本語](../docs/README.ja.md) · [한국어](../docs/README.ko.md) · [العربية](../docs/README.ar.md) · [Čeština](../docs/README.cs.md) · [Deutsch](../docs/README.de.md) · [Español (España)](../docs/README.es.md) · [Español (Latinoamérica)](../docs/README.es-419.md) · [Français](../docs/README.fr.md) · [Italiano](../docs/README.it.md) · [Polski](../docs/README.pl.md) · [Português (Brasil)](../docs/README.pt-BR.md) · [Português (Portugal)](../docs/README.pt-PT.md) · [Русский](../docs/README.ru.md) · [Türkçe](../docs/README.tr.md) · [Українська](../docs/README.uk.md)

**Resident Evil CODE: Veronica X for Windows** · v1.0.99 · Windows x64 · Direct3D 11

Explore Rockfort Island with the original fixed cameras or switch to an over-the-shoulder view. RECVX Native runs directly on Windows without a console emulator.

**Watch the introduction** · [YouTube (English)](https://www.youtube.com/watch?v=9jsOD5zvxcE) · [Bilibili (Chinese)](https://www.bilibili.com/video/BV1AESJziEuV/)

[Download for Windows](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [Optional packs on Google Drive](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Build from source](#build-from-source)

> **You need a US PS2 disc image in ISO format (SLUS-20184).** Make a copy from your own disc where permitted. The installer and repository contain no disc images. Dreamcast and Wii discs are optional.

## [Release notes · v1.0.99](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99)

- Fixed crashes when upgrading the Glock 17 after opening a locker or hitting zombies in water. Warehouse snapshots and retries now restore inherited enemy sounds. Reloading finds ammo in both extra slots. Hold aim and fire through a normal hit to resume shooting.

- C4 is visible on zombies’ backs again. This update improves scanner lighting, explosions behind glass and music fades when skipping doors. Moving the pointer over another category no longer changes pages while you edit settings.

- Under Accessibility, show enemy health all the time or for about three seconds after a hit. Both health and damage numbers are off by default. Enabling health turns on both, then you can adjust them separately.

- Save favorites in the music player, drag the seek bar or press left or right to jump 10 seconds. Loop the playlist or listen in the background, with synced lyrics on select tracks.

[Restoring the eight family portraits](https://recvx.com/?lang=en#portraits) · [Modern saves and history](https://recvx.com/?lang=en#history) · [Gitee · 7-Zip](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99)

## Features

**[Full guide and default controls](../docs/README.en.md)** · [Project website](https://recvx.com/?lang=en)

- **Picture and sound** — Set rendering and window size separately. Choose 4K, widescreen and HD movies, tune local lights and fog, or play in 4:3 with the original shadows. Soft silhouettes follow the characters.
- **Controls and languages** — F10 switches between fixed and shoulder cameras. Remap mouse, keyboard and controller inputs separately. Swap shoulders, equip quick-slot weapons and feel weapon-specific resistance on PS5 DualSense triggers. The game, launcher and installer can follow Windows in 18 languages.
- **Saves and pacing** — Keep the typewriter or enable ribbon-free room-entry snapshots. Skip doors and stairs manually or automatically. Cutscene skipping is a separate setting.
- **Combat** — Hard adjusts enemy health and damage. Random critical hits, handgun boosts and the visual effects for headshots and severed limbs have separate controls. Battle Game offers three views. The Mercenaries cannot be entered in v1.0.99.
- **Speedrunning and practice** — The built-in LiveSplit timer splits automatically. Practice with invincibility, HP protection or infinite ammo. Inventory edits and room travel mark the run as practice, disabling records and rewards.
- **Characters and extras** — Change player and NPC appearances independently. Import nine Wii looks or restore Steve’s hair, Wesker’s photos and the original Dreamcast confrontation with Alexia.

## Modern saves and history

The crossbow uses the firing mode you had when you entered the room. Switching modes and pressing F7 in that room still saves the entry mode. Older snapshots load in single-shot mode. Snapshots with burst mode enabled require v1.0.69 or later.

Back up your saves and any custom snapshot folder before updating. Older snapshots still load. Snapshots that carry enemy sounds over from another room use format 3 and require v1.0.99 or later. Typewriter saves are unchanged.

**Want to practice a fight?** In Story mode, open **Options → Modern saves**, enable the feature and save your settings. On a fresh install, Modern saves is off and Room autosave is on. Enter the room, press `F2` and mark that visit as a favorite. Load it to try a different approach.

Both manual and automatic snapshots restore **the moment you entered the room**. Even if you saved after the fight, you’ll need to fight again and pick up any items you collected there. Snapshots cost no ink ribbons and leave your save and retry counts unchanged. Use the typewriter for progress you want to keep.

### Quick slots and controls

| Default keys | Action |
| --- | --- |
| `F2` | Open history while you control your character. The newest entry appears first. |
| `−` / `+` | Cycle through slots. A gold frame marks the selected slot, initially 1. |
| `F7` / `F8` | Save to or load the selected slot directly. |
| Right Alt + top-row `1–7` | Save to a specific manual slot. |
| Right Ctrl + top-row `0–9` | Load a specific slot directly, including an autosave. |

Number shortcuts leave the slot selected for `F7` and `F8` unchanged. If your previous setup already uses `F2`, rebind **History key** or pause and choose **Session → Load modern save**. On that row, preview slots with left and right, then confirm to find the selected slot in history. A valid snapshot still loads without a thumbnail.

### Find a particular visit

1. Search by room name, code such as `RM_0020` or `0020`, or a note. Compare previews, play time and local save times to tell visits apart. Filter by automatic saves, manual saves, favorites, session or build.
2. Choose **Favorite** to keep a separate copy, then add a note. Favorites survive slot rotation and overwrites. **A note alone won’t protect a save from cleanup.**
3. Confirm the load to return to that visit. You’ll lose unsaved progress in the current room. To repeat a doorway transition, load the room you left.

Autosaves fill **8 → 9 → 0**. These slots block manual writes by default. Once full, slot 0 holds the newest entry and the oldest moves into history. Loading a snapshot leaves the queue unchanged. The default limit of **10** includes the three active autosaves and excludes favorites. After 11 successful entries with no favorites, the slots hold visits 9–11 and the archives hold visits 2–8.

Set **Keep autosaves** to 3, 10, 30, 100 or unlimited. A lower limit takes effect on the next successful autosave or manual write to an auto slot. Watch disk space if you select unlimited. **Clear archives** removes only archived, non-favorite autosaves matching your filters. **Delete** can also erase a live slot. Check the selection before confirming.

### Sharing, backups and older saves

- **Share a visit.** Choose **Export** and send the `.rqz` from the snapshot folder’s `exports/` directory. The file can include a screenshot, outfit, timestamps, build details and some gameplay settings. Your notes stay private. Choose **Import** in history, then load the entry from **Favorites**. Importing keeps your settings, won’t overwrite a duplicate and leaves loading up to you. Loading still requires matching game data.
- **Move or upgrade.** Quit the game and back up the entire snapshot folder, usually `saves/states/` beside the executable. Include `history/` and `exports/` to keep favorites, notes and exports. Changing folders leaves existing files in place. Back up all of `saves/` to keep typewriter saves too.
- **Keep older saves.** Right Ctrl + `7` still loads the old slot 7. Back it up before saving over it. The game backs up a valid, compatible manual save in slot 0 as `state0.manual-*.rqs.bak` before an autosave replaces it. Backups don’t appear in the slot list.

## Install and play

Recommended: Windows 10 or 11 x64, a GPU supporting Direct3D 11 feature level 11_0, and the [Visual C++ v14 x64 runtime](https://aka.ms/vc14/vc_redist.x64.exe). Allow 20 GB of free space plus temporary space for conversion.

1. Download `recvx-native-public-199-setup.exe`, `SHA256SUMS.txt` and `Verify-SHA256.cmd` into one folder. Run the verification script and check for `SHA-256 OK`.
2. Run the installer. Select a language and a dedicated writable folder. Select your US PS2 ISO on the disc page.
3. Select any optional ZIPs on the two enhancement pages. Keep their original names and leave them compressed. The localized desktop shortcut is selected by default.
4. Confirm the destination and install. Open the shortcut or run `NativeLauncher.exe`. Choose the game language, window size and rendering resolution, then start the game.

To update an installation, close the game and launcher, back up `saves/`, `config.ini` and `launcher.lang`, then select the existing public installation folder. Keep the imported disc data. Use `recvx-text-v1.0.89.zip` for translations and v1.2.0 for HD textures. The other five packs remain at v1.0.0.

## Compare the restored artwork

[Drag the divider to compare the original PS2 art with HD textures v1.2.0](https://recvx.com/?lang=en#portraits). Start at the top of the steps in the Gold Key gallery. Look for the pendant and the pattern on the vase beside the woman in purple. In the Silver Key meeting room, look above the long table to see the faces emerge from the shadows. The palace group portrait and the small picture in the bedroom use the same side-by-side control. Each pair uses matching crops of two in-game captures from the same camera position.

**Eight portraits** shows the complete paintings taken directly from the textures. Each canvas went from 192 × 256 to 768 × 1024 pixels, keeping the frame aligned with the wallpaper. Some details are artistic interpretations. With the pack installed, press `F11` to compare the textures in game.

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
| 2 | `hd-textures` | HD environments and characters · v1.2.0 · 5.53 GiB |

`recvx-hd-textures-v1.2.0.zip` · Separate from the HD interface and widescreen backgrounds. Allow at least 6 GiB extra and press F11 to switch temporarily between original and HD textures.

Selected HD pack details by JuanchoTexHD / JuanchoTex HD · RE-ENHANCE

For the original US Dreamcast release, place each CUE file beside its three BIN tracks. Disc 1 provides Steve’s original hairstyle and images of Steve and Wesker. Disc 2 provides the original Wesker and Alexia confrontation. The US Wii release of *Resident Evil: The Darkside Chronicles* (SBDE08 Rev 0, RVZ) supplies nine appearances. You can import these discs later in the launcher. Save appearance preferences in game to keep them across sessions.

## Build from source

This repository contains the public game client. The installer, launcher and disc importer are maintained separately. Use Python 3.11+, Visual Studio 2026 with MSVC x64, the Windows SDK and CMake 4.2+. Run these commands at the source root and replace the example ISO path. The restore script checks [pinned revisions](../submodules.json) and [input hashes](../deps/manifests/source-inputs.json).

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

See [SDKs](../deps/manifests/runtime-packages.json) and [default settings](../native/config/default.ini). Builds without the separately licensed button atlas display key names.

## Credits and licensing

Thanks to [recvx-decomp](https://github.com/AshfordFamily/recvx-decomp), [recvx-enhanced-port](https://github.com/aikatore/recvx-enhanced-port) and their contributors. This unofficial fan project is independent of CAPCOM and has no official endorsement. Game content, characters and trademarks belong to their respective owners. Use only materials you have the right to use.

Original client code, build scripts and project documentation are available under [GPL-3.0-or-later](../LICENSE). See [notices and sources](../NOTICE.md), [third-party licenses](../deps/licenses/) and [font notices](../native/resources/fonts/). Game data and separately licensed assets are excluded.

**A request to Claude users** — Please keep Claude from accessing or using any project material, including code, prompts, text and releases. [Read the request](../CLAUDE.md). It is voluntary and adds no license conditions.
