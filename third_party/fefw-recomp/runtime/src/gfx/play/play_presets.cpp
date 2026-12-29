// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets in play mode. See play_presets.h and include/nxrt/graphics_presets.h.
#include "play_presets.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/host_device.h"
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

bool same_text(const std::string& a, const std::string& b) { return lower_trim(a) == lower_trim(b); }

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

bool set_main_value(const char* section, const char* key, const std::string& value) {
    std::string err;
    if (!config_write(section, key, value, &err)) {
        config_set(section, key, value.c_str());
        NXLOG_W(kTag, "preset: cannot write [%s] %s = %s: %s", section, key, value.c_str(), err.c_str());
        return false;
    }
    return true;
}

bool remove_main_value(const char* section, const char* key) {
    std::string err;
    if (!config_remove(section, key, &err)) {
        NXLOG_W(kTag, "preset: cannot remove [%s] %s: %s", section, key, err.c_str());
        return false;
    }
    return true;
}

// Puts one saved main/controls value back. `fallback` is the key's default (used for a legacy snapshot that stored no
// value for a controls key). Returns true when a controls value changed.
bool restore_value(const GraphicsPresetSavedEntry& e, const char* fallback, Settings* settings) {
    if (e.config == "main") {
        if (e.present) set_main_value(e.section.c_str(), e.key.c_str(), e.value);
        else remove_main_value(e.section.c_str(), e.key.c_str());
        return false;
    }
    const std::string before = settings_value_for(*settings, e.section.c_str(), e.key.c_str());
    const std::string val = e.present ? e.value : std::string(fallback ? fallback : "");
    std::string err;
    if (!apply_settings_value(settings, e.section.c_str(), e.key.c_str(), val, &err)) {
        NXLOG_W(kTag, "preset: cannot restore controls [%s] %s = %s: %s", e.section.c_str(), e.key.c_str(), val.c_str(), err.c_str());
        return false;
    }
    return !same_text(before, settings_value_for(*settings, e.section.c_str(), e.key.c_str()));
}

std::string current_value(const GraphicsPresetValue& k, const Settings& settings) {
    if (std::strcmp(k.config, "main") == 0) {
        if (config_has(k.section, k.key)) return config_get_str(k.section, k.key, "");
        return k.value;   // absent: the built-in default is in force
    }
    const std::string v = settings_value_for(settings, k.section, k.key);
    return v.empty() ? std::string(k.value) : v;
}

const char* preset_value_for(const GraphicsPreset& p, const char* config, const char* section, const char* key) {
    for (size_t i = 0; i < p.count; ++i) {
        const GraphicsPresetValue& v = p.values[i];
        if (std::strcmp(v.config, config) == 0 && std::strcmp(v.section, section) == 0 && std::strcmp(v.key, key) == 0) return v.value;
    }
    return nullptr;
}

const GraphicsPresetSavedEntry* find_saved(const std::vector<GraphicsPresetSavedEntry>& saved, const GraphicsPresetValue& k) {
    for (const GraphicsPresetSavedEntry& e : saved)
        if (e.config == k.config && e.section == k.section && e.key == k.key) return &e;
    return nullptr;
}

std::string effective_value(const GraphicsPreset& preset, const GraphicsPresetValue& v) {
    return graphics_preset_value_for_host(preset, v.config, v.section, v.key, v.value, host_is_handheld());
}

// One-time migration of concrete values written by earlier builds: key additions to the preset table (console mode,
// mailbox present mode, Auto low latency) and the old Steam Machine fps cap. Only the old default value is moved; any
// other divergence still goes through the normal divergence -> Custom path.
bool migrate_old_preset_defaults(const GraphicsPreset& preset, Settings* settings) {
    bool controls_changed = false;
    int migrated = 0;
    for (size_t i = 0; i < preset.count; ++i) {
        const GraphicsPresetValue& v = preset.values[i];
        const std::string want = effective_value(preset, v);
        if (std::strcmp(v.config, "main") == 0) {
            const std::string cur = config_get_str(v.section, v.key, "");
            const bool old = (std::strcmp(v.section, "am") == 0 && std::strcmp(v.key, "operation_mode") == 0 && same_text(cur, "handheld") && !same_text(want, "handheld")) ||
                             (std::strcmp(v.section, "gfx") == 0 && std::strcmp(v.key, "present_mode") == 0 && same_text(cur, "fifo") && same_text(want, "mailbox"));
            if (!old || same_text(cur, want)) continue;
            if (set_main_value(v.section, v.key, want)) ++migrated;
        } else if (std::strcmp(v.config, "controls") == 0) {
            const std::string cur = settings_value_for(*settings, v.section, v.key);
            const bool old = (std::strcmp(v.section, "latency") == 0 && std::strcmp(v.key, "mode") == 0 && same_text(cur, "off") && same_text(want, "auto")) ||
                             (std::strcmp(v.section, "display") == 0 && std::strcmp(v.key, "fps_limit") == 0 && same_text(cur, "auto") && same_text(want, "60"));
            if (!old || same_text(cur, want)) continue;
            std::string err;
            if (apply_settings_value(settings, v.section, v.key, want, &err)) {
                ++migrated;
                controls_changed = true;
            }
        }
    }
    if (migrated > 0) NXLOG_I(kTag, "preset %s: migrated %d setting(s) to the current defaults", preset.id, migrated);
    return controls_changed;
}

