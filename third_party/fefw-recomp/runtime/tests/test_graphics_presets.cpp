// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests for the graphics preset table and the nxrt.ini half of applying it (nxrt/graphics_presets.h,
// src/core/graphics_presets.cpp) and for the pure SMBIOS device detection (nxrt/host_device.h).
#include "test_framework.h"

#include "nxrt/config.h"
#include "nxrt/graphics_presets.h"
#include "nxrt/host_device.h"
#include "nxrt/play.h"
#include "nxrt/render_quality.h"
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
    CHECK(value_of(deck, "main", "gfx", "present_mode") && std::string(value_of(deck, "main", "gfx", "present_mode")->value) == "mailbox");
    CHECK(value_of(deck, "controls", "display", "fps_limit") && std::string(value_of(deck, "controls", "display", "fps_limit")->value) == "30");
    CHECK(value_of(deck, "controls", "latency", "mode") && std::string(value_of(deck, "controls", "latency", "mode")->value) == "auto");
    CHECK(value_of(machine, "main", "am", "resolution") == nullptr);
    CHECK(value_of(machine, "main", "am", "operation_mode") && std::string(value_of(machine, "main", "am", "operation_mode")->value) == "docked");
    CHECK(value_of(machine, "main", "xc3", "aspect") == nullptr);
    CHECK(value_of(machine, "main", "xc3", "hud") == nullptr);
    CHECK(value_of(machine, "main", "gfx", "present_mode") && std::string(value_of(machine, "main", "gfx", "present_mode")->value) == "mailbox");
    CHECK(value_of(machine, "main", "dlss", "upscaler") && std::string(value_of(machine, "main", "dlss", "upscaler")->value) == "fsr");
    CHECK(value_of(machine, "main", "upscale", "render_quality") && std::string(value_of(machine, "main", "upscale", "render_quality")->value) == "quality");
    for (const char* key : {"field_model_distance", "grass_dense_distance", "grass_distance", "pickup_distance", "scenery_distance", "shadow_distance", "shadow_quality"}) {
        const GraphicsPresetValue* v = value_of(machine, "main", "xc3", key);
        CHECK_MSG(v && std::string(v->value) == "1", key);
    }
    CHECK(value_of(machine, "controls", "display", "fps_limit") && std::string(value_of(machine, "controls", "display", "fps_limit")->value) == "60");
    CHECK(value_of(machine, "controls", "latency", "mode") && std::string(value_of(machine, "controls", "latency", "mode")->value) == "auto");
    for (size_t i = 0; i < graphics_preset_count(); ++i) {
        const GraphicsPreset* p = graphics_preset_at(i);
        REQUIRE(p != nullptr);
        const bool is_deck = std::string(p->id) == "steam_deck";
        const bool is_machine = std::string(p->id) == "steam_machine";
        CHECK(std::string(value_of(p, "main", "am", "operation_mode")->value) == (is_deck ? "handheld" : "docked"));
        CHECK(std::string(value_of(p, "main", "gfx", "present_mode")->value) == "mailbox");
        CHECK(std::string(value_of(p, "controls", "latency", "mode")->value) == "auto");
        const GraphicsPresetValue* up = value_of(p, "main", "dlss", "upscaler");
        if (is_machine) CHECK(up && std::string(up->value) == "fsr");
        else CHECK(up == nullptr);
        CHECK(value_of(p, "main", "dlss", "frame_gen") == nullptr);
        CHECK(value_of(p, "main", "upscale", "frame_generation") == nullptr);
        CHECK(value_of(p, "main", "upscale", "mode") == nullptr);
        if (!is_deck) CHECK(value_of(p, "main", "am", "resolution") == nullptr);
    }
    // Steam Machine applies FSR 4 as a suggested default, but the upscaler stays a player-choice key (not owned).
    CHECK(!graphics_preset_key_owned("main", "dlss", "upscaler"));
    CHECK(!graphics_preset_key_owned("main", "dlss", "frame_gen"));
    CHECK(!graphics_preset_owns_in(*machine, "main", "dlss", "upscaler"));
    CHECK(graphics_preset_key_owned("main", "upscale", "render_quality"));
    // Only the Steam Deck preset on a handheld host selects handheld console mode.
    CHECK(graphics_preset_value_for_host(*deck, "main", "am", "operation_mode", "handheld", true) == "handheld");
    CHECK(graphics_preset_value_for_host(*deck, "main", "am", "operation_mode", "handheld", false) == "docked");
    const GraphicsPreset* low = graphics_preset_find("low");
    REQUIRE(low != nullptr);
    CHECK(graphics_preset_value_for_host(*low, "main", "am", "operation_mode", "handheld", true) == "docked");
    CHECK(render_quality_output_height("2560x1440", "docked") == 1440);
    CHECK(render_quality_output_height("2560x1440", "handheld") == 1440);
    CHECK(render_quality_output_height("", "docked") == 1080);
    CHECK(render_quality_output_height("", "handheld") == 720);
    CHECK(render_quality_output_height(nullptr, "handheld") == 720);
}

