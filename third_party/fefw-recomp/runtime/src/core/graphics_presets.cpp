// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets: the generated table (graphics_presets.inc) and the nxrt.ini side. Values in controls.ini are applied
// by play mode (src/gfx/play/play_presets.cpp). See include/nxrt/graphics_presets.h.
#include "nxrt/graphics_presets.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

#include "nxrt/config.h"
#include "nxrt/host_device.h"
#include "nxrt/log.h"

namespace nxrt {
namespace {

constexpr const char* kTag = "graphics";
constexpr const char* kMarkerSection = "xc3";
constexpr const char* kMarkerKey = "graphics_preset";
constexpr const char* kAppliedKey = "graphics_preset_applied";
constexpr const char* kSavedKey = "graphics_preset_saved";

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

size_t graphics_preset_key_count() { return sizeof kGraphicsPresetDefaults / sizeof kGraphicsPresetDefaults[0]; }

const GraphicsPresetValue* graphics_preset_key(size_t index) {
    return index < graphics_preset_key_count() ? &kGraphicsPresetDefaults[index] : nullptr;
}

const GraphicsPresetValue* graphics_preset_default(const char* config, const char* section, const char* key) {
    for (size_t i = 0; i < graphics_preset_key_count(); ++i)
        if (matches(kGraphicsPresetDefaults[i], config, section, key)) return &kGraphicsPresetDefaults[i];
    return nullptr;
}

bool graphics_preset_key_owned(const char* config, const char* section, const char* key) {
    if (!config || !section || !key) return false;
    if (std::strcmp(config, "main") == 0 && std::strcmp(section, "dlss") == 0 &&
        (std::strcmp(key, "upscaler") == 0 || std::strcmp(key, "frame_gen") == 0))
        return false;
    return true;
}

bool graphics_preset_owns_in(const GraphicsPreset& preset, const char* config, const char* section, const char* key) {
    if (!graphics_preset_key_owned(config, section, key)) return false;
    for (size_t i = 0; i < preset.count; ++i)
        if (matches(preset.values[i], config, section, key)) return true;
    return false;
}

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
    for (size_t p = 0; p < graphics_preset_count(); ++p)
        if (graphics_preset_owns_in(kGraphicsPresetTable[p], config, section, key)) return true;
    return false;
}

const char* graphics_preset_active_value(const char* config, const char* section, const char* key) {
    const GraphicsPreset* p = graphics_preset_active();
    if (!p || !graphics_preset_key_owned(config, section, key)) return nullptr;
    for (size_t i = 0; i < p->count; ++i) {
        if (!matches(p->values[i], config, section, key)) continue;
        const std::string v = graphics_preset_value_for_host(*p, p->values[i].config, p->values[i].section, p->values[i].key, p->values[i].value,
                                                             host_is_handheld());
        return v == p->values[i].value ? p->values[i].value : "docked";
    }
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

std::vector<GraphicsPresetSavedEntry> graphics_preset_saved_read() {
    std::vector<GraphicsPresetSavedEntry> out;
    const std::string raw = config_get_str(kMarkerSection, kSavedKey, "");
    size_t start = 0;
    while (start < raw.size()) {
        size_t end = raw.find(';', start);
        if (end == std::string::npos) end = raw.size();
        const std::string item = raw.substr(start, end - start);
        start = end + 1;
        const size_t eq = item.find('=');
        if (eq == std::string::npos) continue;
        const std::string id = item.substr(0, eq), val = item.substr(eq + 1);
        const size_t a = id.find('/'), b = a == std::string::npos ? std::string::npos : id.find('/', a + 1);
        if (a == std::string::npos || b == std::string::npos || id.find('/', b + 1) != std::string::npos) continue;
        GraphicsPresetSavedEntry e;
        e.config = id.substr(0, a);
        e.section = id.substr(a + 1, b - a - 1);
        e.key = id.substr(b + 1);
        e.present = val != "~";
        e.value = e.present ? val : std::string();
        if (!e.config.empty() && !e.section.empty() && !e.key.empty()) out.push_back(std::move(e));
    }
    return out;
}

bool graphics_preset_saved_write(const std::vector<GraphicsPresetSavedEntry>& entries) {
    std::string raw;
    for (const GraphicsPresetSavedEntry& e : entries) {
        if (!raw.empty()) raw += ';';
        raw += e.config + "/" + e.section + "/" + e.key + "=" + (e.present ? e.value : std::string("~"));
    }
    std::string err;
    if (!config_write(kMarkerSection, kSavedKey, raw, &err)) {
        config_set(kMarkerSection, kSavedKey, raw.c_str());
        NXLOG_W(kTag, "preset: cannot write [%s] %s: %s", kMarkerSection, kSavedKey, err.c_str());
        return false;
    }
    return true;
}

bool graphics_preset_saved_clear() {
    std::string err;
    if (!config_write(kMarkerSection, kSavedKey, "", &err)) {
        config_set(kMarkerSection, kSavedKey, "");
        NXLOG_W(kTag, "preset: cannot clear [%s] %s: %s", kMarkerSection, kSavedKey, err.c_str());
        return false;
    }
    return true;
}

bool graphics_preset_mark_custom(const char* why) {
    graphics_preset_write_marker("custom");
    graphics_preset_write_applied("custom");
    graphics_preset_saved_clear();
    if (why && *why) NXLOG_I(kTag, "preset -> custom (%s)", why);
    return true;
}

bool graphics_preset_apply_main_values(const GraphicsPreset& preset) {
    int applied = 0;
    const bool handheld = host_is_handheld();
    for (size_t i = 0; i < preset.count; ++i) {
        const GraphicsPresetValue& v = preset.values[i];
        if (std::strcmp(v.config, "main") != 0) continue;
        const std::string want = graphics_preset_value_for_host(preset, v.config, v.section, v.key, v.value, handheld);
        std::string cur = config_get_str(v.section, v.key, "");
        if (lower_trim(cur) == lower_trim(want)) continue;
        GraphicsPresetValue eff = v;
        eff.value = want.c_str();
        write_config(eff);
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
    if (!p || !value || !graphics_preset_key_owned(config, section, key)) return false;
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
