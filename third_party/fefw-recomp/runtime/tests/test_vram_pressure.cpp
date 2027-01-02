// SPDX-License-Identifier: GPL-3.0-or-later
// Pool-copy VRAM pressure fallback (src/gfx/nvn/nvn_idle_copies.h): an 8 GiB card must leave room for render targets
// and upscaler contexts instead of keeping 1.5-2 GiB of device-local pool copies until the GPU spills to shared memory.
#include <cstdint>

#include "../src/gfx/nvn/nvn_idle_copies.h"
#include "test_framework.h"

NXTEST_GROUP(vram_pressure)

using nxrt::nvn::effective_mirror_cap;
using nxrt::nvn::kPressureCopyCap;
using nxrt::nvn::vram_pressure_needed;

namespace {
constexpr uint64_t MiB = 1ull << 20;
}

NXTEST(pressure_caps_copies_at_512_mib) {
    CHECK_EQ(kPressureCopyCap, 512 * MiB);
    CHECK_EQ(effective_mirror_cap(2044 * MiB, false), 2044 * MiB);
    CHECK_EQ(effective_mirror_cap(2044 * MiB, true), 512 * MiB);
    CHECK_EQ(effective_mirror_cap(256 * MiB, true), 256 * MiB);   // an explicit smaller cap is not raised
    CHECK_EQ(effective_mirror_cap(0, true), 0ull);
}

NXTEST(pressure_triggers_before_the_card_is_actually_full) {
    // 8 GiB card: 8176 MiB allowed, reserve 510 MiB. 7600 MiB used is still below the budget but already within it.
    CHECK(!vram_pressure_needed(7000, 8176, 8176));
    CHECK(!vram_pressure_needed(7600, 8176, 8176));
    CHECK(vram_pressure_needed(7666, 8176, 8176));
    CHECK(vram_pressure_needed(8176, 8176, 8176));
    CHECK(vram_pressure_needed(8392, 8176, 8176));
    // No driver budget: never trigger.
    CHECK(!vram_pressure_needed(7000, 0, 0));
    // A larger card has more headroom: the same 7600 MiB is harmless on 16 GiB.
    CHECK(!vram_pressure_needed(7600, 14384, 16304));
    CHECK(vram_pressure_needed(13400, 14384, 16304));
}
