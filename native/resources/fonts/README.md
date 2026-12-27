# Bundled UI fonts for 18 locales (2026-12-20)

The default game UI and overlay use private resources from this directory.
Menu values, buttons and descriptions use the body family.
Titles, tabs and section labels use the title family.
Windows supplies rendering services. No system-wide font installation is needed.

| Locales | Body | Sans titles and labels |
| --- | --- | --- |
| zh-CN | Recvx UI Zhuque Fangsong | Source Han Sans CN |
| zh-TW | Recvx UI Han Wang Li Shu | Source Han Sans TW |
| ja | Recvx UI Serif JP | Source Han Sans JP |
| ko | NanumMyeongjo Bold | Source Han Sans KR |
| ar | Recvx UI Arabic Bold | Recvx UI Arabic |
| en, fr, de, es, ru, it, pt-BR, pl, tr, uk, es-419, pt-PT, cs | Tinos Bold | Recvx UI Sans |

Adobe Source Han Sans regional OTFs and Tinos TTFs are unmodified.
Recvx UI Sans and Recvx UI Arabic are renamed static Noto Sans and Noto
Sans Arabic instances (normal width, weights 400 and 700). The latter
includes 11 scaled Greek and Hebrew outlines from matching Tinos weights
for mixed-script strings. Both families include seven controller symbols
converted from Source Han Sans CN. Distribute OFL-SourceHanSans.txt, OFL-Tinos.txt,
OFL-NotoSans.txt and OFL-NotoSansArabic.txt with these files. Retain
all pre-existing notices, including GPL-WangLiShu.txt for the Han Wang subset.

`manifest-runtime.json` lists release files and SHA-256 values. For offline
regeneration with fontTools 4.69.1, use the separate local art library.
From that library's root, see ui/README.md and run
python -B tools/prepare_ui_fonts.py in a fresh copy. The reviewed inputs
are listed in tools/ui_font_inputs.json. The older recipes and file sizes
below document their history.

Explicit family, file and weight choices remain supported. An old English
default of Times New Roman with no file uses Tinos if the named family is absent.
The default profile ships Tinos. User-specified fonts and arbitrary user input
can require additional character coverage.

> Migration note (2026-11-07): the existing licensed font binaries, manifests and notices moved together. Font choice, glyphs and layout are unchanged. The reproduction recipes below are historical provenance; font/catalog authoring tools remain in __old__ and are not part of the production build. Do not execute these historical commands as new-architecture instructions. Current runtime lookup uses native/resources/fonts or a staged fonts directory.

# PC UI font subsets

## Japanese default (2026-10-30)

Japanese game UI explicitly selects **Recvx UI Serif JP**, independently of
Chinese faces. It is a renamed **Noto Serif CJK JP Regular** Mincho subset under
SIL OFL 1.1, chosen for its traditional serif appearance. It is not the original
CAPCOM font. Existing
`font_ja_<region>` / `_file` / `_weight` overrides remain available.

`manifest-japanese.json` is authoritative for the current JP subset, superseding
the old JP entry in the historical combined `manifest.json`. It records the
pinned source revision/hash, output hash, exact codepoints and local catalog
hash. The subset includes original Japanese catalog text, PC-owned Japanese UI
and English fallback glyphs; it does not include Chinese translations or any
proprietary font outlines. The 2026-10-30 output was 854,008 bytes with no missing
catalog codepoints. Narrative strings remain in ignored local output.

```powershell
.venv/Scripts/python.exe __old__/tools/project/generation/make_native_text_catalog.py
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/pc-ui-fonts work/cache/font-output/japanese-reproduced --profile serif_jp --text-catalog work/generated/native_text/catalog.json
```

Use a fresh output directory, then copy the OTF and `manifest-japanese.json` into
this folder with the unchanged `OFL.txt`. No system-wide font installation is
required. Font size, window-density rasterization, outline/shadow and original
selection control remain shared with the existing text renderer.

## Current default policy (2026-10-30)

