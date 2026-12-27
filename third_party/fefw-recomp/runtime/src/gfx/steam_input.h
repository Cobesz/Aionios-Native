// SPDX-License-Identifier: GPL-3.0-or-later
// Steam Input detection helpers (Linux): Steam launches games with its virtual gamepad metadata and SDL can be told to
// expose the Steam Virtual Gamepad instead of the physical controller. Pure functions; platform.cpp uses them and the
// tests cover the environment/vendor decisions without needing Steam or a controller.
#pragma once

#include <cstdint>
#include <cstring>

namespace nxrt::steam_input {

// Valve's Steam Virtual Gamepad (XInput slot), the uinput device Steam Input drives for every managed controller.
constexpr std::uint16_t kValveVendor = 0x28de;
constexpr std::uint16_t kVirtualGamepadProduct = 0x11ff;

inline bool is_virtual_gamepad(std::uint16_t vendor, std::uint16_t product) {
    return vendor == kValveVendor && product == kVirtualGamepadProduct;
}

// True when Steam launched this process. Steam's launch wrapper sets SteamAppId; Steam Input launches also carry
// SteamVirtualGamepadInfo (and older/newer wrappers set SteamGameId / SteamClientLaunch). Outside Steam these are unset.
inline bool launched_by_steam(const char* client_launch, const char* app_id, const char* game_id,
                              const char* virtual_gamepad_info) {
    auto meaningful = [](const char* value) {
        return value && *value && std::strcmp(value, "0") != 0;
    };
    if (client_launch && std::strcmp(client_launch, "1") == 0) return true;
    return meaningful(app_id) || meaningful(game_id) || meaningful(virtual_gamepad_info);
}

}  // namespace nxrt::steam_input