NXTEST(preset_apply_writes_main_values_and_custom_switch) {
    const auto path = temp_ini("apply");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = steam_deck\ngraphics_preset_applied = steam_deck\n[am]\nresolution = 1920x1080\n";
    }
    CHECK(config_load_file(path.string().c_str()));
    config_set("host", "handheld", "off");   // deterministic host guard in tests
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
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(config_get_str("am", "operation_mode", "") == "docked");   // desktop host stays docked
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
    CHECK(play::preset_apply(*high, "custom", &s));
    CHECK(!graphics_preset_saved_read().empty());
    CHECK(!play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "high");
    s.display.fps_cap = 60;   // high sets no fps limit, so this is not preset-owned
    CHECK(!play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "high");
    s.display.anisotropy = 2;   // high owns anisotropy = 16
    CHECK(play::preset_note_controls_settings(s));
    CHECK(graphics_preset_current() == "custom");
    CHECK(graphics_preset_saved_read().empty());
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_switch_restores_baseline_for_keys_the_new_preset_does_not_own) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("restore");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = docked\nresolution = 2560x1440\n"
               "[gfx]\npresent_mode = immediate\n"
               "[upscale]\nrender_quality = performance\n"
               "[xc3]\naspect = 16:9\ngraphics_preset = low\ngraphics_preset_applied = low\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    s.display.fps_cap = 240;
    s.display.anisotropy = 2;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Auto;
    const nxrt::GraphicsPreset* deck = graphics_preset_find("steam_deck");
    const nxrt::GraphicsPreset* ultra = graphics_preset_find("ultra");
    REQUIRE(deck != nullptr);
    REQUIRE(ultra != nullptr);
    CHECK(play::preset_apply(*deck, "custom", &s));
    CHECK(config_get_str("am", "resolution", "") == "1280x720");
    CHECK(config_get_str("am", "operation_mode", "") == "docked");   // desktop host: Deck preset never selects handheld
    CHECK(config_get_str("xc3", "aspect", "") == "16:10");
    CHECK(config_get_str("xc3", "hud", "fit") == "fit");
    CHECK(s.display.fps_cap == 30);
    CHECK(s.display.anisotropy == 4);
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    CHECK(!graphics_preset_saved_read().empty());
    // Ultra owns the quality keys and the frame-friendly pacing keys: Steam Deck-only resolution/aspect/HUD/fps
    // come back to the player's values, while present mode and latency stay at Ultra's own values.
    CHECK(play::preset_apply(*ultra, "steam_deck", &s));
    CHECK(config_get_str("am", "resolution", "") == "2560x1440");
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(config_get_str("xc3", "aspect", "") == "16:9");
    CHECK(!config_has("xc3", "hud"));   // absent before the Deck preset, so it is removed again
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(config_get_str("upscale", "render_quality", "") == "native");
    CHECK(s.display.fps_cap == 240);
    CHECK(s.display.anisotropy == 16);
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    bool kept_present_baseline = false;
    for (const nxrt::GraphicsPresetSavedEntry& e : graphics_preset_saved_read()) {
        CHECK(e.key != "resolution");
        CHECK(e.key != "fps_limit");
        if (e.key == "present_mode") {
            kept_present_baseline = true;
            CHECK(e.value == "immediate");
        }
    }
    CHECK(kept_present_baseline);
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_switch_without_saved_baseline_restores_defaults) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("defaults");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = handheld\nresolution = 1280x720\n"
               "[gfx]\npresent_mode = fifo\n"
               "[xc3]\naspect = 16:10\nhud = fit\ngraphics_preset = ultra\ngraphics_preset_applied = steam_deck\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    s.display.fps_cap = 30;
    s.display.anisotropy = 4;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Off;
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused").string()));
    CHECK(config_get_str("am", "resolution", "") == "1920x1080");
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(config_get_str("xc3", "aspect", "") == "16:9");
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    CHECK(s.display.fps_cap == -1);
    CHECK(s.display.anisotropy == 16);
    CHECK(graphics_preset_current() == "ultra");
    CHECK(graphics_preset_applied() == "ultra");
    CHECK(!graphics_preset_saved_read().empty());
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_uncertain_legacy_values_are_preserved_and_baseline_recorded) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("legacy");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = docked\nresolution = 2560x1440\n"
               "[gfx]\npresent_mode = fifo\n"
               "[xc3]\naspect = 16:9\ngraphics_preset = ultra\ngraphics_preset_applied = ultra\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* ultra = graphics_preset_find("ultra");
    REQUIRE(ultra != nullptr);
    play::preset_apply(*ultra, "custom", &s);
    CHECK(config_remove("xc3", "graphics_preset_saved"));
    // Old code could leave these values behind; with Ultra as the only known previous preset their origin is uncertain,
    // so they must be preserved instead of being matched against Steam Deck.
    CHECK(config_write("am", "operation_mode", "handheld"));
    CHECK(config_write("xc3", "aspect", "16:10"));
    CHECK(config_write("xc3", "hud", "fit"));
    s.display.fps_cap = 30;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Off;
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused2").string()));
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(config_get_str("xc3", "aspect", "") == "16:10");
    CHECK(config_get_str("xc3", "hud", "") == "fit");
    CHECK(config_get_str("am", "resolution", "") == "2560x1440");
    CHECK(s.display.fps_cap == 30);
    CHECK(graphics_preset_current() == "ultra");
    CHECK(!graphics_preset_saved_read().empty());
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_custom_display_values_survive_selecting_ultra) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("custom_display");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\nresolution = 1280x720\n"
               "[xc3]\naspect = 16:9\ngraphics_preset = ultra\ngraphics_preset_applied = custom\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    config_set("host", "handheld", "off");
    play::Settings s;
    s.display.fps_cap = 30;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Auto;
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused_custom").string()));
    CHECK(config_get_str("am", "resolution", "") == "1280x720");
    CHECK(config_get_str("xc3", "aspect", "") == "16:9");
    CHECK(s.display.fps_cap == 30);
    CHECK(graphics_preset_current() == "ultra");
    CHECK(graphics_preset_applied() == "ultra");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_known_previous_preset_clears_only_matching_values_without_baseline) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("known_prev");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = docked\nresolution = 1280x720\n"
               "[gfx]\npresent_mode = mailbox\n"
               "[xc3]\naspect = 16:10\nhud = fit\ngraphics_preset = ultra\ngraphics_preset_applied = steam_deck\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    config_set("host", "handheld", "off");
    play::Settings s;
    s.display.fps_cap = 60;
    s.display.anisotropy = 4;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Auto;
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused_known").string()));
    CHECK(config_get_str("am", "resolution", "") == "1920x1080");   // matched Steam Deck: known previous value
    CHECK(config_get_str("xc3", "aspect", "") == "16:9");
    CHECK(s.display.fps_cap == 60);                                   // did not match Steam Deck: manual value preserved
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(graphics_preset_current() == "ultra");
    CHECK(graphics_preset_applied() == "ultra");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST_ALONE(custom_handheld_mode_survives_play_load) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("custom_handheld_load");
    const auto controls_path = temp_ini("custom_handheld_load_controls");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[host]\nhandheld = off\n"
               "[am]\noperation_mode = handheld\nresolution = 1920x1080\n"
               "[xc3]\ngraphics_preset = custom\ngraphics_preset_applied = custom\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    const auto controls = play::default_settings();
    REQUIRE(play::save_settings(controls_path.string(), controls, nullptr));
    config_set("play", "controls", controls_path.string().c_str());
    CHECK(play::load());
    CHECK(config_get_str("am", "operation_mode", "") == "handheld");
    CHECK(read_file(main_path).find("operation_mode = handheld") != std::string::npos);
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
    std::filesystem::remove(controls_path, ec);
}

