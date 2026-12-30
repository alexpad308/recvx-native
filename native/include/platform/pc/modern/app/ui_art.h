#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include <vector>

// Optional presentation copies. No change to PS2 dimensions, palette or texture handles.
namespace recvx::art {
enum class ImageKind { Original, BakedHD, Localized };
bool initialize_ui_art(bool enabled);
const wchar_t *condition_label(bool poisoned,bool danger);
enum class MapLabel { Item, Save, Storage, Change, Zoom };
const wchar_t *map_label(MapLabel label);
struct Image {
    std::vector<uint8_t> bytes;
    uint32_t width = 0, height = 0;
    ImageKind kind = ImageKind::Original;
    TexturePixels view() const { return {width,height,bytes.data(),bytes.size()}; }
};
bool embedded_png(unsigned char *data,unsigned size,Image &out,unsigned width,unsigned height);
bool atlas(const char *group, TexturePixels &source, Image &storage);
bool publish_inventory(QuadRenderer &renderer, const TexturePixels *images, unsigned count);
bool weapon_sheet(bool alternate,Image &out);
bool battle_cards(Image &out);
bool travel_banners(Image &out);
bool battle_desk(Image &out);
bool battle_dossier(unsigned profile,bool racing,Image &out);
bool battle_result(unsigned profile,bool racing,Image &out);
bool axe_icon(Image &out);
struct AxeMesh { float nodes[110][3]; uint16_t triangles[216][3]; };
const AxeMesh *axe_mesh();
bool manual_plate(unsigned page,Image &out);
bool travel_view(unsigned stage,unsigned room,unsigned variant,unsigned position,Image &out);
bool battle_background(const TexturePixels &source,Image &storage);
bool wallpaper(const char *group, const TexturePixels *pair, Image &storage);
bool startup_brand(Image &out);
bool startup_background(const TexturePixels &source, Image &out);
bool startup(const TexturePixels &source, Image &out);
bool title(QuadRenderer &renderer, const TexturePixels &source, std::vector<uint8_t> &voice);
bool release_title(QuadRenderer &renderer);
}