// Older builds did not save baselines. If a preset still carries non-default values that belong to another preset's
// device settings (Steam Deck leaves 30 fps, handheld mode and 16:10), clear those leftovers to their defaults once.
// A value that matches no other preset (for example a hand-picked resolution) is left alone.
bool cleanup_legacy_leftovers(const GraphicsPreset& active, Settings* settings) {
    std::map<std::string, std::vector<size_t>> matches;
    for (size_t i = 0; i < graphics_preset_key_count(); ++i) {
        const GraphicsPresetValue* k = graphics_preset_key(i);
        if (graphics_preset_owns_in(active, k->config, k->section, k->key)) continue;
        const std::string cur = current_value(*k, *settings);
        if (same_text(cur, k->value)) continue;
        for (size_t p = 0; p < graphics_preset_count(); ++p) {
            const GraphicsPreset* other = graphics_preset_at(p);
            if (!other || std::strcmp(other->id, active.id) == 0) continue;
            if (!graphics_preset_owns_in(*other, k->config, k->section, k->key)) continue;
            const char* ov = preset_value_for(*other, k->config, k->section, k->key);
            if (ov && same_text(cur, ov)) matches[other->id].push_back(i);
        }
    }
    std::vector<bool> done(graphics_preset_key_count(), false);
    bool controls_changed = false;
    int cleared = 0;
    for (const auto& m : matches) {
        for (size_t idx : m.second) {
            if (done[idx]) continue;
            done[idx] = true;
            const GraphicsPresetValue* k = graphics_preset_key(idx);
            GraphicsPresetSavedEntry def;
            def.config = k->config;
            def.section = k->section;
            def.key = k->key;
            def.value = k->value;
            def.present = true;
            if (restore_value(def, k->value, settings)) controls_changed = true;
            ++cleared;
        }
    }
    if (cleared > 0) NXLOG_I(kTag, "preset %s: cleared %d leftover setting(s) from an earlier preset", active.id, cleared);
    return controls_changed;
}

}  // namespace

bool preset_apply(const GraphicsPreset& preset, const std::string& previous_id, Settings* settings) {
    const GraphicsPreset* prev = graphics_preset_find(previous_id.c_str());
    const std::vector<GraphicsPresetSavedEntry> saved = graphics_preset_saved_read();
    std::vector<GraphicsPresetSavedEntry> next;
    next.reserve(preset.count);

    bool controls_changed = false;
    if (saved.empty() && cleanup_legacy_leftovers(preset, settings)) controls_changed = true;
    int restored = 0;
    for (size_t i = 0; i < graphics_preset_key_count(); ++i) {
        const GraphicsPresetValue* k = graphics_preset_key(i);
        const bool owned_new = graphics_preset_owns_in(preset, k->config, k->section, k->key);
        const bool owned_prev = prev && graphics_preset_owns_in(*prev, k->config, k->section, k->key);
        const GraphicsPresetSavedEntry* sv = find_saved(saved, *k);
        if (owned_new) {
            GraphicsPresetSavedEntry e;
            e.config = k->config;
            e.section = k->section;
            e.key = k->key;
            if (sv) {
                e.present = sv->present;
                e.value = sv->value;
            } else if (owned_prev) {
                e.present = true;
                e.value = k->value;   // the previous preset's value was in place: fall back to the built-in default
            } else if (std::strcmp(k->config, "main") == 0) {
                e.present = config_has(k->section, k->key);
                e.value = e.present ? config_get_str(k->section, k->key, "") : std::string();
            } else {
                e.present = true;
                e.value = settings_value_for(*settings, k->section, k->key);
            }
            next.push_back(e);
        } else if (sv) {
            if (restore_value(*sv, k->value, settings)) controls_changed = true;
            ++restored;
        } else if (owned_prev) {
            GraphicsPresetSavedEntry def;
            def.config = k->config;
            def.section = k->section;
            def.key = k->key;
            def.value = k->value;
            def.present = true;
            if (restore_value(def, k->value, settings)) controls_changed = true;
            ++restored;
        }
    }

    int applied_main = 0;
    for (size_t i = 0; i < preset.count; ++i) {
        const GraphicsPresetValue& v = preset.values[i];
        const std::string want = effective_value(preset, v);
        if (std::strcmp(v.config, "main") == 0) {
            if (same_text(config_get_str(v.section, v.key, ""), want)) continue;
            if (set_main_value(v.section, v.key, want)) ++applied_main;
        } else {
            const std::string before = settings_value_for(*settings, v.section, v.key);
            std::string err;
            if (!apply_settings_value(settings, v.section, v.key, want, &err)) {
                NXLOG_W(kTag, "preset %s: cannot apply controls.ini [%s] %s = %s: %s", preset.id, v.section, v.key, want.c_str(), err.c_str());
            } else if (!same_text(before, want)) {
                controls_changed = true;
            }
        }
    }
    graphics_preset_saved_write(next);
    if (applied_main > 0 || restored > 0)
        NXLOG_I(kTag, "preset %s applied (%d nxrt.ini value(s), %d restored)", preset.id, applied_main, restored);
    return controls_changed;
}

