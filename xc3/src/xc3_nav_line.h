// SPDX-License-Identifier: GPL-3.0-or-later
// When the line on the ground that leads to an objective must not be drawn between two updates (xc3_nav_line.cpp).
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace xc3::nav_line {
constexpr int kFewest = 3, kMost = 256;   // points of a line
constexpr float kFarthestGap = 4.0f;      // metres between two neighbours (the game places them 2 m apart)
constexpr float kMoved = 0.5f;            // a point that moves this far within one update (1/30 s) is another point

struct State {                 // one update of a model's hand-placed bones
    const float* pos;          // four floats a bone
    const float* rot;          // a quaternion a bone
    const float* scale;        // four floats a bone
    const int16_t* placed;     // 1: placed by the game, below 0: not used
};

inline float gap(const float* a, const float* b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

// How many points the line has, 0 when the model is no such line: bones placed one after the other from the first, none
// of them turned or scaled, each a short way from the last. A character's or an object's bones are turned.
inline int points(const State& s, int bones) {
    if (bones < kFewest || bones > kMost) return 0;
    int n = 0;
    for (; n < bones && s.placed[n] == 1; ++n) {
        const float *r = s.rot + 4 * n, *k = s.scale + 4 * n;
        if (r[0] != 0.0f || r[1] != 0.0f || r[2] != 0.0f || r[3] != 1.0f) return 0;
        if (k[0] != 1.0f || k[1] != 1.0f || k[2] != 1.0f) return 0;
        if (n && !(gap(s.pos + 4 * n, s.pos + 4 * (n - 1)) <= kFarthestGap)) return 0;
    }
    if (n < kFewest) return 0;
    for (int i = n; i < bones; ++i)
        if (s.placed[i] >= 0) return 0;
    return n;
}

// The points are paired by their number, so once the first one is passed and taken off, each is paired with its neighbour.
inline bool other_points(const State& older, const State& newer, int bones) {
    const int a = points(older, bones);
    if (!a) return false;
    const int b = points(newer, bones);
    if (!b) return false;
    if (a != b) return true;
    for (int i = 0; i < a; ++i)
        if (gap(older.pos + 4 * i, newer.pos + 4 * i) > kMoved) return true;
    return false;
}
}  // namespace xc3::nav_line
