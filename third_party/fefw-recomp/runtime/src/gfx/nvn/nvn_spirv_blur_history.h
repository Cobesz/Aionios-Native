// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace nxrt::nvn {
// The depth-of-field pass rejects history near the four edges using the previous
// frame's projected position. A binary cutoff exposes a moving seam when the
// interior accumulates several frames. Fade over the existing margin instead.
// Require all four directional tests and their motion weights in the same shader.
inline bool fade_blur_edges(std::vector<uint32_t>& words, uint32_t f32, uint32_t glsl, size_t first_function,
                            const std::map<uint32_t, uint32_t>& constants) {
    constexpr uint32_t less = 184, greater = 186, select = 169, negate = 127, ext = 12, mul = 133;
    constexpr uint32_t fma = 50, clamp = 43, nclamp = 81, smoothstep = 49;
    constexpr uint32_t one = 0x3f800000, vertical = 0x3f59999a, horizontal = 0x3f733333;
    auto bits = [&](uint32_t id) {
        auto it = constants.find(id);
        return it == constants.end() ? UINT32_MAX : it->second;
    };
    struct Edge {
        size_t at = 0, weight = 0;
        uint32_t coordinate = 0, limit = 0;
    };
    std::array<Edge, 4> edges{};
    std::map<uint32_t, size_t> weights;
    uint32_t full = 0, sum = 0;
    bool scaled = false;
    for (size_t i = first_function; i < words.size(); i += words[i] >> 16) {
        const auto* w = &words[i];
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        if ((op == less || op == greater) && len == 5 && i + 11 <= words.size()) {
            const uint32_t threshold = bits(w[4]), magnitude = threshold & 0x7fffffff;
            if ((magnitude != vertical && magnitude != horizontal) || (threshold >> 31) != (op == less)) continue;
            const auto* s = w + 5;
            if (s[0] != ((6u << 16) | select) || s[1] != f32 || s[3] != w[2] ||
                bits(s[4]) != one || bits(s[5]) != 0) return false;
            auto& edge = edges[(magnitude == horizontal ? 2 : 0) + (op == less)];
            if (edge.at) return false;
            edge = {i + 5, 0, w[3], w[4]};
            full = s[4];
        } else if (op == ext && len == 8 && w[1] == f32 && w[3] == glsl && (w[4] == clamp || w[4] == nclamp) &&
                   bits(w[6]) == 0 && bits(w[7]) == one) {
            weights[w[2]] = i;
        } else if ((op == mul && len == 5) || (op == ext && len == 8 && w[3] == glsl && w[4] == fma)) {
            const auto* args = w + (op == mul ? 3 : 5);
            if (op == ext && sum && args[0] == sum && bits(args[1]) == 0x42c80000u) scaled = true;  // 100
            for (auto& edge : edges) {
                if (!edge.at || words[edge.at + 2] != args[0]) continue;
                if (edge.weight || !weights.count(args[1])) return false;
                if (op == mul ? sum != 0 : !sum || args[2] != sum) return false;
                edge.weight = weights.at(args[1]);
                sum = w[2];
                scaled = false;
            }
        }
    }
    if (!scaled) return false;
    for (const auto& edge : edges) if (!edge.weight) return false;

    // Motion is multiplied by 100 before saturation. Cap it first so fast pans
    // still get the entire transition. At the viewport boundary the original
    // saturated contribution is unchanged, including for subpixel motion.
    const uint32_t cap = words[3]++;
    for (const auto& edge : edges) words[edge.weight + 7] = cap;
    for (size_t i = 1; i < edges.size(); i += 2) edges[i].limit = edges[i - 1].limit;
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.at > b.at; });
    for (const auto& edge : edges) {
        const uint32_t result = words[edge.at + 2];
        uint32_t x = edge.coordinate;
        const bool negative = (words[edge.at - 5] & 0xffff) == less;
        if (negative) x = words[3]++;
        auto pos = words.erase(words.begin() + edge.at, words.begin() + edge.at + 6);
        pos = words.insert(pos, {(8u << 16) | ext, f32, result, glsl, smoothstep, edge.limit, full, x});
        if (negative) words.insert(pos, {(4u << 16) | negate, f32, x, edge.coordinate});
    }
    words.insert(words.begin() + first_function, {(4u << 16) | 43, f32, cap, 0x3c23d70au});  // 0.01
    return true;
}

