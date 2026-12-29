// SPDX-License-Identifier: GPL-3.0-or-later
// The scene camera parsed from the G-buffer vertex uniform block (temporal.cpp). Header-only so nxrt_tests can check both
// layouts without a GPU: XC2's column-major view-projection at floats 0..15 and view at 52..67, and XC3's row-major 3x4
// view at 0..11 followed by the row-major 4x4 projection at 12..27.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace nxrt::extras {

// ---- 4x4 matrices, column-major (m[c * 4 + r]), column vectors ------------------------------------------------------------------
struct M4 {
    double m[16] = {};
    double& at(int r, int c) { return m[c * 4 + r]; }
    double at(int r, int c) const { return m[c * 4 + r]; }
};
inline M4 mul(const M4& a, const M4& b) {
    M4 o;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += a.at(r, k) * b.at(k, c);
            o.at(r, c) = s;
        }
    return o;
}
inline bool inverse(const M4& in, M4& out) {   // Gauss-Jordan with partial pivoting
    double a[4][8];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            a[r][c] = in.at(r, c);
            a[r][c + 4] = r == c ? 1.0 : 0.0;
        }
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int r = c + 1; r < 4; ++r) if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (std::fabs(a[p][c]) < 1e-300) return false;
        if (p != c) for (int k = 0; k < 8; ++k) std::swap(a[p][k], a[c][k]);
        const double d = a[c][c];
        for (int k = 0; k < 8; ++k) a[c][k] /= d;
        for (int r = 0; r < 4; ++r) {
            if (r == c) continue;
            const double f = a[r][c];
            if (f != 0.0) for (int k = 0; k < 8; ++k) a[r][k] -= f * a[c][k];
        }
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) out.at(r, c) = a[r][c + 4];
    return true;
}
inline void to_float(const M4& a, float* out) { for (int i = 0; i < 16; ++i) out[i] = static_cast<float>(a.m[i]); }

// The camera of one frame, from the G-buffer vertex shaders' block c3 (see temporal.h).
struct Camera {
    M4 vpj, vpu, view, proj_u;
    double jit[2] = {};          // the projection's jitter in NDC (ndc_jittered = ndc + jit)
    double zsgn = -1;            // sign of the view-space z in front of the camera (-1: right-handed, looking down -z)
    double p22 = 0, p23 = 0, p32 = -1;
    double fwd[3] = {}, pos[3] = {}, right[3] = {}, up[3] = {};
    bool xc3_layout = false;     // view (3x4) then projection (4x4), row-major, at floats 0..27 (XC3) instead of column-major vpj + view at 52..67
};

// Fills the camera from a world-to-clip (vpj) and world-to-view matrix; false when they are not a valid perspective camera.
inline bool temporal_camera_from_matrices(const M4& vpj, const M4& view, Camera& cam) {
    cam.vpj = vpj;
    cam.view = view;
    const M4& v = cam.view;
    // the view matrix: an orthonormal rotation, translation, last row 0 0 0 1
    if (std::fabs(v.at(3, 0)) > 1e-4 || std::fabs(v.at(3, 1)) > 1e-4 || std::fabs(v.at(3, 2)) > 1e-4 || std::fabs(v.at(3, 3) - 1.0) > 1e-4) return false;
    for (int r = 0; r < 3; ++r) {
        double len = 0;
        for (int c = 0; c < 3; ++c) len += v.at(r, c) * v.at(r, c);
        if (std::fabs(len - 1.0) > 0.02) return false;
    }
    M4 vinv;
    if (!inverse(v, vinv)) return false;
    const M4 p = mul(cam.vpj, vinv);
    // a perspective projection: w = +-z, no x / y in w, no cross terms between x and y
    if (std::fabs(std::fabs(p.at(3, 2)) - 1.0) > 0.01 || std::fabs(p.at(3, 0)) > 1e-3 || std::fabs(p.at(3, 1)) > 1e-3 || std::fabs(p.at(3, 3)) > 1e-3) return false;
    if (std::fabs(p.at(0, 1)) > 1e-3 || std::fabs(p.at(1, 0)) > 1e-3 || p.at(0, 0) < 0.05 || std::fabs(p.at(1, 1)) < 0.05) return false;
    cam.p32 = p.at(3, 2);
    cam.zsgn = cam.p32 > 0 ? 1.0 : -1.0;
    cam.jit[0] = p.at(0, 2) / cam.p32;
    cam.jit[1] = p.at(1, 2) / cam.p32;
    cam.p22 = p.at(2, 2);
    cam.p23 = p.at(2, 3);
    cam.vpu = cam.vpj;
    for (int c = 0; c < 4; ++c) {
        cam.vpu.at(0, c) -= cam.jit[0] * cam.vpj.at(3, c);
        cam.vpu.at(1, c) -= cam.jit[1] * cam.vpj.at(3, c);
    }
    cam.proj_u = mul(cam.vpu, vinv);
    for (int i = 0; i < 3; ++i) {
        cam.right[i] = v.at(0, i);
        cam.up[i] = v.at(1, i);
        cam.fwd[i] = cam.zsgn * v.at(2, i);
        cam.pos[i] = vinv.at(i, 3);
    }
    return true;
}

inline bool parse_temporal_camera(const uint32_t* w, size_t n, Camera& cam) {
    if (n < 28) return false;
    const size_t nf = std::min<size_t>(n, 68);
    float f[68];
    std::memcpy(f, w, nf * sizeof(float));
    for (size_t i = 0; i < nf; ++i) if (!std::isfinite(f[i])) return false;
    if (n >= 68) {   // XC2's layout: column-major vpj at 0..15, view at 52..67
        M4 vpj, view;
        for (int i = 0; i < 16; ++i) vpj.m[i] = f[i];
        for (int i = 0; i < 16; ++i) view.m[i] = f[52 + i];
        if (temporal_camera_from_matrices(vpj, view, cam)) {
            cam.xc3_layout = false;
            return true;
        }
    }
    // XC3's layout: row-major world-to-view (3x4) at 0..11, then row-major projection (4x4) at 12..27
    M4 view, proj;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) view.at(r, c) = f[r * 4 + c];
    view.at(3, 3) = 1.0;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) proj.at(r, c) = f[12 + r * 4 + c];
    if (temporal_camera_from_matrices(mul(proj, view), view, cam)) {
        cam.xc3_layout = true;
        return true;
    }
    return false;
}

}  // namespace nxrt::extras
