#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include <string>
#include <vector>

// The first four columns are the legacy RXT order. Automatic has no column.
enum class RecvxUiLanguage { Automatic, English, Chinese, Japanese, TraditionalChinese,
                             French, German, Spanish, Russian,
                             Korean, Italian, PortugueseBrazil, Polish, Turkish, Ukrainian,
                             SpanishLatinAmerica, PortuguesePortugal, Czech, Arabic };
inline constexpr unsigned recvx_ui_base_columns = 4;
inline constexpr unsigned recvx_ui_legacy_columns = unsigned(RecvxUiLanguage::Russian);
inline constexpr unsigned recvx_ui_columns = unsigned(RecvxUiLanguage::Arabic);
const char *recvx_ui_language_code(RecvxUiLanguage language);
bool recvx_ui_language_extended(RecvxUiLanguage language);
enum class RecvxUiText {
    PressStart, LoadGame, NewGame, Options, ExtraGame, Difficulty, VeryEasy, Easy, Normal, Hard,
    SaveGame, Slot, Empty, Damaged, Unavailable, Yes, No, LoadConfirm, OverwriteConfirm,
    SaveConfirm, Loading, Saving, KeepOpen, Updating, Loaded, Saved, EmptyError,
    DamagedError, LoadError, SaveError, ReturnConfirm, QuitConfirm, Resume, CancelTitle,
    Unsaved, RetryConfirm, DemoPlay, Battle, Mercenaries, ComingSoon, Wesker, Racing,
    MenuSelect, MenuConfirm, MenuBack,
    ExitGame, Classic, Modern, ClassicHelp, ModernHelp, FirstPerson, ThirdClassic, ThirdModern, Legacy, Count
};
bool recvx_ui_language_parse(const std::string &value, RecvxUiLanguage &language);
RecvxUiLanguage recvx_ui_language_resolve(RecvxUiLanguage requested, const wchar_t *locale);
void recvx_ui_language_set(RecvxUiLanguage requested);
RecvxUiLanguage recvx_ui_language();
// Resolve a legacy English label in the current extended language.
// The caller retains ownership of the fallback (including dynamic atlas names).
const wchar_t *recvx_ui_extended_label(const wchar_t *english);
inline bool recvx_ui_japanese_brand() {
    const auto lang=recvx_ui_language();
    return lang==RecvxUiLanguage::Chinese || lang==RecvxUiLanguage::TraditionalChinese ||
        lang==RecvxUiLanguage::Japanese;
}
bool recvx_ui_language_traditional();
const wchar_t *recvx_ui_language_name();
enum class RecvxSubtitleMode { Automatic, On, Off };
void recvx_ui_subtitles_set(RecvxSubtitleMode mode);
bool recvx_ui_subtitles_enabled();
enum class RecvxUiRegion { Default, Title, SaveHeader, SaveList, SavePrompt, ExitPrompt, Message, Inventory, Document, Count };
inline constexpr const char *recvx_ui_regions[]={"","_title","_save_header","_save_list","_save_prompt","_exit_prompt","_message","_inventory","_document"};
static_assert(sizeof(recvx_ui_regions)/sizeof(recvx_ui_regions[0])==unsigned(RecvxUiRegion::Count));
struct RecvxUiFontStyle {
    std::wstring face, file;
    unsigned weight = 0; // Zero inherits the region default.
};
struct RecvxUiFonts {
    RecvxUiFontStyle styles[4][unsigned(RecvxUiRegion::Count)]; // en (Latin/Cyrillic), zh-CN, ja, zh-TW. ko/ar select dedicated faces.
};
// Parse one font_<language>[_<region>][_file|_weight] INI value (UTF-8).
bool recvx_ui_font_setting(RecvxUiFonts &fonts, const std::string &name, const std::string &value);
// Load validated process-private font files; INI parser resolves relative paths.
bool recvx_ui_fonts_set(const RecvxUiFonts &fonts);
uint64_t recvx_ui_font_revision();
// The DirectWrite overlay builds a private collection from the same files as GDI.
const std::vector<std::wstring> &recvx_ui_sans_paths();
const wchar_t *recvx_ui_sans_face(RecvxUiLanguage language);
const wchar_t *recvx_ui_text(RecvxUiText id);
const wchar_t *recvx_ui_player(unsigned player);
const wchar_t *recvx_ui_save_room(unsigned room);
std::wstring recvx_ui_key_text(RecvxUiText id, const std::wstring &key);

