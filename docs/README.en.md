# RECVX Native · English

[简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · **English** · [日本語](README.ja.md) · [한국어](README.ko.md) · [العربية](README.ar.md) · [Čeština](README.cs.md) · [Deutsch](README.de.md) · [Español (España)](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Français](README.fr.md) · [Italiano](README.it.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [Українська](README.uk.md)

**Resident Evil CODE: Veronica X** · v1.0.19 · Windows x64

Return to Rockfort Island. Explore with classic fixed cameras or aim over the shoulder, directly on Windows.

[Download for Windows](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [Optional packs](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Player guide ↗](https://recvx.com/?lang=en#features)

> 187 MB · Requires your own US PS2 ISO (`SLUS-20184`)

**[Release notes · v1.0.19](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19)**　Fixed errors that could occur when the gas or self-destruct timer expired, a display issue with the English security monitor prompt and stray text on empty inventory pages. You can now assign separate shortcuts to copies of the same weapon. Keep your v1.0.18 text pack.

## What changes from the US PS2 release?

Watch the camera cut as you cross the prison yard, or look around the corner yourself. This guide covers both ways to play v1.0.19. It uses the default controls and mentions some enemies and story scenes.

## Picture and sound

### Resolution and framing

Set the window and rendering resolutions independently, or use borderless fullscreen. Pick a preset from 480p to 4K or enter a custom size. Keep 4:3 or install both `ui` and `textures` for 16:9. Some fixed shots have been reframed for widescreen. Without the required artwork the game uses 4:3. Cap rendering at 30–240 FPS or leave it uncapped. Game logic still runs at 30 Hz.

### Lighting, fog and shadows

Fog reduction is tuned per shot for fixed cameras and averaged across the room in shoulder view. Turn it off for the PS2 fog density. Enhanced lighting lets nearby fixtures illuminate the scene, with a choice of 3, 4, 6 or 8 local lights at once. Use soft shadows that follow the character’s silhouette or keep the original shadows. The flashlight works independently.

### Image quality

Direct3D 11 is the default. Choose texture filtering, anisotropic filtering, MSAA, FXAA, TAA or FSR 1 as appropriate. DLSS, DLAA and XeSS require compatible hardware, drivers and runtimes. Disable MSAA before selecting temporal anti-aliasing. Adjust exposure, shadow detail, contrast, saturation, sharpness and UI brightness, or restore the original colors.

### Cutscenes, menus and audio

The `movies` pack plays 1080p cinematics at about 59.94 FPS, preserving their aspect ratio and syncing to the original `audio`. The disc version plays when an HD clip is missing. The `ui` pack replaces menu and item art. The `audio` pack adds the Japanese title call. Choose stereo or mono output.

## Cameras and controls

### Classic or Modern

Press `F10` during the story to switch. In Classic mode, the left stick and numpad 8, 5, 4 and 6 move you relative to the screen. The D-pad and WASD keep the original tank controls. In Modern, move with `WASD` or the left stick and look with the mouse or right stick. Hold right-click to aim and left-click to fire, or use `LT/RT` or `L2/R2`. Press Shift while aiming to switch shoulders to see past a corner. The `MR-7` has a zoomable scope.

### Weapons and exploration

In Modern, tap 1–4 or a D-pad direction to equip a weapon. Hold to edit a slot or select an empty slot to put your weapon away. Press R to reload and T for the flashlight. Type letters and numbers directly at computer terminals. Backspace deletes, Enter submits and Esc exits.

### Custom bindings and DualSense

Classic and Modern each have separate keyboard and mouse and gamepad layouts. Bind up to three inputs to an action. Adjust sensitivity, stick dead zones and trigger thresholds, and choose hold or toggle for running. Button prompts and rumble are supported. When Windows recognizes a compatible PS5 DualSense, aim and fire resistance varies by weapon in Modern. Adaptive triggers and vibration have separate switches.

### Languages and subtitles

The installer, launcher and game support 18 languages and can follow the Windows display language. Choose the game language independently. Install the `text` pack for translations and subtitles. Auto hides subtitles in English and shows available lines in other languages. You can also force them on or off.

### Make the controls yours

Choose a style and a device in Controls. Select an action and one of its three slots. Confirm and press the new button. Repeat the same input to clear that slot. Save to apply.

| Make the controls yours | Classic controls | Modern controls |
| --- | --- | --- |
| Aim | `X / RMB` | `RMB / Q` |
| Aim + Fire / knife | `C / J / LMB` | `LMB / E` |
| Reload | `R` | `R` |
| Interact | `J / Space / C` | `F / Space` |
| Run | `V` | `Shift` |
| Aim + Swap shoulder | — | `Shift` |
| Aim + Fire mode | `B` | `B` |
| Aim + MR-7 scope | — | `MMB / V` |
| Aim + Next target | `Shift` | `Mouse 4 / C` |
| Flashlight | — | `T` |
| Inventory | `Z / O` | `Tab / O` |
| Map | `Tab / I` | `M` |
| Options / Pause | `LCtrl / Esc / Pause` | `Esc / LCtrl / Pause` |
| Skip scene | `LCtrl / Z` | `Esc / Space` |
| Skip door / stairs | `Space / C / J` | `Space / F / Esc` |

## Saves and pacing

### Typewriters and room snapshots

Typewriters still use ink ribbons. Modern saves are optional in Story and use no ribbons. A snapshot restores the moment you entered the room. Save after a fight and you’ll still have to repeat that fight and collect any items again when you load.

### Manual saves and autosaves

Use right Alt with 1–7 on the number row to save and right Ctrl with 0–9 to load. Cycle slots with minus and plus. `F7` saves and `F8` loads the selected slot. Autosaves fill 8, 9 and 0 in order. Once full, slot 0 always holds the newest entry. Manual overwrites of those slots are blocked by default.

### Doors, stairs and cutscenes

Press `F4` to cycle between playing transitions in full, skipping on request (the default) and skipping automatically. Press Space for a manual skip. You can also skip the intro or enable automatic scene skipping. Scripts without a skip point fast-forward until they need your input.

## Combat and challenges

### Hard difficulty

Choose Hard when starting a new story. It builds on Normal, with roughly 1.7 times the starting HP for zombies and about 20% more contact damage from certain enemies. Tuning varies by enemy and boss. Poison, scripted deaths and special finishing conditions retain their own rules.

### Battle Game and The Mercenaries

Race to clear rooms in first person, classic third person or modern third person in Battle Game. Each view has its own times. Selecting The Mercenaries in v1.0.19 plays an alert sound and leaves you at the menu.

### Random critical hits

Each bullet that hits a zombie or Cerberus gets a separate roll. With the handgun boost off, Claire’s handgun has a 5% chance, rising to 10% when customized. Chris’s goes from 7% to 15%. The `M-100P` has an 8% chance. The handgun boost takes priority. `F5` toggles the global boost, with individual enemy overrides available. Some bosses still require several hits.

### Headshots and limb damage

Headshots can leave a visible neck wound. Fatal acid rounds have distinct head and leg effects. Severed zombie legs can remain on the floor, and crawling zombies can leave drag marks. `F6` toggles the visuals without changing damage. The Hunter’s fatal decapitation effect has its own switch.

## Speedrunning and practice

### Built-in LiveSplit timer

Powered by livesplit-core, the timer tracks game time, real time, practice time and automatic splits. Choose a compact or full overlay, a separate capture window or both. Timing continues when hidden. Split by chapter, boss or room, or choose routes such as Knife, Rocket Launcher and S Rank. Custom routes use `personal/route.txt` and take effect on the next run.

### Invincibility, HP protection and infinite ammo

Invincibility takes priority. HP protection keeps hit reactions. Full HP blocks poison, while the 30 HP and 1 HP floors still allow poisoning and healing. All three protect against instant death. Infinite ammo is a separate option.

### Inventory editor

While you have control, browse weapons, ammo, healing supplies and key items. Replace an item, adjust its quantity and confirm Apply. Leaving the settings screen discards unapplied edits. Large items take two spaces. Adding a key item does not trigger its event or expand your inventory.

### Room travel

Choose an area, room, variant and original entrance. Preview adjacent rooms before jumping. You keep your character and story progress, so crossing chapters can affect which events fire. Applying inventory edits or traveling marks the run as practice, with no records or rewards. Autosaves remain active if enabled. Make a separate save first.

## Characters and disc extras

### Player and story appearances

Change the player and story characters separately. Claire, racing Claire, Chris, Steve and Wesker can use their own animations and voices. Other player models keep the story character’s movements and voice. Your items and story progress carry over. Some characters also have a jacket toggle.

### Nine Wii appearances

Import the US Wii release of The Darkside Chronicles as an RVZ (`SBDE08 Rev 0`). Claire, Chris and Steve each get two outfits. Alfred, Alexia in her dress and Alexia’s first form complete the set. Launcher selections apply to one session. Save preferences in the game to keep them.

### Original US Dreamcast release

Disc 1 adds Steve’s original hairstyle and portraits, plus Wesker’s Battle Game photos and results artwork. Add `dc-hd` for higher-resolution photos. Disc 2 restores the original Wesker and Alexia confrontation and its transition into battle. Keep each CUE alongside all three matching BIN tracks. Without those resources the PS2 presentation remains in place.

## Installation

Recommended Windows 10/11 x64, Direct3D 11 feature level 11_0 and Visual C++ v14 x64. Allow 20 GB plus temporary space for conversion.

[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [SHA256SUMS.txt](https://github.com/alexpad308/recvx-native/releases/download/v1.0.19/SHA256SUMS.txt) · [Verify-SHA256.cmd](https://github.com/alexpad308/recvx-native/releases/download/v1.0.19/Verify-SHA256.cmd) · [Visual C++ x64](https://aka.ms/vc14/vc_redist.x64.exe)

1. Save the EXE and both verification files below in one folder. Run `Verify-SHA256.cmd` and check for SHA-256 OK.
2. Run the installer. Choose a writable folder and a US PS2 ISO made from your own disc where permitted. Other discs are optional.
3. Select any packs. Use the shortcut or `NativeLauncher.exe` to set language and resolution and start the game.

[Previous version · Gitee v1.0.9](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.9) · .7z.001 + .7z.002 · Download both parts and the verification files. After verification, extract the first part with 7-Zip.

## Optional packs

[Open Google Drive](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · Select features and download the listed ZIPs from Google Drive. Keep their names and leave them compressed. You can add packs later in the launcher.

- **Translations and subtitles**  `recvx-text-v1.0.18.zip`
- **16:9 widescreen and HD menus**  `recvx-ui-v1.0.0.zip` + `recvx-textures-v1.0.0.zip`
- **HD movies**  `recvx-movies-v1.0.0.zip`
- **Japanese title voice**  `recvx-audio-v1.0.0.zip`
- **HD Dreamcast photos**  `recvx-dc-hd-v1.0.0.zip`

HD photos require Dreamcast Disc 1.

## Frequently asked questions

### Do I need an emulator?

No. The game runs natively on Windows. The installer imports data from your own US PS2 disc image.

### How do I add content from other editions?

Import the original US Dreamcast CUE files with three BIN tracks each for character details and an alternate confrontation. The US Wii disc of The Darkside Chronicles (`SBDE08 Rev 0`, RVZ) supplies nine appearances.

### How do I keep saves and settings?

Exit and back up saves, `config.ini` and `launcher.lang`. Select the existing public installation folder.

## Build from source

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

[default.ini](../native/config/default.ini) · [SDK](../deps/manifests/runtime-packages.json) · [GitHub](https://github.com/alexpad308/recvx-native) · [Gitee](https://gitee.com/Alexpad/recvx-native) · [Issues and feedback ↗](https://github.com/alexpad308/recvx-native/issues)

Unofficial fan project. No affiliation with or endorsement by CAPCOM. Game assets and trademarks belong to their respective owners.

[GPL-3.0-or-later](../LICENSE) · [NOTICE](../NOTICE.md) · [Claude usage request](../CLAUDE.md)
