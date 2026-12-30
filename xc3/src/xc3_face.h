// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace xc3::face {

// Only continuous expression tracks. Visibility, material and costume switches
// can share the same controller. Names come from the loaded model.
inline bool expression(const char* name) {
    return std::strncmp(name, "mouth_", 6) == 0 || std::strncmp(name, "lash_", 5) == 0 ||
           std::strncmp(name, "brow_", 5) == 0;
}

// Bits 0 and 1 mark ordinary and overriding samples. An override wins.
// Bits 2 and 3 change the lock on a channel and must only be consumed once.
inline bool paired(uint8_t current, uint8_t next, bool locked) {
    if (!current || current > 3 || next > 3) return false;
    if (current & 2) return (next & 2) != 0;
    return !locked && next == 1;
}

}  // namespace xc3::face