NXTEST(preset_quality_preset_applies_docked_operation_mode) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("handheld_leftover");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = handheld\nresolution = 2560x1440\n"
               "[xc3]\naspect = 16:9\ngraphics_preset = ultra\ngraphics_preset_applied = custom\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* ultra = graphics_preset_find("ultra");
    REQUIRE(ultra != nullptr);
    CHECK(play::preset_apply(*ultra, "custom", &s));
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(config_get_str("am", "resolution", "") == "2560x1440");
    CHECK(config_get_str("xc3", "aspect", "") == "16:9");
    CHECK(s.display.anisotropy == 16);
    CHECK(!graphics_preset_saved_read().empty());
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_frame_generation_and_upscaler_never_switch_to_custom) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("framegen");
    const auto controls_path = temp_ini("framegen_controls");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = ultra\ngraphics_preset_applied = ultra\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* ultra = graphics_preset_find("ultra");
    REQUIRE(ultra != nullptr);
    CHECK(play::preset_apply(*ultra, "custom", &s));
    CHECK(config_write("dlss", "frame_gen", "fsr"));
    CHECK(config_write("dlss", "upscaler", "fsr"));
    CHECK(!play::preset_load_reconcile(&s, controls_path.string()));
    CHECK(graphics_preset_current() == "ultra");
    CHECK(graphics_preset_applied() == "ultra");
    CHECK(config_get_str("dlss", "frame_gen", "") == "fsr");
    CHECK(config_get_str("dlss", "upscaler", "") == "fsr");
    for (const nxrt::GraphicsPresetSavedEntry& e : graphics_preset_saved_read()) {
        CHECK(e.section != "dlss");
    }
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
    std::filesystem::remove(controls_path, ec);
}

