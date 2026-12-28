// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace nxrt {
// True only when the game's archive actually took the extra field actions for this party member.
bool hero_motion_bound(uint32_t number);
}
