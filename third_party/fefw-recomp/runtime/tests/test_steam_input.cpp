// SPDX-License-Identifier: GPL-3.0-or-later
// Steam Input detection (src/gfx/steam_input.h): the virtual gamepad's vendor/product and the Steam launch environment.
#include "test_framework.h"

#include "../src/gfx/steam_input.h"

NXTEST_GROUP(steam_input)

NXTEST(steam_virtual_gamepad_vid_pid) {
    using namespace nxrt::steam_input;
    CHECK(is_virtual_gamepad(0x28de, 0x11ff));
    CHECK(!is_virtual_gamepad(0x28de, 0x1304));   // Steam Controller Puck (physical Triton controller)
    CHECK(!is_virtual_gamepad(0x045e, 0x11ff));
    CHECK(!is_virtual_gamepad(0, 0));
}

NXTEST(steam_launch_environment) {
    using nxrt::steam_input::launched_by_steam;
    CHECK(!launched_by_steam(nullptr, nullptr, nullptr, nullptr));
    CHECK(!launched_by_steam("", "", "", ""));
    CHECK(!launched_by_steam("0", "0", "0", "0"));
    CHECK(launched_by_steam("1", nullptr, nullptr, nullptr));
    CHECK(launched_by_steam(nullptr, "2706340663", nullptr, nullptr));
    CHECK(launched_by_steam(nullptr, nullptr, "123", nullptr));
    CHECK(launched_by_steam(nullptr, nullptr, nullptr, "/home/user/.local/share/Steam/config/virtualgamepadinfo.txt"));
    CHECK(!launched_by_steam("false", "0", "", nullptr));
}