NXTEST(preset_old_defaults_migrate_without_custom) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("migrate");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = ultra\ngraphics_preset_applied = ultra\n[am]\nresolution = 2560x1440\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* ultra = graphics_preset_find("ultra");
    REQUIRE(ultra != nullptr);
    CHECK(play::preset_apply(*ultra, "custom", &s));
    // Simulate a config written by the previous build: old default pacing and stale handheld under Ultra.
    CHECK(config_write("am", "operation_mode", "handheld"));
    CHECK(config_write("gfx", "present_mode", "fifo"));
    s.extras.latency.mode = nxrt::extras::LatencyMode::Off;
    CHECK(config_remove("xc3", "graphics_preset_saved"));
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused_migrate").string()));
    CHECK(config_get_str("am", "operation_mode", "") == "docked");
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    CHECK(graphics_preset_current() == "ultra");
    CHECK(graphics_preset_applied() == "ultra");
    CHECK(!graphics_preset_saved_read().empty());
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(hydrate_game3d_keeps_dlss_for_streamline_or_ngx) {
    namespace play = nxrt::play;
    const auto path = temp_ini("dlss_linux");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "[dlss]\nupscaler = dlss\n";
    }
    CHECK(config_load_file(path.string().c_str()));
    const play::Game3dSettings g = play::hydrate_game3d_from_config();
    CHECK(g.upscaler == "dlss");   // Windows Streamline and Linux NGX both keep the DLSS choice
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

NXTEST(preset_steam_machine_applies_fsr_without_owning_upscaler) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("machine_fsr");
    const auto controls_path = temp_ini("machine_fsr_controls");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = custom\ngraphics_preset_applied = custom\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* machine = graphics_preset_find("steam_machine");
    REQUIRE(machine != nullptr);
    CHECK(play::preset_apply(*machine, "custom", &s));
    graphics_preset_write_marker("steam_machine");
    graphics_preset_write_applied("steam_machine");
    CHECK(config_get_str("dlss", "upscaler", "") == "fsr");
    for (const nxrt::GraphicsPresetSavedEntry& e : graphics_preset_saved_read())
        CHECK(e.section != "dlss");
    // Changing the upscaler afterwards keeps the preset active and does not restore a saved baseline for it.
    CHECK(config_write("dlss", "upscaler", "fsr3"));
    CHECK(!play::preset_load_reconcile(&s, controls_path.string()));
    CHECK(graphics_preset_current() == "steam_machine");
    CHECK(graphics_preset_applied() == "steam_machine");
    CHECK(config_get_str("dlss", "upscaler", "") == "fsr3");
    CHECK(!graphics_preset_note_config_value("main", "dlss", "upscaler", "fsr3"));
    CHECK(!graphics_preset_note_config_value("main", "dlss", "upscaler", "taau"));
    CHECK(config_write("dlss", "upscaler", "taau"));
    CHECK(!play::preset_load_reconcile(&s, controls_path.string()));
    CHECK(config_get_str("dlss", "upscaler", "") == "taau");
    CHECK(graphics_preset_current() == "steam_machine");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
    std::filesystem::remove(controls_path, ec);
}

