// SPDX-License-Identifier: GPL-3.0-or-later
// The machine the runtime runs on, where it changes a default (src/host_device.cpp).
#pragma once
#include <string>

namespace nxrt {

enum class HostDevice {
    Desktop,
    Handheld,      // Steam Deck, Legion Go S, or [host] handheld = on
    SteamMachine,  // Valve's Steam Machine (SMBIOS product "Fremont")
};

// Pure decision from the SMBIOS strings and Steam's SteamDeck=1 flag (tests and src/host_device.cpp).
HostDevice host_device_from_smbios(const std::string& product, const std::string& family, bool steam_deck_env);

// Cached detection of this machine. Sources: SteamDeck=1 or the board's SMBIOS product/family (Steam Deck LCD/OLED
// "Jupiter"/"Galileo", Steam Machine "Fremont", Legion Go S family), read from the registry on Windows (Wine fills it
// too) or /sys/class/dmi/id on native Linux. [host] handheld = auto | on | off overrides it.
HostDevice host_kind();
// A gaming handheld played with its own controls: a Steam Deck or a Legion Go S under SteamOS/Proton or Windows.
// What it changes: [display] render_scale auto renders at the window's size instead of at least 1920x1080 (a handheld's
// GPU), and [prompts] style auto keeps controller prompts when the trackpad, touchscreen or on-screen keyboard send
// mouse or keyboard input.
bool host_is_handheld();
// A Steam Machine: detected for logs and preset-facing host logic (the setup engine seeds its graphics preset).
bool host_is_steam_machine();

}  // namespace nxrt
