// SPDX-License-Identifier: GPL-3.0-or-later
// The G-buffer camera block: both XC3's row-major layout and the older column-major layout parse to the same camera.
#include <cmath>
#include <cstring>
#include "../src/gfx/extras/temporal_camera.h"
#include "test_framework.h"

NXTEST_GROUP(temporal_camera)

namespace {
using namespace nxrt::extras;

void put(std::uint32_t* w, int i, float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof u);
    w[i] = u;
}
void put32(std::uint32_t* w, int i, std::uint32_t u) { w[i] = u; }
bool near(double a, double b, double tol = 1e-4) { return std::fabs(a - b) <= tol; }
}  // namespace

NXTEST(temporal_camera_parses_xc3_layout) {
    std::uint32_t w[168] = {};
    // view (row-major 3x4 at floats 0..11): identity rotation, camera at the origin
    const float view[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (int i = 0; i < 12; ++i) put(w, i, view[i]);
    // projection (row-major 4x4 at floats 12..27)
    const float proj[16] = {1.5f, 0, 0.0003f, 0, 0, 2.0f, 0.0004f, 0, 0, 0, -1.00001f, -0.2f, 0, 0, -1.0f, 0};
    for (int i = 0; i < 16; ++i) put(w, 12 + i, proj[i]);
    Camera c;
    CHECK(parse_temporal_camera(w, 168, c));
    CHECK(c.xc3_layout);
    CHECK(near(c.pos[0], 0.0, 1e-4));
    CHECK(near(c.pos[1], 0.0, 1e-4));
    CHECK(near(c.pos[2], 0.0, 1e-4));
    CHECK(near(c.right[0], 1.0, 1e-4));
    CHECK(near(c.up[1], 1.0, 1e-4));
    CHECK(near(c.fwd[2], -1.0, 1e-4));
    CHECK(near(c.zsgn, -1.0, 1e-6));
    CHECK(near(c.jit[0], -0.0003, 1e-5));
    CHECK(near(c.jit[1], -0.0004, 1e-5));
    // near/far from the same projection formula temporal_current_camera uses
    const double a32 = std::fabs(c.p32);
    auto dist_at = [&](double z) {
        const double den = z * a32 - c.p22 * c.zsgn;
        return std::fabs(den) > 1e-12 ? c.p23 / den : 1e9;
    };
    CHECK(near(dist_at(0.0), 0.2, 1e-3));
    CHECK(dist_at(1.0) > 10000.0 && dist_at(1.0) < 40000.0);   // float rounding of the tiny z term
}

NXTEST(temporal_camera_parses_older_column_major_layout) {
    std::uint32_t w[168] = {};
    // view at floats 52..67, column-major identity
    put32(w, 52 + 0 * 4 + 0, 0x3f800000u);
    put32(w, 52 + 1 * 4 + 1, 0x3f800000u);
    put32(w, 52 + 2 * 4 + 2, 0x3f800000u);
    put32(w, 52 + 3 * 4 + 3, 0x3f800000u);
    // view-projection at 0..15, column-major: same projection as above (at(r,c) = w[c*4+r])
    const float proj[4][4] = {{1.5f, 0, 0.0003f, 0}, {0, 2.0f, 0.0004f, 0}, {0, 0, -1.00001f, -0.2f}, {0, 0, -1.0f, 0}};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) put(w, c * 4 + r, proj[r][c]);
    Camera c;
    CHECK(parse_temporal_camera(w, 168, c));
    CHECK(!c.xc3_layout);
    CHECK(near(c.right[0], 1.0, 1e-4));
    CHECK(near(c.up[1], 1.0, 1e-4));
    CHECK(near(c.fwd[2], -1.0, 1e-4));
    CHECK(near(c.jit[0], -0.0003, 1e-5));
}

NXTEST(temporal_camera_rejects_zeros) {
    std::uint32_t w[168] = {};
    Camera c;
    CHECK(!parse_temporal_camera(w, 168, c));
    CHECK(!parse_temporal_camera(w, 16, c));
}
