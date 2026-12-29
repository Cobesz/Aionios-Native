// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace xc3::mark_checked {
void install(uint64_t main_base);

constexpr uint32_t kAction = 0x28dee37e;
constexpr uint8_t kMark = 50;
constexpr unsigned kZR = 19, kPadStride = 43, kTipStride = 0x40, kTipCount = 340;

inline uint32_t word(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

// The Items row is the reference for the button and action. Preserve mod bindings.
inline bool bind_zr(const uint8_t* items, const uint8_t* action, uint8_t* target, uint32_t key) {
    if (word(items) != 0x22186c0e || items[kZR] != kMark || word(action + 4) != kAction || word(target) != key) return false;
    if (!target[kZR]) target[kZR] = kMark;
    return target[kZR] == kMark;
}

// The page builds one array across all tabs, leaving a zero ID for every locked or unavailable tip.
// Accept only IDs matching their one-based row. State 2 is checked, higher values are left alone.
template<class State, class Mark>
unsigned check_tips(const uint8_t* entries, State state, Mark mark) {
    unsigned changed = 0;
    for (unsigned id = 1; id <= kTipCount; ++id) {
        if (word(entries + (id - 1) * kTipStride) != id || state(id) >= 2) continue;
        mark(id);
        ++changed;
    }
    return changed;
}

// Same eligibility as the Training Drills badge. These flags are independent of drill completion.
template<class Known, class Read, class Mark>
unsigned check_drills(Known known, Read read, Mark mark) {
    unsigned changed = 0;
    for (unsigned i = 0; i < 50; ++i) {
        if (!known(i) || read(i)) continue;
        mark(i);
        ++changed;
    }
    return changed;
}
}  // namespace xc3::mark_checked
