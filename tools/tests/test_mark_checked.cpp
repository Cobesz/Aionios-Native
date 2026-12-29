// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../xc3/src/xc3_mark_checked.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <cassert>
#include <cstdio>

using namespace xc3::mark_checked;

int main() {
    auto put = [](uint8_t* dst, uint32_t v) { std::memcpy(dst, &v, sizeof v); };
    uint8_t items[kPadStride]{}, action[17]{}, target[kPadStride]{};
    put(items, 0x22186c0e);
    put(target, 123);
    put(action + 4, kAction);
    auto bind = [&] { return bind_zr(items, action, target, 123); };
    assert(!bind() && target[kZR] == 0);
    items[kZR] = kMark;
    target[kZR] = 9;
    assert(!bind() && target[kZR] == 9);
    target[kZR] = 0;
    put(action + 4, 321);
    assert(!bind() && target[kZR] == 0);
    put(action + 4, kAction);
    assert(!bind_zr(items, action, target, 124) && target[kZR] == 0);
    assert(bind() && bind() && target[kZR] == kMark);
    for (unsigned i = 4; i < kPadStride; ++i) assert(i == kZR || target[i] == 0);

    std::array<uint8_t, kTipStride * kTipCount> entries{};
    std::array<unsigned, kTipCount + 1> state{};
    for (unsigned id : {1u, 3u, 4u, 203u, 207u, kTipCount}) put(entries.data() + (id - 1) * kTipStride, id);
    put(entries.data() + 4 * kTipStride, 6);  // unexpected ID in slot 5
    state[1] = 1;
    state[3] = 2;
    state[4] = 3;
    auto tips = [&] {
        return check_tips(entries.data(), [&](unsigned id) { return state.at(id); },
            [&](unsigned id) { assert(id == 1 || id == 203 || id == 207 || id == kTipCount); state.at(id) = 2; });
    };
    assert(tips() == 4 && tips() == 0);
    assert(state[2] == 0 && state[4] == 3 && state[5] == 0 && state[6] == 0);

    std::array<bool, 50> read{};
    read[1] = true;
    auto drills = [&] {
        return check_drills([](unsigned i) { return i <= 1 || i == 49; },
            [&](unsigned i) { return read.at(i); },
            [&](unsigned i) { assert(i == 0 || i == 49); read.at(i) = true; });
    };
    assert(drills() == 2 && drills() == 0);
    assert(read[0] && read[1] && !read[2] && read[49]);
    std::puts("Mark All as Checked: passed");
}
