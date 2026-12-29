// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets in play mode. See play_presets.h and include/nxrt/graphics_presets.h.
#include "play_presets.h"

#include <cctype>
#include <string>

#include "nxrt/config.h"
#include "nxrt/log.h"
#include "play_types.h"

namespace nxrt::play {
namespace {

constexpr const char* kTag = "graphics";

std::string lower_trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i) s.erase(0, i);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool same_value(const std::string& a, const char* b) { return b && lower_trim(a) == lower_trim(b); }

const char* latency_word(extras::LatencyMode m) {
    switch (m) {
        case extras::LatencyMode::Auto: return "auto";
        case extras::LatencyMode::On: return "on";
        case extras::LatencyMode::Boost: return "boost";
        default: return "off";
    }
}

// The controls.ini value of the keys presets may own (tools/build/gen_graphics_presets.py checks the list).
std::string settings_value_for(const Settings& s, const char* section, const char* key) {
    const std::string sec = lower_trim(section), k = lower_trim(key);
    if (sec == "display" && k == "anisotropy") return std::to_string(s.display.anisotropy);
    if (sec == "display" && (k == "fps_limit" || k == "fps_cap")) return s.display.fps_cap < 0 ? "auto" : std::to_string(s.display.fps_cap);
    if (sec == "latency" && k == "mode") return latency_word(s.extras.latency.mode);
    return {};
}

}  // namespace

bool preset_apply_controls_to_settings(const GraphicsPreset& preset, Settings* settings) {
    bool changed = false;
    for (size_t i = 0; i < preset.count; ++i) {
        const GraphicsPresetValue& v = preset.values[i];
        if (std::string(v.config) != "controls") continue;
        const std::string before = settings_value_for(*settings, v.section, v.key);
        std::string err;
        if (!apply_settings_value(settings, v.section, v.key, v.value, &err)) {
            NXLOG_W(kTag, "preset %s: cannot apply controls.ini [%s] %s = %s: %s", preset.id, v.section, v.key, v.value, err.c_str());
            continue;
        }
        if (!same_value(before, v.value)) changed = true;
    }
    return changed;
}

bool preset_load_reconcile(Settings* settings, const std::string& controls_path) {
    (void)controls_path;
    const GraphicsPreset* preset = graphics_preset_active();
    if (!preset) return false;
    const std::string applied = graphics_preset_applied();
    if (applied != preset->id) {
        // The player just picked this preset (RecompLauncher or the setup wrote only the marker): materialize all of it.
        graphics_preset_apply_main_values(*preset);
        const bool changed = preset_apply_controls_to_settings(*preset, settings);
        graphics_preset_write_applied(preset->id);
        NXLOG_I(kTag, "preset %s materialized (applied marker was '%s')", preset->id, applied.c_str());
        return changed;
    }
    // Already applied once. Only a marker left by a materialized preset stays active; a concrete value changed afterwards
    // (in either ini file) turns the preset into Custom and keeps the player's value.
    for (size_t i = 0; i < preset->count; ++i) {
        const GraphicsPresetValue& v = preset->values[i];
        std::string cur;
        if (std::string(v.config) == "main") {
            cur = config_get_str(v.section, v.key, "");
            if (!same_value(cur, v.value)) {
                const std::string why = std::string(preset->id) + ": [" + v.section + "] " + v.key + " = " + cur + " (preset " + v.value + ")";
                graphics_preset_mark_custom(why.c_str());
                return false;
            }
        } else if (std::string(v.config) == "controls") {
            cur = settings_value_for(*settings, v.section, v.key);
            if (!same_value(cur, v.value)) {
                const std::string why = std::string(preset->id) + ": controls [display/latency] " + v.section + "/" + v.key + " = " + cur +
                                        " (preset " + v.value + ")";
                graphics_preset_mark_custom(why.c_str());
                return false;
            }
        }
    }
    return false;
}

bool preset_note_controls_settings(const Settings& settings) {
    const GraphicsPreset* preset = graphics_preset_active();
    if (!preset) return false;
    for (size_t i = 0; i < preset->count; ++i) {
        const GraphicsPresetValue& v = preset->values[i];
        if (std::string(v.config) != "controls") continue;
        const std::string cur = settings_value_for(settings, v.section, v.key);
        if (same_value(cur, v.value)) continue;
        const std::string why = std::string(preset->id) + ": controls [" + v.section + "] " + v.key + " = " + cur;
        return graphics_preset_mark_custom(why.c_str());
    }
    return false;
}

}  // namespace nxrt::play