Simplified Chinese uses **Recvx UI Zhuque Fangsong** for every game text region
except the start/title menu. Traditional Chinese uses **Recvx UI Han Wang Li Shu**
(王漢宗中隸書繁) for the same regions, including documents. Both title menus keep
the bundled Source Han Sans CN/TW faces. Logical sizes and layout
contracts are shared. WenKai and Ma Shan Zheng are retained only as optional
resources; neither is selected by defaults or the Chinese built-in fallback chain.

Han Wang Li Shu is a renamed 880,936-byte subset of `wangfonts-1.3.0/wt021.ttf`,
under **GPL-2.0-or-later**, independently of the other fonts' OFL licenses.
`GPL-WangLiShu.txt` preserves the full license. `manifest-wang-lisu.json` pins
input/output hashes, source archive URL, exact codepoints and modifications.
The generator preserves font copyright/license names, renames the family and
drops the unsupported legacy `mort` table. Original source software is available
in the [archived upstream package](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/wangfonts/wangfonts-1.3.0.zip);
distributions of this modified GPL font must also provide its corresponding
font source and this generation recipe under its license.

Place the archived `wt021.ttf` and `license.txt` (renamed `wang-license.txt`) in
an ignored input directory and use a fresh output directory:

```powershell
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/font-research-20261029 work/cache/font-output/wang-lisu-reproduced --profile wang_lisu --text-catalog work/generated/native_text/catalog.json --subtitle-tracks work/generated/native_text/subtitle_tracks.pending.json --unbound-faq work/generated/native_text/subtitle_unbound_zh_tw.json
```

Copy its TTF, license and manifest together. The Traditional subset deliberately
contains Traditional content only. Offline conversion replaces `嘞` with `啦`
and `®` with `(R)`; `traditional_font_replacements.json` records source text,
before/after text and occurrences in ignored catalog output. No runtime character
conversion or missing-glyph system-font substitution is needed for the audited
catalog. The 2026-10-30 outline audit reports 100% coverage for all 1,600 required
Simplified characters in Zhuque and 1,627 Traditional characters in Han Wang.
Arbitrary user/device names and untranslated source-language fallbacks are outside
this finite game-text audit. Diagnostic host console/overlay retains its separate
DirectWrite renderer and window-pixel sizing with the private sans collection.

## Optional legacy families

