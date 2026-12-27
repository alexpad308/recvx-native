#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/monitor.h"
#include "platform/pc/modern/app/ui_art.h"
#include "platform/pc/modern/app/ui_text.h"
#include <iterator>
#include <new>
#include <vector>

inline int recvx_native_palette(void *context, const uint32_t *words,
    const uint8_t *known, unsigned count)
{
    if (!context || !words || !known || count != 1024) return -1;
    auto &renderer = *static_cast<recvx::QuadRenderer *>(context);
    return renderer.palette(words, known, count) ? 0 : -1;
}

inline int recvx_native_room_restore(void *context,
    const RecvxModelTexture *const *textures, unsigned count,
    const uint32_t *words, const uint8_t *known, unsigned palette_count)
try {
    if (!context || !textures || !count || count > RECVX_ROOM_GPU_TEXTURE_CAPACITY) return -1;
    std::vector<recvx::TexturePixels> images;
    images.reserve(count);
    for (unsigned index = 0; index < count; ++index) {
        if (!textures[index]) return -1;
        const auto &texture = *textures[index];
        images.push_back({texture.info.width, texture.info.height,
                          texture.rgba, texture.rgba_size, texture.address_mode, texture.info.global_index});
    }
    auto &renderer = *static_cast<recvx::QuadRenderer *>(context);
    return renderer.texture_palette_batch(recvx::QuadRenderer::room_texture_slot, RECVX_ROOM_GPU_TEXTURE_CAPACITY,
        images.data(), count, words, known, palette_count) ? 0 : -1;
} catch (const std::bad_alloc &) {
    return -1;
}

// 排队模型和即时特效共用同一份 RDT 纹理，UINT32_MAX 表示撤销全部借用。
inline int recvx_native_room_model_textures(void *context, uint64_t generation,
    uint32_t stream, const RecvxModelTexture *textures, unsigned count)
try {
    if (!context) return -1;
    auto &renderer = *static_cast<recvx::QuadRenderer *>(context);
    if (stream == UINT32_MAX)
        return !textures && !count && renderer.room_models_retire(generation) ? 0 : -1;
    if (!textures || !count || count > 256u) return -1;
    std::vector<recvx::TexturePixels> images(count);
    for (unsigned i = 0; i < count; ++i)
        images[i] = {textures[i].info.width,textures[i].info.height,textures[i].rgba,textures[i].rgba_size,textures[i].address_mode,textures[i].info.global_index};
    return renderer.room_model_publish(generation, stream, images.data(), count) ? 0 : -1;
} catch (const std::bad_alloc &) {
    return -1;
}

// 正式入口与集成检查共用同一套槽位和上传逻辑。
inline int recvx_native_model_textures(void *context, unsigned group,
    const RecvxModelTexture *const *textures, unsigned count)
