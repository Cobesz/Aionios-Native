// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests for the graphics preset table and the nxrt.ini half of applying it (nxrt/graphics_presets.h,
// src/core/graphics_presets.cpp) and for the pure SMBIOS device detection (nxrt/host_device.h).
#include "test_framework.h"

#include "nxrt/config.h"
#include "nxrt/graphics_presets.h"
#include "nxrt/host_device.h"
#include "../src/gfx/play/play_presets.h"
#include "../src/gfx/play/play_types.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

NXTEST_GROUP(graphics_presets)

using namespace nxrt;

namespace {

std::string read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::filesystem::path temp_ini(const char* name) {
    const auto p = std::filesystem::temp_directory_path() / (std::string("nxrt_preset_") + name + ".ini");
    std::error_code ec;
    std::filesystem::remove(p, ec);
    return p;
}

const GraphicsPresetValue* value_of(const GraphicsPreset* p, const char* config, const char* section, const char* key) {
    for (size_t i = 0; p && i < p->count; ++i) {
        const GraphicsPresetValue& v = p->values[i];
        if (std::string(v.config) == config && std::string(v.section) == section && std::string(v.key) == key) return &v;
    }
    return nullptr;
}

}  // namespace

NXTEST(preset_table_values_and_invariants) {
    CHECK(graphics_preset_count() == 6);
    CHECK(graphics_preset_find("custom") == nullptr);
    CHECK(graphics_preset_find("does_not_exist") == nullptr);
    CHECK(graphics_preset_valid("custom"));
    CHECK(graphics_preset_valid("steam_machine"));
    CHECK(!graphics_preset_valid("nope"));
    const GraphicsPreset* deck = graphics_preset_find("steam_deck");
    const GraphicsPreset* machine = graphics_preset_find("steam_machine");
    REQUIRE(deck != nullptr);
    REQUIRE(machine != nullptr);
    CHECK(value_of(deck, "main", "am", "resolution") && std::string(value_of(deck, "main", "am", "resolution")->value) == "1280x720");
    CHECK(value_of(deck, "main", "am", "operation_mode") && std::string(value_of(deck, "main", "am", "operation_mode")->value) == "handheld");
    CHECK(value_of(deck, "main", "xc3", "aspect") && std::string(value_of(deck, "main", "xc3", "aspect")->value) == "16:10");
    CHECK(value_of(deck, "controls", "display", "fps_limit") && std::string(value_of(deck, "controls", "display", "fps_limit")->value) == "30");
    CHECK(value_of(machine, "main", "am", "resolution") == nullptr);
    for (size_t i = 0; i < graphics_preset_count(); ++i) {
        const GraphicsPreset* p = graphics_preset_at(i);
        REQUIRE(p != nullptr);
        CHECK(value_of(p, "main", "dlss", "upscaler") == nullptr);
        CHECK(value_of(p, "main", "dlss", "frame_gen") == nullptr);
        CHECK(value_of(p, "main", "upscale", "frame_generation") == nullptr);
        CHECK(value_of(p, "main", "upscale", "mode") == nullptr);
        if (std::string(p->id) != "steam_deck") CHECK(value_of(p, "main", "am", "resolution") == nullptr);
    }
}

NXTEST(preset_apply_writes_main_values_and_custom_switch) {
    const auto path = temp_ini("apply");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = steam_deck\ngraphics_preset_applied = steam_deck\n[am]\nresolution = 1920x1080\n";
    }
    CHECK(config_load_file(path.string().c_str()));
    CHECK(graphics_preset_current() == "steam_deck");
    const GraphicsPreset* deck = graphics_preset_active();
    REQUIRE(deck != nullptr);
    CHECK(std::string(graphics_preset_active_value("main", "am", "resolution")) == "1280x720");
    CHECK(graphics_preset_apply_main_values(*deck));
    std::string text = read_file(path);
    CHECK(text.find("resolution = 1280x720") != std::string::npos);
    CHECK(text.find("aspect = 16:10") != std::string::npos);
    // Setting a preset-owned key to the preset's value keeps the marker; a different value switches to custom.
    CHECK(!graphics_preset_note_config_value("main", "am", "resolution", "1280x720"));
    CHECK(graphics_preset_current() == "steam_deck");
    CHECK(graphics_preset_note_config_value("main", "am", "resolution", "1920x1080"));
    CHECK(graphics_preset_current() == "custom");
    CHECK(graphics_preset_applied() == "custom");
    CHECK(graphics_preset_active() == nullptr);
    CHECK(config_load_file(path.string().c_str()));
    CHECK(graphics_preset_current() == "custom");
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

NXTEST(host_smbios_detection) {
    CHECK(host_device_from_smbios("Jupiter", "", false) == HostDevice::Handheld);
    CHECK(host_device_from_smbios("Galileo", "", false) == HostDevice::Handheld);
    CHECK(host_device_from_smbios("83N6", "Legion Go S 8APU1", false) == HostDevice::Handheld);
    CHECK(host_device_from_smbios("Fremont (Valve)", "", false) == HostDevice::SteamMachine);
    CHECK(host_device_from_smbios("FREMONT", "", false) == HostDevice::SteamMachine);
    CHECK(host_device_from_smbios("", "", true) == HostDevice::Handheld);
    CHECK(host_device_from_smbios("B650M", "Desktop", false) == HostDevice::Desktop);
}

NXTEST(preset_controls_materialize_and_divergence_switch_custom) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("controls");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = steam_deck\ngraphics_preset_applied = custom\n";
    }
    const std::filesystem::path controls_path = temp_ini("controls_ini");
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    CHECK(s.display.anisotropy == 0);
    CHECK(s.display.fps_cap == -1);
    const bool changed = play::preset_load_reconcile(&s, controls_path.string());
    CHECK(changed);
    CHECK(s.display.anisotropy == 4);
    CHECK(s.display.fps_cap == 30);
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Off);
    CHECK(graphics_preset_applied() == "steam_deck");
    CHECK(read_file(main_path).find("resolution = 1280x720") != std::string::npos);
    // Same marker/applied with every concrete value matching stays on the preset.
    CHECK(!play::preset_load_reconcile(&s, controls_path.string()));
    CHECK(graphics_preset_current() == "steam_deck");
    // Changing a preset-owned controls value afterwards is detected as Custom and keeps the player's value.
    s.display.anisotropy = 16;
    CHECK(!play::preset_load_reconcile(&s, controls_path.string()));
    CHECK(graphics_preset_current() == "custom");
    CHECK(graphics_preset_applied() == "custom");
    CHECK(s.display.anisotropy == 16);
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
    std::filesystem::remove(controls_path, ec);
}

NXTEST(preset_note_controls_switches_to_custom_only_when_value_differs) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("note");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = high\ngraphics_preset_applied = high\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* high = graphics_preset_find("high");
    REQUIRE(high != nullptr);
    CHECK(play::preset_apply_controls_to_settings(*high, &s));
    CHECK(!play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "high");
    s.display.fps_cap = 60;   // high sets no fps limit, so this is not preset-owned
    CHECK(!play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "high");
    s.display.anisotropy = 2;   // high owns anisotropy = 16
    CHECK(play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "custom");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}
