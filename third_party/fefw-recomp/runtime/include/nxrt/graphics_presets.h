// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets ([xc3] graphics_preset): the preset table (generated from launcher/settings.json by
// tools/build/gen_graphics_presets.py) and the nxrt.ini side of applying one. Values that live in controls.ini are applied by
// play mode (src/gfx/play/play_presets.cpp); this header is the part both halves share.
#pragma once
#include <cstddef>
#include <string>

namespace nxrt {

struct GraphicsPresetValue {
    const char* config;    // "main" (nxrt.ini) or "controls" (controls.ini)
    const char* section;
    const char* key;
    const char* value;
};

struct GraphicsPreset {
    const char* id;        // low, medium, high, ultra, steam_deck, steam_machine (custom has no row)
    const char* label;
    const GraphicsPresetValue* values;
    size_t count;
};

size_t graphics_preset_count();
const GraphicsPreset* graphics_preset_at(size_t index);
const GraphicsPreset* graphics_preset_find(const char* id);       // null for custom/unknown
bool graphics_preset_valid(const char* id);                       // includes "custom"

// [xc3] graphics_preset, lower-cased; "custom" when unset or unknown.
std::string graphics_preset_current();
// [xc3] graphics_preset_applied: the preset whose values were last materialized. A different value means the player has
// just picked a preset (RecompLauncher writes only the marker); the same value with a differing owned setting means a
// concrete value was changed by hand afterwards and the preset becomes custom.
std::string graphics_preset_applied();
const GraphicsPreset* graphics_preset_active();                   // null when custom/unknown

bool graphics_preset_owns(const char* config, const char* section, const char* key);
// The value an active preset sets for this key (null when custom or the key is not owned by the active preset).
const char* graphics_preset_active_value(const char* config, const char* section, const char* key);
bool graphics_preset_write_marker(const char* id);                // writes [xc3] graphics_preset = id (custom or a preset)
bool graphics_preset_write_applied(const char* id);               // writes [xc3] graphics_preset_applied = id

// Writes graphics_preset = custom and graphics_preset_applied = custom. `why` is logged only when non-empty.
bool graphics_preset_mark_custom(const char* why);
// Materializes a preset's main/nxrt.ini values (only writing what differs).
bool graphics_preset_apply_main_values(const GraphicsPreset& preset);
// Materializes the active preset's main/nxrt.ini values.
bool graphics_preset_apply_config();
// A preset-owned nxrt.ini key changed to value: switch the marker to custom when value differs from the active preset.
// Returns true when the marker was switched.
bool graphics_preset_note_config_value(const char* config, const char* section, const char* key, const char* value);

}  // namespace nxrt
