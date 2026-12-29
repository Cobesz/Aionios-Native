// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics presets in play mode: the controls.ini half of the preset table and the start-up reconciliation between
// [xc3] graphics_preset / graphics_preset_applied / graphics_preset_saved and the concrete values in nxrt.ini and
// controls.ini.
#pragma once
#include <string>

#include "nxrt/graphics_presets.h"

namespace nxrt::play {

struct Settings;

// Applies `preset` to nxrt.ini and to `settings` (controls.ini), restoring the saved baseline of every preset-owned
// key the preset does not own (keys owned by the previous preset without a saved baseline fall back to their default).
// `previous_id` is the preset whose values were materialized before ("custom" or empty for none). Returns true when
// any controls.ini value in `settings` changed and the caller should save controls.ini.
bool preset_apply(const GraphicsPreset& preset, const std::string& previous_id, Settings* settings);

// After controls.ini was loaded: materialize the active preset when it was just chosen (applied != marker), or switch the
// marker to custom when it was already applied and a preset-owned concrete value differs. Returns true when `settings`
// changed and the caller should save controls.ini.
bool preset_load_reconcile(Settings* settings, const std::string& controls_path);

// Switch to custom when an active preset is set and a preset-owned controls.ini value in settings differs from it.
// Called before pending settings are saved. Returns true when the marker was switched.
bool preset_note_controls_settings(const Settings& settings);

}  // namespace nxrt::play
