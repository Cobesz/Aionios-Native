// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <vector>

namespace nxrt::extras {

// The RX 6600 trace in #52 reuses common sizes after gaps of up to 47 s.
// Keep three recent sizes even across a pause. Rebuilding loses history
// and can stall rendering for hundreds of milliseconds on that card.
template<class Slot>
auto take_idle_ffx(std::vector<Slot>& slots, std::chrono::steady_clock::time_point now) -> decltype(Slot::ctx) {
    if (slots.size() <= 3) return {};
    const auto [oldest, newest] = std::minmax_element(slots.begin(), slots.end(),
        [](const Slot& a, const Slot& b) { return a.used < b.used; });
    if (oldest->used == newest->used || now - oldest->used < std::chrono::seconds(60)) return {};
    const auto ctx = oldest->ctx;
    slots.erase(oldest);
    return ctx;
}

}  // namespace nxrt::extras