try {
    using Renderer = recvx::QuadRenderer;
    if (!context || (count && !textures)) return -1;
    if (group == RECVX_MONITOR_TEXTURE_PLAYER_SWAP) {
        constexpr unsigned body = RECVX_MONITOR_PLAYER_TEXTURE_COUNT;
        static_assert(Renderer::player_texture_capacity == body &&
                      Renderer::weapon_texture_capacity == RECVX_MONITOR_WEAPON_TEXTURE_COUNT &&
                      Renderer::weapon_texture_slot == Renderer::player_texture_slot + body);
        if (count < body || count > body + Renderer::weapon_texture_capacity || !textures[0])
            return -1;
        unsigned used = 0;
        while (used < body && textures[used]) ++used;
        std::vector<recvx::TexturePixels> pair(count);
        for (unsigned i = 0; i < count; ++i) {
            if (i >= used && i < body) {
                if (textures[i]) return -1;
                continue;
            }
            if (!textures[i]) return -1;
            const auto &t = *textures[i];
            pair[i] = {t.info.width, t.info.height, t.rgba, t.rgba_size,
                       t.address_mode, t.info.global_index};
        }
        auto &target = *static_cast<Renderer *>(context);
        return target.player_texture_batch(pair.data(), used, count - body) ? 0 : -1;
    }

    // 顺序对应 Monitor 的组号。终端只发布前三张，第四槽仍然保留。
    struct Range { unsigned first, capacity; };
    static constexpr Range groups[] = {
        {Renderer::player_texture_slot, Renderer::player_texture_capacity},
        {Renderer::weapon_texture_slot, Renderer::weapon_texture_capacity},
        {Renderer::inventory_texture_slot, Renderer::inventory_texture_capacity},
        {Renderer::room_texture_slot, RECVX_ROOM_GPU_TEXTURE_CAPACITY},
        {Renderer::pickup_texture_slot, Renderer::pickup_texture_capacity},
        {Renderer::manual_texture_slot, Renderer::manual_texture_capacity},
        {Renderer::computer_texture_slot, 3u},
        {Renderer::options_texture_slot, Renderer::options_texture_capacity}
    };
    static_assert(std::size(groups) == RECVX_MONITOR_TEXTURE_PLAYER_SWAP);
    if (group >= std::size(groups) || count > groups[group].capacity) return -1;
    const auto &range = groups[group];
    for (unsigned index = 0; index < count; ++index) {
        if (!textures[index]) return -1;
        const auto &texture = *textures[index];
        if (!texture.rgba || !texture.info.width || !texture.info.height ||
            texture.info.width > 16384u || texture.info.height > 16384u ||
            static_cast<uint64_t>(texture.info.width) * texture.info.height * 4u !=
                texture.rgba_size) return -1;
    }
    std::vector<recvx::TexturePixels> images;
    const bool normalize = group == 2 || group == 6;
    std::vector<std::vector<uint8_t>> pixels(normalize ? count : 0u);
    images.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        const auto &t = *textures[i];
        const uint8_t *data = t.rgba;
        if (normalize) {
            // GS 的全不透明值为 128。只转换显示副本，保留调色板和原始像素。
            auto &rgba = pixels[i];
            rgba.assign(data, data + t.rgba_size);
            auto *bytes = rgba.data();
            for (size_t offset = 3; offset < t.rgba_size; offset += 4) {
                const unsigned alpha = (static_cast<unsigned>(bytes[offset]) * 255u + 64u) / 128u;
                bytes[offset] = static_cast<uint8_t>(alpha > 255u ? 255u : alpha);
            }
            data = bytes;
        }
        images.push_back({t.info.width, t.info.height, data, t.rgba_size, t.address_mode,
                          group == 6 ? UINT32_MAX : t.info.global_index});
    }
    auto &renderer = *static_cast<Renderer *>(context);
    if (group == 2)
        return recvx::art::publish_inventory(renderer, images.data(), count) ? 0 : -1;

    const char *art_group = group == 5 ? "file" : group == 6 ? "terminal" :
        group == 7 && count == 3 ? "options" : nullptr;
    std::vector<recvx::art::Image> storage;
    recvx::art::Image wall;
    if(art_group && count) {
        const bool wide=group==7 && recvx::art::wallpaper("options",images.data()+1,wall);
        storage.resize(count);
        for(unsigned i=0;i<count;++i)recvx::art::atlas(art_group,images[i],storage[i]);
        if(wide)images.push_back(wall.view());
    } else if(group==7 && count==2 && recvx::art::wallpaper("ranking",images.data(),wall)) {
        images.push_back(wall.view());
    }
    if (!renderer.texture_batch(range.first, range.capacity, images.data(), static_cast<unsigned>(images.size())))
        return -1;
    if(group==7)renderer.dc_result=count==2 && wall.kind==recvx::art::ImageKind::DcResult;
    if(group==5) {
        auto &record=renderer.manual_art;
        record={};
        if(count) {
            record.language=unsigned(recvx_ui_language());
            record.font_revision=recvx_ui_font_revision();
            for(unsigned i=0;i<count;++i) {
                if(storage[i].kind==recvx::art::ImageKind::Localized)record.localized|=1u<<i;
                if(storage[i].kind==recvx::art::ImageKind::BakedHD)record.baked_hd|=1u<<i;
            }
        }
    }
    return 0;
} catch (const std::bad_alloc &) {
    // C 回调只报告发布失败，不把分配异常带入原版调用栈。
    return -1;
}
