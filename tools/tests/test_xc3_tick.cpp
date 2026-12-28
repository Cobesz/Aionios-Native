// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../xc3/src/xc3_tick.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

int main() {
    using xc3::tick_elapsed;
    constexpr float step = 1.0f / 30;
    // Both halves of a jitter pair feed exactly one tick after the game's
    // ordinary upper clamp. The elapsed time used elsewhere is untouched.
    for (float jitter : {0.0007f, 0.002f, 0.005f, 0.009f, 0.0167f}) {
        assert(tick_elapsed(step - jitter, step, 30) == step);
        assert(std::min(step, tick_elapsed(step + jitter, step, 30)) == step);
    }
    for (float t : {-1.0f, 0.0f, 0.01f, 0.0166f, step, 0.1f, 1.5f})
        assert(tick_elapsed(t, step, 30) == t);
    for (double rate : {0.0, 24.0, 29.97, 31.0, 40.0, 59.97, 60.0, 120.0, 144.0})
        assert(tick_elapsed(0.032f, step, rate) == 0.032f);
    assert(tick_elapsed(0.032f, 0.02f, 30) == 0.032f);
    assert(std::isnan(tick_elapsed(std::numeric_limits<float>::quiet_NaN(), step, 30)));
}
