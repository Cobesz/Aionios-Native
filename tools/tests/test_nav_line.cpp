// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../xc3/src/xc3_nav_line.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <vector>

using namespace xc3::nav_line;

namespace {
struct Line {
    std::vector<float> pos, rot, scale;
    std::vector<int16_t> placed;
    // A line of `n` points, 2 m apart, the first at `x`, in a model of `bones` bones.
    Line(int n, float x, int bones = 61) : pos(bones * 4), rot(bones * 4), scale(bones * 4, 1.0f), placed(bones, -1) {
        for (int i = 0; i < bones; ++i) rot[4 * i + 3] = 1.0f;
        for (int i = 0; i < n; ++i) { pos[4 * i] = x + 2.0f * i; placed[i] = 1; }
    }
    State state() const { return {pos.data(), rot.data(), scale.data(), placed.data()}; }
};
bool other(const Line& a, const Line& b) { return other_points(a.state(), b.state(), 61); }
}  // namespace

int main() {
    const Line line(17, 0.0f);
    assert(points(line.state(), 61) == 17);
    assert(!other(line, line));
    assert(!other(line, Line(17, 0.2f)));   // the end at the party's feet moves a little
    assert(other(line, Line(16, 2.0f)));    // the first point passed: one fewer
    assert(other(line, Line(17, 2.0f)));    // the first passed, a new one at the far end
    assert(other(line, Line(9, 0.0f)));
    assert(!other(line, Line(0, 0.0f)));    // nothing to take: left to the game
    assert(!other(Line(2, 0.0f), Line(2, 2.0f)));

    Line turned(17, 2.0f);                  // a character: bones that are turned
    turned.rot[4 * 5] = 0.1f;
    assert(points(turned.state(), 61) == 0 && !other(line, turned));
    Line scaled(17, 2.0f);
    scaled.scale[4 * 5 + 1] = 1.5f;
    assert(points(scaled.state(), 61) == 0);
    Line apart(17, 2.0f);                   // neighbours far apart: no line
    apart.pos[4 * 16] += 10.0f;
    assert(points(apart.state(), 61) == 0);
    Line hole(17, 2.0f);
    hole.placed[30] = 1;
    assert(points(hole.state(), 61) == 0);
    std::printf("nav line: PASS\n");
    return 0;
}
