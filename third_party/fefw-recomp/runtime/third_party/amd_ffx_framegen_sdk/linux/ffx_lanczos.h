// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side Lanczos2 weights for the FSR 3.1 upscaler's history-sampling LUT (ffx_fsr3upscaler.cpp).
// std::fabs is deliberate: unqualified abs(float) resolves to the C int abs(int) with libstdc++/clang,
// truncating 0 < |x| < 1 to 0 and turning the LUT into a step function instead of Lanczos2.
#pragma once
#include <cmath>

namespace nxrt::ffx {

inline float lanczos2_weight(float value) {
    const float x = std::fabs(value);
    if (x < 1e-6f) return 1.0f;
    const float px = static_cast<float>(3.14159 * x);
    const float hx = static_cast<float>(0.5 * 3.14159 * x);
    return (std::sin(px) / px) * (std::sin(hx) / hx);
}

}  // namespace nxrt::ffx
