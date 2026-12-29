// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets: the generated table (graphics_presets.inc) and the nxrt.ini side. Values in controls.ini are applied
// by play mode (src/gfx/play/play_presets.cpp). See include/nxrt/graphics_presets.h.
#include "nxrt/graphics_presets.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

#include "nxrt/config.h"
#include "nxrt/log.h"

namespace nxrt {
namespace {

constexpr const char* kTag = "graphics";
constexpr const char* kMarkerSection = "xc3";
constexpr const char* kMarkerKey = "graphics_preset";
constexpr const char* kAppliedKey = "graphics_preset_applied";

#include "graphics_presets.inc"

std::string lower_trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
    if (i) s.erase(0, i);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool same(const char* a, const char* b) { return a && b && lower_trim(a) == lower_trim(b); }

bool matches(const GraphicsPresetValue& v, const char* config, const char* section, const char* key) {
    return same(v.config, config) && same(v.section, section) && same(v.key, key);
}

void write_config(const GraphicsPresetValue& v) {
    std::string err;
    if (!config_write(v.section, v.key, v.value, &err)) {
        config_set(v.section, v.key, v.value);   // memory still gets the preset when the file is read-only
        NXLOG_W(kTag, "preset: cannot write [%s] %s = %s: %s", v.section, v.key, v.value, err.c_str());
    }
}

}  // namespace

size_t graphics_preset_count() { return sizeof kGraphicsPresetTable / sizeof kGraphicsPresetTable[0]; }

const GraphicsPreset* graphics_preset_at(size_t index) {
    return index < graphics_preset_count() ? &kGraphicsPresetTable[index] : nullptr;
}

const GraphicsPreset* graphics_preset_find(const char* id) {
    if (!id) return nullptr;
    const std::string want = lower_trim(id);
    for (size_t i = 0; i < graphics_preset_count(); ++i)
        if (want == kGraphicsPresetTable[i].id) return &kGraphicsPresetTable[i];
    return nullptr;
}

bool graphics_preset_valid(const char* id) { return id && (lower_trim(id) == "custom" || graphics_preset_find(id) != nullptr); }

std::string graphics_preset_current() {
    const std::string id = lower_trim(config_get_str(kMarkerSection, kMarkerKey, "custom"));
    return graphics_preset_valid(id.c_str()) ? id : "custom";
}

std::string graphics_preset_applied() {
    return lower_trim(config_get_str(kMarkerSection, kAppliedKey, "custom"));
}

const GraphicsPreset* graphics_preset_active() {
    const std::string id = graphics_preset_current();
    if (id == "custom" || id.empty()) return nullptr;
    return graphics_preset_find(id.c_str());
}

bool graphics_preset_owns(const char* config, const char* section, const char* key) {
    for (size_t p = 0; p < graphics_preset_count(); ++p) {
        const GraphicsPreset& preset = kGraphicsPresetTable[p];
        for (size_t i = 0; i < preset.count; ++i)
            if (matches(preset.values[i], config, section, key)) return true;
    }
    return false;
}

const char* graphics_preset_active_value(const char* config, const char* section, const char* key) {
    const GraphicsPreset* p = graphics_preset_active();
    if (!p) return nullptr;
    for (size_t i = 0; i < p->count; ++i)
        if (matches(p->values[i], config, section, key)) return p->values[i].value;
    return nullptr;
}

bool graphics_preset_write_marker(const char* id) {
    if (!graphics_preset_valid(id)) return false;
    const std::string v = lower_trim(id);
    std::string err;
    if (!config_write(kMarkerSection, kMarkerKey, v, &err)) {
        config_set(kMarkerSection, kMarkerKey, v.c_str());
        NXLOG_W(kTag, "preset: cannot write [%s] %s = %s: %s", kMarkerSection, kMarkerKey, v.c_str(), err.c_str());
        return false;
    }
    return true;
}

bool graphics_preset_write_applied(const char* id) {
    if (!graphics_preset_valid(id)) return false;
    const std::string v = lower_trim(id);
    std::string err;
    if (!config_write(kMarkerSection, kAppliedKey, v, &err)) {
        config_set(kMarkerSection, kAppliedKey, v.c_str());
        NXLOG_W(kTag, "preset: cannot write [%s] %s = %s: %s", kMarkerSection, kAppliedKey, v.c_str(), err.c_str());
        return false;
    }
    return true;
}

bool graphics_preset_mark_custom(const char* why) {
    graphics_preset_write_marker("custom");
    graphics_preset_write_applied("custom");
    if (why && *why) NXLOG_I(kTag, "preset -> custom (%s)", why);
    return true;
}

bool graphics_preset_apply_main_values(const GraphicsPreset& preset) {
    int applied = 0;
    for (size_t i = 0; i < preset.count; ++i) {
        const GraphicsPresetValue& v = preset.values[i];
        if (std::strcmp(v.config, "main") != 0) continue;
        std::string cur = config_get_str(v.section, v.key, "");
        if (lower_trim(cur) == lower_trim(v.value)) continue;
        write_config(v);
        ++applied;
    }
    if (applied > 0) NXLOG_I(kTag, "preset %s applied (%d nxrt.ini value(s))", preset.id, applied);
    return true;
}

bool graphics_preset_apply_config() {
    const GraphicsPreset* p = graphics_preset_active();
    if (!p) return false;
    return graphics_preset_apply_main_values(*p);
}

bool graphics_preset_note_config_value(const char* config, const char* section, const char* key, const char* value) {
    const GraphicsPreset* p = graphics_preset_active();
    if (!p || !value) return false;
    for (size_t i = 0; i < p->count; ++i) {
        const GraphicsPresetValue& v = p->values[i];
        if (!matches(v, config, section, key)) continue;
        if (lower_trim(value) == lower_trim(v.value)) return false;
        const std::string why = std::string(p->id) + ": [" + section + "] " + key + " = " + value;
        graphics_preset_mark_custom(why.c_str());
        return true;
    }
    return false;
}

}  // namespace nxrt