// [nvn] blur_history: the first pass of Xenoblade Chronicles 3's depth of field makes the half-size picture that is then blurred. For every
// pixel it takes the darkest of four points of the scene, which the game shifts by a part of a pixel each frame, and mixes the result with
// the previous frame's:
//     weight of the new frame = 1 / (difference * 20 + 1)
// so only a large difference is held back. On rock in shade the four points find a dark crack in one frame and miss it in the next: a step
// too small for that formula and, spread by the blur, a spot that flickers. With `frames` in place of the 1 the new frame never weighs more
// than 1 / frames. The margin fades during motion. The shader still holds the old picture within the range of the pixels around, and drops it where the
// view has moved off the screen, another depth has come up, or the scene was cut.
// Only a fragment shader with exactly that division is changed (2 of 28,869 tested). True if the words were changed.
inline bool blur_history(std::vector<uint32_t>& words, float frames) {
    enum : uint32_t { OpExtInstImportOp = 11, OpExtInstOp = 12, OpEntryPointOp = 15, OpTypeFloatOp = 22, OpConstantOp = 43, OpFunctionOp = 54,
                      OpFDivOp = 136, ModelFragment = 4, GlslFAbs = 4, GlslFma = 50, kOne = 0x3f800000u, kTwenty = 0x41a00000u };
    const std::vector<uint32_t>& in = words;
    if (in.size() < 5 || in[0] != 0x07230203u) return false;
    bool fragment = false;
    uint32_t f32 = 0, glsl = 0;
    size_t first_function_at = 0, hit = 0, divisions = 0;
    std::map<uint32_t, uint32_t> value;         // float constants
    std::map<uint32_t, size_t> sums;            // |x| * 20 + 1, by result
    std::map<uint32_t, bool> absolute;
    auto is = [&](uint32_t id, uint32_t v) { const auto c = value.find(id); return c != value.end() && c->second == v; };
    for (size_t i = 5; i < in.size();) {
        const uint32_t len = in[i] >> 16, op = in[i] & 0xffffu;
        if (!len || len > in.size() - i) return false;
        const uint32_t* w = &in[i];
        if (op == OpEntryPointOp && len >= 3) fragment = w[1] == ModelFragment;
        else if (op == OpExtInstImportOp && len >= 6 && std::memcmp(w + 2, "GLSL.std.450", 13) == 0) glsl = w[1];
        else if (op == OpTypeFloatOp && len >= 3 && w[2] == 32) f32 = w[1];
        else if (op == OpConstantOp && len == 4 && f32 && w[1] == f32) value[w[2]] = w[3];
        else if (op == OpFunctionOp && !first_function_at) first_function_at = i;
        else if (op == OpExtInstOp && len == 6 && w[3] == glsl && w[4] == GlslFAbs) absolute[w[2]] = true;
        else if (op == OpExtInstOp && len == 8 && w[3] == glsl && w[4] == GlslFma && absolute.count(w[5]) && is(w[6], kTwenty) && is(w[7], kOne)) sums[w[2]] = i;
        else if (op == OpFDivOp && len == 5 && is(w[3], kOne) && sums.count(w[4])) { hit = sums[w[4]]; ++divisions; }
        i += len;
    }
    if (!fragment || divisions != 1 || !first_function_at) return false;
    const uint32_t id = in[3];
    uint32_t bits;
    std::memcpy(&bits, &frames, sizeof bits);
    words[hit + 7] = id;
    words[3] = id + 1;
    words.insert(words.begin() + static_cast<std::ptrdiff_t>(first_function_at), {(4u << 16) | OpConstantOp, f32, id, bits});
    fade_blur_edges(words, f32, glsl, first_function_at, value);
    return true;
}
}  // namespace nxrt::nvn