bool preset_load_reconcile(Settings* settings, const std::string& controls_path) {
    (void)controls_path;
    const GraphicsPreset* preset = graphics_preset_active();
    if (!preset) return false;
    const std::string applied = graphics_preset_applied();
    if (applied != preset->id) {
        // The player just picked this preset (RecompLauncher or the setup wrote only the marker): restore what the
        // previous preset had changed and materialize the new one.
        const bool changed = preset_apply(*preset, applied, settings);
        graphics_preset_write_applied(preset->id);
        NXLOG_I(kTag, "preset %s materialized (applied marker was '%s')", preset->id, applied.c_str());
        return changed;
    }
    // Already applied once. Migrate defaults added to the preset table since the file was written, then keep the active
    // marker only when every concrete value still matches; a manual change turns the preset into Custom.
    bool migrated_controls = migrate_old_preset_defaults(*preset, settings);
    for (size_t i = 0; i < preset->count; ++i) {
        const GraphicsPresetValue& v = preset->values[i];
        const std::string want = effective_value(*preset, v);
        std::string cur;
        if (std::string(v.config) == "main") {
            cur = config_get_str(v.section, v.key, "");
            if (!same_text(cur, want)) {
                const std::string why = std::string(preset->id) + ": [" + v.section + "] " + v.key + " = " + cur + " (preset " + want + ")";
                graphics_preset_mark_custom(why.c_str());
                return migrated_controls;
            }
        } else if (std::string(v.config) == "controls") {
            cur = settings_value_for(*settings, v.section, v.key);
            if (!same_text(cur, want)) {
                const std::string why = std::string(preset->id) + ": controls [display/latency] " + v.section + "/" + v.key + " = " + cur +
                                        " (preset " + want + ")";
                graphics_preset_mark_custom(why.c_str());
                return migrated_controls;
            }
        }
    }
    // Fresh installs and files written before saved baselines existed: record the defaults as the restore baseline
    // (and clear obvious leftovers of another preset once).
    if (graphics_preset_saved_read().empty()) {
        const bool changed = cleanup_legacy_leftovers(*preset, settings);
        std::vector<GraphicsPresetSavedEntry> baseline;
        for (size_t i = 0; i < graphics_preset_key_count(); ++i) {
            const GraphicsPresetValue* k = graphics_preset_key(i);
            if (!graphics_preset_owns_in(*preset, k->config, k->section, k->key)) continue;
            GraphicsPresetSavedEntry e;
            e.config = k->config;
            e.section = k->section;
            e.key = k->key;
            e.value = k->value;
            e.present = true;
            baseline.push_back(e);
        }
        graphics_preset_saved_write(baseline);
        NXLOG_I(kTag, "preset %s: saved defaults as the restore baseline", preset->id);
        return changed || migrated_controls;
    }
    return migrated_controls;
}

bool preset_note_controls_settings(const Settings& settings) {
    const GraphicsPreset* preset = graphics_preset_active();
    if (!preset) return false;
    for (size_t i = 0; i < preset->count; ++i) {
        const GraphicsPresetValue& v = preset->values[i];
        if (std::string(v.config) != "controls") continue;
        const std::string cur = settings_value_for(settings, v.section, v.key);
        if (same_text(cur, v.value)) continue;
        const std::string why = std::string(preset->id) + ": controls [" + v.section + "] " + v.key + " = " + cur;
        return graphics_preset_mark_custom(why.c_str());
    }
    return false;
}

}  // namespace nxrt::play
