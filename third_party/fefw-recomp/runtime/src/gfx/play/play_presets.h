// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets in play mode: the controls.ini half of the preset table and the start-up reconciliation between
// [xc3] graphics_preset / graphics_preset_applied and the concrete values in nxrt.ini and controls.ini.
#pragma once
#include <string>

#include "nxrt/graphics_presets.h"

namespace nxrt::play {

struct Settings;

// After controls.ini was loaded: materialize the active preset when it was just chosen (applied != marker), or switch the
// marker to custom when it was already applied and a preset-owned concrete value differs. Returns true when `settings`
// changed and the caller should save controls.ini.
bool preset_load_reconcile(Settings* settings, const std::string& controls_path);

// Apply a preset's controls.ini values to settings in memory. Returns true when any value changed.
bool preset_apply_controls_to_settings(const GraphicsPreset& preset, Settings* settings);

// Switch to custom when an active preset is set and a preset-owned controls.ini value in settings differs from it.
// Called before pending settings are saved. Returns true when the marker was switched.
bool preset_note_controls_settings(const Settings& settings);

}  // namespace nxrt::play
