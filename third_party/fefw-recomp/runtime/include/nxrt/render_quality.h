// SPDX-License-Identifier: GPL-3.0-or-later
// [upscale] render_quality: stored as intent; the scene and output scales are derived from it and the output height at start-up.
#pragma once

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

namespace nxrt {

struct RenderQualityMode {
    const char* key;   // the [upscale] render_quality value
    double share;      // the upscaler's input as a share of the output height; 0: the console's own dynamic resolution
};

inline constexpr RenderQualityMode kRenderQualityModes[] = {
    {"native", 1.0},      {"ultra_quality", 1.0 / 1.3},     {"quality", 2.0 / 3.0}, {"balanced", 0.58},
    {"performance", 0.5}, {"ultra_performance", 1.0 / 3.0}, {"console", 0.0},
};
inline constexpr int kRenderQualityModeCount = static_cast<int>(sizeof kRenderQualityModes / sizeof kRenderQualityModes[0]);

// The mode named `key`, or null (not set / not known).
inline const RenderQualityMode* render_quality_mode(const char* key) {
    if (!key || !*key) return nullptr;
    for (const RenderQualityMode& m : kRenderQualityModes)
        if (std::strcmp(m.key, key) == 0) return &m;
    return nullptr;
}

// The scales a mode implies at output height out_h. False for the console mode (no scaling, no lock).
inline bool render_quality_scales(const RenderQualityMode& m, int out_h, double* scene, double* out) {
    if (m.share <= 0.0 || out_h <= 0) return false;
    *scene = out_h * m.share / 720.0;
    *out = out_h / 1080.0;
    return true;
}

// The output height [am] resolution selects; when it is absent the operation mode's own default (docked 1080p,
// handheld 720p) applies. Keeps the quality scales and the runtime's default resolution in step.
inline int render_quality_output_height(const char* am_resolution, const char* operation_mode) {
    if (am_resolution) {
        const char* x = nullptr;
        for (const char* p = am_resolution; *p; ++p)
            if (*p == 'x' || *p == 'X') { x = p; break; }
        if (x && x[1]) {
            char* end = nullptr;
            const long h = std::strtol(x + 1, &end, 10);
            if (end && *end == '\0' && h >= 720 && h <= 4320) return static_cast<int>(h);
        }
    }
    std::string mode = operation_mode ? operation_mode : "docked";
    size_t a = 0;
    while (a < mode.size() && std::isspace(static_cast<unsigned char>(mode[a]))) ++a;
    size_t b = mode.size();
    while (b > a && std::isspace(static_cast<unsigned char>(mode[b - 1]))) --b;
    mode = mode.substr(a, b - a);
    for (char& ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return mode == "handheld" ? 720 : 1080;
}

}  // namespace nxrt