The optional family **Recvx UI Kai SC** is a renamed subset of
[LXGW WenKai Regular v1.530](https://github.com/lxgw/LxgwWenKai/releases/tag/v1.530),
under SIL OFL 1.1. It has a Kai-style handwritten appearance. The original
copyright and full license are in `OFL-WenKai.txt`; `manifest-wenkai.json` records
input/output hashes, revision and Unicode coverage. The modified desktop subset
uses a new family name, respecting the upstream Reserved Font Names. It contains
no game font data. It is no longer selected for FILE/document body by default.

Pinned WenKai revision: `4becfb4d5cf0c92cfdb60a6e9b504bda43315325`.
Download `LXGWWenKai-Regular.ttf` from the release above and `OFL.txt` from that
revision into an ignored folder, then reproduce with:

```powershell
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/pc-ui-fonts/wenkai-v1.530 work/cache/pc-ui-fonts/wenkai-reproduced --profile wenkai --text-catalog work/generated/native_text/catalog.json
```

Copy the generated TTF, `OFL-WenKai.txt` and `manifest-wenkai.json` together into
this folder. The generator checks pinned hashes and every catalog codepoint,
preserves copyright/license metadata and renames the modified font. WenKai is
about 1,129 KiB. Set `font_zh_document = Recvx UI Kai SC` to use this face for FILE/document
body text. Existing explicit per-region overrides continue to apply.

Recvx UI Serif SC and JP are renamed, local-catalog subsets of **Noto Serif CJK
Regular** (the Source Han Serif / Noto Serif CJK open-source family), distributed
under the SIL Open Font License 1.1. See OFL.txt for the complete copyright and
license notices. They contain no CAPCOM font data. The renamed families are
modified font software; they do not claim to be the unmodified upstream fonts.

Source: https://github.com/notofonts/noto-cjk

Pinned revision: `f8d157532fbfaeda587e826d4cd5b21a49186f7c`

Original files: `Serif/OTF/SimplifiedChinese/NotoSerifCJKsc-Regular.otf`,
`Serif/OTF/Japanese/NotoSerifCJKjp-Regular.otf`, and `Serif/LICENSE`.
The current SC and JP subsets use `manifest-serif-sc.json` and `manifest-japanese.json`. The combined `manifest.json` remains a historical record.

Reproduction requires Python and `fonttools==4.61.1`. Place the pinned original
files and license (named OFL.txt) in an ignored local input folder, then run:

```powershell
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/pc-ui-fonts work/cache/pc-ui-fonts/reproduced
```

The generator verifies pinned input hashes, rejects overwrites, checks catalog
coverage, retains font copyright notices, copies the full license and renames
the subset's name/CFF metadata.
Regenerate deliberately when adding translations: these are catalog subsets,
not general-purpose CJK fonts. Consult the individual manifests for the current sizes.
Use `--text-catalog work/generated/native_text/catalog.json` to include local
game-text codepoints. Only the Unicode character set enters the font; narrative
strings remain in ignored local output. The exporter must run first.

CMake copies the listed files beside the native executable as `fonts/`. Runtime loading
uses Windows process-private font resources and does not install system fonts.
Development executables can also find `native/resources/fonts` through their ancestors.
The default font families are bundled. Startup reports missing required files.

## Zhuque Fangsong and Ma Shan Zheng

`Recvx UI Zhuque Fangsong` is generated from Zhuque Fangsong v0.212 ([upstream](https://github.com/TrionesType/zhuque)) under SIL OFL 1.1. It is the default Chinese family for ordinary messages, item labels and interaction text. Its subset is catalog-driven and covers the selected Chinese catalog characters; the generated manifest records its exact coverage.

`Recvx UI Ma Shan Zheng` is generated from the pinned Google Fonts source ([upstream](https://github.com/googlefonts/mashanzheng)) under SIL OFL 1.1. It is an optional resource, unused by current defaults. The renamed subset retains its original glyphs and includes additional glyphs from Ma Shan Zheng 2.003 and LXGW WenKai 1.530 for the current Simplified and Traditional text. See `manifest-mashan.json` for the exact sources and character lists. Keep both `OFL-MaShanZheng.txt` and `OFL-WenKai.txt`. Neither font is installed system-wide; the runtime loads bundled files with process-private font resources.

Reproduce the two subsets with:

```powershell
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/pc-ui-fonts/zhuque work/cache/font-output/zhuque --profile zhuque --text-catalog work/generated/native_text/catalog.json
.venv/Scripts/python.exe __old__/tools/project/generation/make_pc_ui_fonts.py work/cache/pc-ui-fonts/mashan work/cache/font-output/mashan --profile mashan --text-catalog work/generated/native_text/catalog.json
```


## Output resolution and per-language overrides

Native Unicode text is rasterized at the window's physical density, after scene
AA/upscaling. Logical layout stays640x480;
for example1920x1080 output gives2.25 physical pixels per logical pixel inside
the centered4:3 UI. Text textures keep that density instead of shrinking to480p.
Grayscale coverage avoids ClearType color fringes. The pale coffee `#A58B70`
outline is one physical pixel; the chocolate-black `#24150F` shadow is offset two
physical pixels. Ordinary fill is white; source highlight/fade colors retain
their existing meaning. Text caches include density, language,
region and font configuration revision. Font sizes are fixed logical values;
content length never reduces them. Paragraphs reflow within their layout boxes,
and overflow is reported for layout review. Vertical placement uses glyph ink
bounds rather than font-cell padding. Individual text textures are capped
at4096x4096, matching the existing texture-upload boundary.

`graphics.internal_resolution` controls scene reconstruction. A separate UI
composition target follows the visible window area while preserving submission
order, source depth, fades and masks. Raising window resolution does not require
raising scene resolution for sharp text. The existing 4096px texture limit still
bounds raster density. Temporal/FSR input resolution does not lower text density.
The original logos, backgrounds and game font atlases retain their source assets.

Edit the selected INI's `[ui]` section and restart. Family names and paths are
UTF-8, with original case preserved. The four profile keys are en, zh, ja and zh_tw.
Latin and Cyrillic locales share en. Korean and Arabic select dedicated families.
Automatic language selection follows the Windows UI language.

```ini
[ui]
language = auto
font_en = Tinos
font_en_weight = 700
font_zh = Recvx UI Zhuque Fangsong
font_zh_title =
; Optional title override; empty keeps Source Han Sans fallback
font_zh_title_weight = 700
font_zh_save_list = Your Chinese Body Family
font_zh_save_list_file = fonts/MyBodyFont.ttf
font_zh_save_list_weight = 400
font_zh_document = Recvx UI Zhuque Fangsong
font_zh_tw = Recvx UI Han Wang Li Shu
font_zh_tw_title =
font_zh_tw_document = Recvx UI Han Wang Li Shu
font_ja = Recvx UI Serif JP
```

The example custom family names and files must be replaced with your actual
fonts. A file is optional for an installed family. When supplied, its path is
relative to that INI (absolute paths also work), and its corresponding family
name is required. Use the font's internal family name, not its filename.
TTF/OTF/TTC resources load privately for this process. Explicit missing files or
unavailable families produce a configuration failure instead of silently choosing
another font; empty settings inherit the region's default. Font files must cover
the selected language's characters; Windows font linking may provide missing
glyphs where available. Do not commit personal/proprietary fonts.

| Key suffix | Text area |
| --- | --- |
| no region | Language default |
| `_title` | Press Start, title menu and difficulty choices |
| `_save_header` | Save/load heading and slot counter |
| `_save_list` | Slot numbers, names, room labels and empty/error slots |
| `_save_prompt` | Confirmation, progress and result messages |
| `_exit_prompt` | Return-to-title and quit confirmation |
| `_message` | Game messages and file paragraphs |
| `_inventory` | Item names and inventory annotations |
| `_document` | FILE/document body and special pages |

Every family key accepts optional `_file` and `_weight` siblings. Weight is
100..1000; empty means inherit. Region settings override their language defaults,
then built-in region styles apply. The save/load list retains its original
reveal/cue boundaries and fitting boxes. Game message translation is loaded from
the local generated catalog selected with `[ui] text_catalog`; missing entries
retain source English and are reported. Image-baked labels remain source assets.

The Traditional Chinese column uses Han Wang Li Shu for ordinary/document text, with
independent `font_zh_tw[_region][_file|_weight]` keys. Title/menu fallback uses
Source Han Sans TW. The selected body subsets
cover their respective source-page catalogs, dialogue and FAQ
text. The current manifests report no missing requested glyphs.
Use `--subtitle-tracks` and `--unbound-faq` alongside `--text-catalog` when
reproducing these subsets; see
`local/references/native-history/research/native_text_traditional_chinese_20261029.md` for exact commands.

Audio-aligned subtitles also require `--audio-timelines __old__/reports/data/ps2_audio_subtitle_timelines.json`. Use `--preserve-manifest native/resources/fonts/manifest-<profile>.json` when expanding a subset, and generate into a fresh output directory. These options only affect offline font generation. See `local/references/native-history/research/ps2_subtitle_english_audio_alignment_20261101.md`.

## Korean

The unmodified [Nanum Myeongjo Bold](https://github.com/google/fonts/tree/main/ofl/nanummyeongjo)
by NHN Corporation is registered privately for Korean. The font file
`NanumMyeongjo-Bold.ttf` has SHA-256
`bc9ed8e60d93fe6db054b8fb988481b625f2eef8cb2317ad0e9834681b8fe3f3`.
Distribute `OFL-NanumMyeongjo.txt` with it. The bundled fallback is Source Han Sans KR. The Korean catalog spells out alpha and epsilon in Hangul.
