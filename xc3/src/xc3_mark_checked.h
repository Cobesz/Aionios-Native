// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace xc3::mark_checked {
void install(uint64_t main_base);

constexpr uint32_t kAction = 0x28dee37e;
constexpr uint8_t kMark = 50;
constexpr unsigned kR3 = 20, kZR = 19, kPadStride = 43, kTipStride = 0x40, kTipCount = 340;

inline uint32_t word(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

// The Items row is the reference for the button and action. Preserve mod bindings.
inline bool bind_button(const uint8_t* items, const uint8_t* action, uint8_t* target, uint32_t key, unsigned button = kZR) {
    if (button != kZR && button != kR3) return false;
    if (word(items) != 0x22186c0e || items[kZR] != kMark || word(action + 4) != kAction || word(target) != key) return false;
    if (!target[button]) target[button] = kMark;
    return target[button] == kMark;
}

// The shared Class/Hero listener sees both bindings on each press. Let the original
// listener decline inactive rows so the current page can still handle its own button.
inline bool matches_picker(unsigned row, unsigned active, unsigned mode) {
    return row == active && ((row == 12 && mode == 1) || (row == 69 && mode == 2));
}

inline bool valid_list(uint64_t begin, uint64_t end, unsigned stride, unsigned limit) {
    return begin && end > begin && stride && (end - begin) % stride == 0 && (end - begin) / stride <= limit;
}

// The menu installs this update callback for the duration of Quick Save. Its completion
// flag at 0xfebf8 stays set until the menu resets and only disables another Quick Save.
constexpr uint64_t kQuickSaveUpdate = 0xabcae0;
inline bool main_ready(uint64_t update_offset, bool blocked, uint32_t dialog, uint32_t destination) {
    return update_offset != kQuickSaveUpdate && !blocked && !dialog && destination == UINT32_MAX;
}

// Match the Tips badge's expansion pass check before testing story flags.
inline bool tip_available(unsigned id, unsigned content) {
    if (id < 207 || id > 320) return true;
    return content >= 4 || (content == 3 && id <= 237) || (content == 2 && id <= 219);
}

// Quest IDs start at bit 31 + ID. The next group of flags starts at bit 845.
template<class Unread, class Mark>
unsigned check_quest_rows(const uint8_t* entries, uint64_t count, Unread unread, Mark mark) {
    if (count > 1000) return 0;
    unsigned changed = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint16_t id;
        std::memcpy(&id, entries + 2 * i, sizeof id);
        if (!id || id >= 814 || !unread(id)) continue;
        mark(id);
        ++changed;
    }
    return changed;
}

// The gem grid is grouped by role, so use the family's ID in each row, not its position.
// Like moving the cursor, require a positive crafted item ID before acknowledging a gem.
constexpr unsigned kGemCount = 20, kGemStride = 20;
template<class Read, class Mark>
unsigned check_gem_rows(const uint8_t* entries, Read read, Mark mark) {
    unsigned changed = 0;
    for (unsigned i = 0; i < kGemCount; ++i) {
        const auto* row = entries + i * kGemStride;
        uint16_t id;
        std::memcpy(&id, row + 16, sizeof id);
        if (int32_t(word(row + 8)) <= 0 || !id || id > kGemCount || read(id)) continue;
        mark(id);
        ++changed;
    }
    return changed;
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
