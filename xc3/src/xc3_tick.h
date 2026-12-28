// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace xc3 {

// The 30 Hz countdown resets on a full step, discarding the overshoot.
// With a matching render cap the short half of a jitter pair otherwise
// misses a tick and the long half can never make it up. One paced picture
// at 30 FPS should advance this countdown by one step. The shortest
// normal frame is the game's own 60 Hz gate with its 0.997 tolerance.
inline float tick_elapsed(float elapsed, float limit, double target) {
    constexpr float step = 1.0f / 30.0f;
    constexpr float gate = (1.0f / 60.0f) * 0.997f;
    if (target == 30.0 && limit == step && elapsed >= gate && elapsed < step) return step;
    return elapsed;
}

}  // namespace xc3
