// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace xc3 {
// Packed Art header and RangeType byte. Match only party Arts (table 0)
// targeting allies (1) in a circle (6). Keep hostile and single-target
// effects unchanged even when their record has a nonzero radius.
constexpr bool circular_support_art(uint64_t flags, uint8_t range) {
    if (((flags >> 13) & 3) != 0 || (flags >> 60) != 1 || (range & 127) != 6) return false;
    const unsigned kind = (flags >> 19) & 31;
    return kind == 3 || kind == 4 || kind == 7 || kind == 9;
}
}  // namespace xc3