NXTEST(preset_steam_machine_old_workload_and_upscaler_migrate) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("machine_old");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = docked\nresolution = 1920x1080\n"
               "[gfx]\npresent_mode = fifo\n[nvn]\nmirror_capture = auto\n"
               "[dlss]\nupscaler = taau\n"
               "[upscale]\nrender_quality = quality\n"
               "[xc3]\nfield_model_distance = 1.25\ngrass_dense_distance = 1.25\ngrass_distance = 1.5\n"
               "pickup_distance = 2\nscenery_distance = 1.5\nshadow_distance = 1.25\nshadow_quality = 2\n"
               "scene_scaling = true\ngraphics_preset = steam_machine\ngraphics_preset_applied = steam_machine\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    s.display.fps_cap = -1;
    s.display.anisotropy = 16;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Off;
    CHECK(play::preset_load_reconcile(&s, temp_ini("unused_machine_old").string()));
    CHECK(config_get_str("dlss", "upscaler", "") == "fsr");
    for (const char* key : {"field_model_distance", "grass_dense_distance", "grass_distance", "pickup_distance", "scenery_distance", "shadow_distance", "shadow_quality"})
        CHECK_MSG(config_get_str("xc3", key, "") == "1", key);
    CHECK(config_get_str("gfx", "present_mode", "") == "mailbox");
    CHECK(s.display.fps_cap == 60);
    CHECK(s.extras.latency.mode == nxrt::extras::LatencyMode::Auto);
    CHECK(graphics_preset_current() == "steam_machine");
    CHECK(graphics_preset_applied() == "steam_machine");
    CHECK(!graphics_preset_saved_read().empty());
    for (const nxrt::GraphicsPresetSavedEntry& e : graphics_preset_saved_read())
        CHECK(e.section != "dlss");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_steam_machine_preserves_manually_chosen_upscaler_on_migration) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("machine_manual_upscaler");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[am]\noperation_mode = docked\nresolution = 1920x1080\n[gfx]\npresent_mode = mailbox\n"
               "[nvn]\nmirror_capture = auto\n"
               "[dlss]\nupscaler = fsr3\n[upscale]\nrender_quality = quality\n"
               "[xc3]\nfield_model_distance = 1\ngrass_dense_distance = 1\ngrass_distance = 1\n"
               "pickup_distance = 1\nscenery_distance = 1\nshadow_distance = 1\nshadow_quality = 1\n"
               "scene_scaling = true\ngraphics_preset = steam_machine\ngraphics_preset_applied = steam_machine\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    s.display.fps_cap = 60;
    s.display.anisotropy = 16;
    s.extras.latency.mode = nxrt::extras::LatencyMode::Auto;
    CHECK(!play::preset_load_reconcile(&s, temp_ini("unused_machine_manual").string()));
    CHECK(config_get_str("dlss", "upscaler", "") == "fsr3");
    CHECK(graphics_preset_current() == "steam_machine");
    CHECK(graphics_preset_applied() == "steam_machine");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}

NXTEST(preset_mark_custom_clears_saved_baseline) {
    namespace play = nxrt::play;
    const auto main_path = temp_ini("markcustom");
    {
        std::ofstream out(main_path, std::ios::binary | std::ios::trunc);
        out << "[xc3]\ngraphics_preset = high\ngraphics_preset_applied = high\n";
    }
    CHECK(config_load_file(main_path.string().c_str()));
    play::Settings s;
    const nxrt::GraphicsPreset* high = graphics_preset_find("high");
    REQUIRE(high != nullptr);
    CHECK(play::preset_apply(*high, "custom", &s));
    CHECK(!graphics_preset_saved_read().empty());
    CHECK(graphics_preset_mark_custom(""));
    CHECK(graphics_preset_saved_read().empty());
    CHECK(graphics_preset_current() == "custom");
    CHECK(graphics_preset_applied() == "custom");
    std::error_code ec;
    std::filesystem::remove(main_path, ec);
}
