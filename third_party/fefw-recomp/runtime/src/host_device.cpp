// SPDX-License-Identifier: GPL-3.0-or-later
// The machine the runtime runs on (include/nxrt/host_device.h). Based on the Steam Deck detection in tinfoil-chewer's Linux fork
// (tinfoil-chewer/pokopia-recomp-linux 8b150a4), widened to the Legion Go S, Steam Machine and native Linux DMI.
#include "nxrt/host_device.h"

#include "nxrt/config.h"
#include "nxrt/log.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string>

namespace nxrt {

namespace {

std::string lower_trimmed(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    s.erase(0, i);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// An SMBIOS string: /sys/class/dmi/id on native Linux, else HKLM\HARDWARE\DESCRIPTION\System\BIOS (Windows; Wine's
// wineboot fills it from SMBIOS), else the Linux DMI file through Wine's Z: drive (on Windows that path does not exist).
std::string smbios(const char* value, const char* dmi_file) {
#ifdef NXRT_LINUX
    (void)value;
    std::ifstream f(std::string("/sys/class/dmi/id/") + dmi_file);
    std::string s;
    if (f && std::getline(f, s)) return lower_trimmed(s);
    return {};
#else
    char buf[128] = {};
    DWORD n = sizeof buf;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\BIOS", value, RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS)
        return lower_trimmed(buf);
    std::ifstream f(std::string("Z:\\sys\\class\\dmi\\id\\") + dmi_file);
    std::string s;
    if (f && std::getline(f, s)) return lower_trimmed(s);
    return {};
#endif
}

HostDevice detect(std::string* why) {
    const std::string forced = lower_trimmed(config_get_str("host", "handheld", "auto"));
    if (forced == "1" || forced == "on" || forced == "true" || forced == "yes") return *why = "[host] handheld = on", HostDevice::Handheld;
    if (forced == "0" || forced == "off" || forced == "false" || forced == "no") return *why = "[host] handheld = off", HostDevice::Desktop;
    const char* env = std::getenv("SteamDeck");
    const bool deck_env = env && lower_trimmed(env) == "1";
    const std::string product = smbios("SystemProductName", "product_name"), family = smbios("SystemFamily", "product_family");
    const HostDevice kind = host_device_from_smbios(product, family, deck_env);
    if (kind == HostDevice::SteamMachine) {
        *why = "board " + product;
        return kind;
    }
    if (kind == HostDevice::Handheld) {
        *why = deck_env ? "Steam's SteamDeck=1" : "board " + product + " / " + family;
        return kind;
    }
    *why = "not a known handheld or Steam Machine (board '" + product + "' / '" + family + "')";
    return HostDevice::Desktop;
}

}  // namespace

HostDevice host_device_from_smbios(const std::string& product_in, const std::string& family_in, bool steam_deck_env) {
    const std::string product = lower_trimmed(product_in), family = lower_trimmed(family_in);
    if (product.find("fremont") != std::string::npos) return HostDevice::SteamMachine;
    if (steam_deck_env) return HostDevice::Handheld;
    // Steam Deck LCD / OLED. The Go S's product names are SKU codes (83N6, ...), its family names the model: "Legion Go S 8APU1".
    if (product == "jupiter" || product == "galileo" || family.rfind("legion go s", 0) == 0) return HostDevice::Handheld;
    return HostDevice::Desktop;
}

HostDevice host_kind() {
    static const HostDevice kind = [] {
        std::string why;
        const HostDevice k = detect(&why);
        NXLOG_I("host", "device: %s (%s)",
                k == HostDevice::Handheld ? "handheld" : k == HostDevice::SteamMachine ? "steam machine" : "desktop", why.c_str());
        return k;
    }();
    return kind;
}

bool host_is_handheld() { return host_kind() == HostDevice::Handheld; }

bool host_is_steam_machine() { return host_kind() == HostDevice::SteamMachine; }

}  // namespace nxrt
