// SPDX-License-Identifier: GPL-3.0-or-later
// FSR 3.1 host Lanczos2 LUT weights (third_party/amd_ffx_framegen_sdk/linux/ffx_lanczos.h): the host table must match
// the shader's reference Lanczos2, including its negative lobes; unqualified abs(float) turns it into a step filter.
#include <cmath>

#include "test_framework.h"
#include "../third_party/amd_ffx_framegen_sdk/linux/ffx_lanczos.h"

NXTEST_GROUP(ffx_lanczos)

namespace {
double ref_lanczos2(double x) {
    x = std::fabs(x);
    if (x < 1e-6) return 1.0;
    const double pi = 3.14159;
    return (std::sin(pi * x) / (pi * x)) * (std::sin(0.5 * pi * x) / (0.5 * pi * x));
}
}  // namespace

NXTEST(ffx_lanczos_weight_matches_reference_shape) {
    using nxrt::ffx::lanczos2_weight;
    CHECK(std::fabs(lanczos2_weight(0.0f) - 1.0f) < 1e-6f);
    // Old bug: abs(0.5f) == 0 made this 1.0 (step table).
    CHECK(std::fabs(lanczos2_weight(0.5f) - 0.57316f) < 0.01f);
    CHECK(lanczos2_weight(0.5f) < 0.99f);
    // Negative lobe between 1 and 2; integer abs returned 0 here too.
    CHECK(lanczos2_weight(1.5f) < -0.05f);
    CHECK(std::fabs(lanczos2_weight(1.5f) - static_cast<float>(ref_lanczos2(1.5))) < 0.005f);
    CHECK(std::fabs(lanczos2_weight(2.0f)) < 1e-4f);
}

NXTEST(ffx_lanczos_lut_table_matches_reference) {
    using nxrt::ffx::lanczos2_weight;
    for (int i = 0; i < 128; ++i) {
        const float x = 2.0f * static_cast<float>(i) / 127.0f;
        const double want = ref_lanczos2(x);
        const double got = lanczos2_weight(x);
        CHECK(std::fabs(got - want) < 2e-3);
        if (i > 1 && i < 64) CHECK(got > 0.0f && got < 1.0f);
        if (i > 64 && i < 126) CHECK(got < 0.0f);
    }
}
