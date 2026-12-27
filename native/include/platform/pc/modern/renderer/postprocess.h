#ifndef RECVX_POSTPROCESS_H
#define RECVX_POSTPROCESS_H
#include <cmath>
#include <string>

namespace recvx {
// SDR presentation options only. Gameplay lighting and camera remain source-owned.
struct PostProcessOptions {
    bool enabled = true, movies = true, movie_focus = true;
    float exposure = 0.20f, gamma = 1.03f, contrast = 1.0f, saturation = 1.06f;
    float shadow_lift = 0.025f, highlight_compression = 0.08f;
    float black_point = 0.0f, white_point = 1.0f;
    float shadows = 0.0f, midtones = 0.0f, highlights = 0.0f;
    float vibrance = 0.02f, temperature = 0.0f, tint = 0.0f;
    float red_gain = 1.0f, green_gain = 1.0f, blue_gain = 1.0f;
    float lut_strength = 1.0f;
    float sharpen = 0.0f, sharpen_limit = 0.025f;
    float bloom = 0.0f, bloom_threshold = 0.8f, bloom_radius = 4.0f;
    float vignette = 0.0f, vignette_start = 0.4f, vignette_softness = 0.5f;
    float grain = 0.0f, grain_size = 1.0f, dither = 0.5f;
    float ui_brightness = 1.0f;
    std::wstring lut_path;
};
struct PostParameter {
    const char *name;
    float PostProcessOptions::*member;
    float minimum, maximum;
};
// One range table for INI and renderer callers; no NaN/Inf or silent clamping.
inline constexpr PostParameter post_parameters[] = {
    {"exposure", &PostProcessOptions::exposure, -4, 4},
    {"gamma", &PostProcessOptions::gamma, 0.5f, 2.5f},
    {"contrast", &PostProcessOptions::contrast, 0.5f, 1.5f},
    {"saturation", &PostProcessOptions::saturation, 0, 2},
    {"shadow_lift", &PostProcessOptions::shadow_lift, 0, 0.3f},
    {"highlight_compression", &PostProcessOptions::highlight_compression, 0, 1},
    {"black_point", &PostProcessOptions::black_point, 0, 0.2f},
    {"white_point", &PostProcessOptions::white_point, 0.5f, 1},
    {"shadows", &PostProcessOptions::shadows, -1, 1},
    {"midtones", &PostProcessOptions::midtones, -1, 1},
    {"highlights", &PostProcessOptions::highlights, -1, 1},
    {"vibrance", &PostProcessOptions::vibrance, -1, 1},
    {"temperature", &PostProcessOptions::temperature, -1, 1},
    {"tint", &PostProcessOptions::tint, -1, 1},
    {"red_gain", &PostProcessOptions::red_gain, 0.5f, 1.5f},
    {"green_gain", &PostProcessOptions::green_gain, 0.5f, 1.5f},
    {"blue_gain", &PostProcessOptions::blue_gain, 0.5f, 1.5f},
    {"lut_strength", &PostProcessOptions::lut_strength, 0, 1},
    {"sharpen", &PostProcessOptions::sharpen, -1, 1},
    {"sharpen_limit", &PostProcessOptions::sharpen_limit, 0, 0.2f},
    {"bloom", &PostProcessOptions::bloom, 0, 1},
    {"bloom_threshold", &PostProcessOptions::bloom_threshold, 0.1f, 1},
    {"bloom_radius", &PostProcessOptions::bloom_radius, 1, 16},
    {"vignette", &PostProcessOptions::vignette, 0, 1},
    {"vignette_start", &PostProcessOptions::vignette_start, 0, 0.9f},
    {"vignette_softness", &PostProcessOptions::vignette_softness, 0.05f, 1},
    {"grain", &PostProcessOptions::grain, 0, 0.1f},
    {"grain_size", &PostProcessOptions::grain_size, 1, 4},
    {"dither", &PostProcessOptions::dither, 0, 1},
    {"ui_brightness", &PostProcessOptions::ui_brightness, 0.5f, 1.5f}
};
inline bool valid_postprocess(const PostProcessOptions &p) {
    for (const auto &field : post_parameters) {
        const float value = p.*(field.member);
        if (!std::isfinite(value) || value < field.minimum || value > field.maximum) return false;
    }
    return p.black_point < p.white_point;
}
inline bool postprocess_preset(const std::string &name, PostProcessOptions &p) {
    p = PostProcessOptions{};
    if (name == "balanced") return true;
    if (name == "shadow_clarity") {
        p.saturation=1; p.exposure=0.15f; p.gamma=1.07f; p.shadow_lift=0.06f;
        p.highlight_compression=0.12f; p.sharpen=0.10f; return true;
    }
    if (name != "original" && name != "neutral") return false;
    p.saturation=1; p.exposure=0; p.gamma=1; p.shadow_lift=0; p.highlight_compression=0;
    p.vibrance=0; p.sharpen=0; p.dither=0;
    p.enabled=name != "original";
    return true;
}
enum class TextureFilter { Authored, Nearest, Linear };
}
#endif
