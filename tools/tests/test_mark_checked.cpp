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
    auto bind = [&] { return bind_button(items, action, target, 123); };
    assert(!bind() && target[kZR] == 0);
    items[kZR] = kMark;
    target[kZR] = 9;
    assert(!bind() && target[kZR] == 9);
    target[kZR] = 0;
    put(action + 4, 321);
    assert(!bind() && target[kZR] == 0);
    put(action + 4, kAction);
    assert(!bind_button(items, action, target, 124) && target[kZR] == 0);
    assert(bind() && bind() && target[kZR] == kMark);
    for (unsigned i = 4; i < kPadStride; ++i) assert(i == kZR || target[i] == 0);

    target[kZR] = 23;  // Display Class Info
    target[kR3] = 42;
    assert(!bind_button(items, action, target, 123, kR3) && target[kR3] == 42);
    target[kR3] = 0;
    assert(!bind_button(items, action, target, 123, kPadStride));
    assert(bind_button(items, action, target, 123, kR3));
    assert(target[kR3] == kMark && target[kZR] == 23);

    // The same idle callback is restored after saving, even while Quick Save stays disabled.
    constexpr uint64_t idle = 0xabcad0;
    assert(main_ready(idle, false, 0, UINT32_MAX));
    assert(!main_ready(kQuickSaveUpdate, false, 0, UINT32_MAX));
    assert(!main_ready(idle, true, 0, UINT32_MAX));
    assert(!main_ready(idle, false, 1, UINT32_MAX));
    assert(!main_ready(idle, false, 0, 0));

    assert(tip_available(206, 0) && !tip_available(207, 1));
    assert(tip_available(219, 2) && !tip_available(220, 2));
    assert(tip_available(237, 3) && !tip_available(238, 3));
    assert(tip_available(320, 4) && tip_available(321, 0));

    const uint16_t ids[] = {0, 1, 2, 1, 813, 814, 65535};
    std::array<bool, 814> unread{};
    unread[1] = unread[3] = unread[813] = true;
    auto quests = [&](unsigned count) {
        return check_quest_rows(reinterpret_cast<const uint8_t*>(ids), count,
            [&](unsigned id) { assert(id); return unread.at(id); },
            [&](unsigned id) { assert(id == 1 || id == 813); unread.at(id) = false; });
    };
    assert(quests(1001) == 0 && quests(0) == 0);
    assert(quests(7) == 2 && quests(7) == 0 && unread[3]);

    assert(matches_picker(12, 12, 1) && matches_picker(69, 69, 2));
    assert(!matches_picker(69, 12, 1) && !matches_picker(12, 69, 2));
    assert(!matches_picker(69, 69, 1) && !matches_picker(12, 12, 2));
    assert(!matches_picker(0, 0, 1));

    assert(valid_list(16, 48, 16, 2));
    assert(!valid_list(0, 32, 16, 2) && !valid_list(32, 16, 16, 2));
    assert(!valid_list(16, 16, 16, 2) && !valid_list(16, 47, 16, 2));
    assert(!valid_list(16, 64, 16, 2) && !valid_list(16, 48, 0, 2));

    std::array<uint8_t, kGemCount * kGemStride> grid{};
    std::array<bool, kGemCount + 1> checked{};
    auto gem = [&](unsigned index, unsigned id, int item) {
        put(grid.data() + index * kGemStride + 8, item);
        put(grid.data() + index * kGemStride + 16, id);
    };
    gem(0, 11, 100);
    gem(1, 2, 0);
    gem(2, 3, -1);
    gem(3, 4, 101);
    gem(4, 21, 102);
    gem(5, 0, 103);
    gem(6, 11, 100);
    gem(19, 20, 104);
    checked[4] = true;
    auto gems = [&] {
        return check_gem_rows(grid.data(), [&](unsigned id) { return checked.at(id); },
            [&](unsigned id) { assert(id == 11 || id == 20); checked.at(id) = true; });
    };
    assert(gems() == 2 && gems() == 0);
    assert(!checked[2] && !checked[3] && checked[4]);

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