struct RecvxUiLine {
    std::wstring text;
    int x, y, width, height;
    unsigned pixels = 22;
    uint32_t color = 0xffffffffu;
    bool centered = false;
    bool sans = false;
    unsigned weight = 400;
    int letter_spacing = 0;
    // UTF-16 prefix visibility only; fixed-size measurement and centering use
    // all text.
    size_t visible_units = std::wstring::npos;
    RecvxUiRegion region = RecvxUiRegion::Default;
    // Optional source-authored UTF-16 advances, in logical pixels. This retains
    // English message placement without a separate bitmap-font renderer.
    std::vector<int> advances;
    // Host overlays can request a fixed family independently of game UI fonts.
    std::wstring face;
    bool decorated = true;
    float horizontal_scale = 1.0f;
    // Optional per-UTF-16 fill colors. Layout/measurement remains one shaped
    // line; annotations never change wrapping, reveal, outline or shadow.
    std::vector<uint32_t> ink_colors;
    // The original cursor or atlas symbols already determine the left edge.
    bool source_anchor = false;
    std::string prompt; // Physical icon ID. Text is the fallback and part of the cache key.
    bool right_aligned = false;
    size_t key_offset = std::wstring::npos; // Inline binding in the localized sentence.
    bool menu_fit = false; // Permit horizontal fitting independently of the frame artwork.
    bool caret = false; // Cache the logical trailing edge of the shaped run.
    bool check_coverage = false; // Resolve a missing glyph for the entire run on a raster cache miss.
    // Bilingual captions can select the corresponding configured font without
    // changing the UI language. All other runs inherit the active language.
    RecvxUiLanguage language = RecvxUiLanguage::Automatic;
    bool italic = false;
};
struct RecvxUiPrompt { std::string icon; std::wstring label; };
using RecvxPromptResolver=RecvxUiPrompt (*)(void *,unsigned);
void recvx_ui_prompt_source(RecvxPromptResolver resolver,void *context);
inline constexpr unsigned recvx_ui_map_out=0x20000u,recvx_ui_map_in=0x40000u;
inline constexpr unsigned recvx_ui_fixed_start=0x10000u; // Outside the 16 physical Pad bits.
RecvxUiPrompt recvx_ui_prompt(unsigned physical_mask);
void recvx_ui_prefix(RecvxUiLine &line,const RecvxUiPrompt &button,bool named=false);
void recvx_ui_start_badge(std::vector<RecvxUiLine> &lines);
RecvxUiPrompt recvx_ui_key(const std::string &name);
void recvx_ui_badge(std::vector<RecvxUiLine> &lines,const RecvxUiPrompt &prompt,
                    int center,int y,int width,int height);

void recvx_ui_plate_face(RecvxUiLine &line);
// Resolve the configured prose face before wrapping literal symbols.
void recvx_ui_prose_face(RecvxUiLine &line);
enum class RecvxMenuRole { Title, Label, Body, Button };
void recvx_ui_menu_style(RecvxUiLine &line,RecvxMenuRole role);
struct RecvxUiBitmap {
    unsigned width = 0, height = 0;
    std::vector<uint8_t> rgba;
    std::wstring font;
    float caret_x = 0.0f;
    float baseline = 0.0f; // Physical pixels, single-run atlas composition.
};
// Measured paragraph layout. Single source line breaks become soft wraps;
// blank lines retain paragraph boundaries. Logical font size is fixed. Returns
// false with an overflow diagnostic if the source-owned page cannot contain it.
// Indentation affects only each paragraph's first line, in logical pixels.
// Vertical centering uses the complete laid-out block, independent of reveal.
// Captions and inventory descriptions balance two lines. Only inventory
// reserves a second row when vertically centering a single line.
enum class RecvxUiParagraphFlow { Prose, Document, Inventory, Subtitle, Caption };
bool recvx_ui_paragraph(const RecvxUiLine &box, size_t visible_units,
    float density, std::vector<RecvxUiLine> &lines, unsigned max_lines = 0,
    unsigned line_gap = 10, unsigned first_line_indent = 0,
    bool vertically_centered = false,
    RecvxUiParagraphFlow flow = RecvxUiParagraphFlow::Prose, int *first_width = nullptr);
// Unicode PC text only. Source message codes and source font metrics stay separate.
// Grayscale coverage is downsampled to output density, then composed with a
// one-physical-pixel dark-coffee outline and two-pixel gray-black shadow
// (no ClearType color fringes). Source highlight/fade colors remain meaningful.
bool recvx_ui_raster(unsigned width, unsigned height, const std::vector<RecvxUiLine> &lines,
    RecvxUiBitmap &bitmap, float density = 1.0f);
struct RecvxUiTextTexture { std::wstring key; float caret_x=0.0f; };
// Layout stays logical; cache identity includes density, language and font revision.
bool recvx_ui_text_prepare(recvx::QuadRenderer &renderer, unsigned slot, RecvxUiTextTexture &owner,
    const std::vector<RecvxUiLine> &lines, unsigned width, unsigned height);
bool recvx_ui_text_draw(recvx::QuadRenderer &renderer, unsigned slot, RecvxUiTextTexture &owner,
    const std::vector<RecvxUiLine> &lines, unsigned width = 640, unsigned height = 480);
