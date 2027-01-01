// SPDX-License-Identifier: GPL-3.0-or-later
//! The launcher's settings, read from launcher/settings.json (compiled in): which file each one lives in, its key, its
//! choices or slider range and its default. The page builds its panel from the same file, and
//! tools/build/gen_launcher_manifest.py turns it into recomplauncher.json, so the three never disagree.

use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};

use serde::Deserialize;

use crate::ini::Ini;

pub const TABLE_JSON: &str = include_str!("../../settings.json");

const PRESET_SAVED_KEY: &str = "graphics_preset_saved";

/// Player-choice keys a preset may apply as a suggested default but never own, restore or use to switch to Custom.
fn player_choice_key(config: &str, key: &str) -> bool {
    config == "main" && matches!(key, "dlss/upscaler" | "dlss/frame_gen")
}

fn custom_word() -> String {
    "custom".into()
}

#[derive(Deserialize, Clone)]
pub struct Config {
    pub id: String,
    pub file: String,
}

#[derive(Deserialize, Clone)]
pub struct Choice {
    pub value: String,
}

#[derive(Deserialize, Clone)]
pub struct Slider {
    pub min: f64,
    pub max: f64,
}

#[derive(Deserialize, Clone)]
pub struct Setting {
    pub id: String,
    #[serde(rename = "in")]
    pub config: String,
    pub key: String,
    #[serde(default)]
    pub default: String,
    #[serde(default)]
    pub choices: Vec<Choice>,
    pub slider: Option<Slider>,
    pub dynamic: Option<String>,
}

#[derive(Deserialize, Clone)]
pub struct PresetChoice {
    pub id: String,
    #[serde(default)]
    pub label: String,
    #[serde(default)]
    pub values: BTreeMap<String, BTreeMap<String, String>>,
}

#[derive(Deserialize, Clone)]
pub struct Presets {
    pub setting: String,
    #[serde(default = "custom_word")]
    pub custom: String,
    pub choices: Vec<PresetChoice>,
}

#[derive(Deserialize)]
pub struct Table {
    pub configs: Vec<Config>,
    pub settings: Vec<Setting>,
    #[serde(default)]
    pub presets: Option<Presets>,
}

fn split_key(key: &str) -> (&str, &str) {
    key.split_once('/').unwrap_or(("", key))
}

fn norm(v: &str) -> String {
    v.trim().to_ascii_lowercase()
}

fn low_word(v: &str) -> String {
    norm(v).trim_matches('\u{feff}').to_string()
}

/// Older launcher builds wrote fsr3 / fsr4 for the two FSR choices. They are one choice now (FSR 4 when the device
/// supports it, FSR 3 otherwise), so the page shows the old values as the unified FSR choice.
fn canonical_setting_value(id: &str, value: &str) -> String {
    let low = norm(value);
    if id == "upscaler" && matches!(low.as_str(), "fsr3" | "fsr4") {
        return "fsr".into();
    }
    if id == "frame_gen" && matches!(low.as_str(), "fsr3" | "fsr4" | "3" | "5") {
        return "fsr".into();
    }
    value.to_string()
}

fn dmi_product_family() -> (String, String) {
    for root in ["/sys/class/dmi/id", "Z:/sys/class/dmi/id"] {
        let read = |name: &str| {
            std::fs::read_to_string(Path::new(root).join(name))
                .map(|v| low_word(&v))
                .unwrap_or_default()
        };
        let product = read("product_name");
        let family = read("product_family");
        if !product.is_empty() || !family.is_empty() {
            return (product, family);
        }
    }
    #[cfg(windows)]
    {
        use winreg::enums::HKEY_LOCAL_MACHINE;
        use winreg::RegKey;
        if let Ok(bios) = RegKey::predef(HKEY_LOCAL_MACHINE).open_subkey("HARDWARE\\DESCRIPTION\\System\\BIOS") {
            let product: String = bios.get_value("SystemProductName").unwrap_or_default();
            let family: String = bios.get_value("SystemFamily").unwrap_or_default();
            return (low_word(&product), low_word(&family));
        }
    }
    (String::new(), String::new())
}

pub fn table() -> Table {
    serde_json::from_str(TABLE_JSON).expect("launcher/settings.json does not parse")
}

impl Table {
    fn file_of(&self, data: &Path, config: &str) -> Option<PathBuf> {
        self.configs.iter().find(|c| c.id == config).map(|c| data.join(&c.file))
    }

    fn setting(&self, id: &str) -> Option<&Setting> {
        self.settings.iter().find(|s| s.id == id)
    }

    fn marker_setting(&self) -> Option<&Setting> {
        self.presets.as_ref().and_then(|p| self.setting(&p.setting))
    }

    fn is_marker(&self, id: &str) -> bool {
        self.presets.as_ref().map_or(false, |p| p.setting == id)
    }

    fn preset(&self, id: &str) -> Option<&PresetChoice> {
        let p = self.presets.as_ref()?;
        if norm(id) == norm(&p.custom) {
            return None;
        }
        p.choices.iter().find(|c| norm(&c.id) == norm(id))
    }

    fn preset_value<'a>(&self, preset: &'a PresetChoice, config: &str, key: &str) -> Option<&'a str> {
        preset.values.get(config).and_then(|m| m.get(key)).map(String::as_str)
    }

    fn host_is_handheld(&self, inis: &BTreeMap<String, Ini>) -> bool {
        let forced = low_word(&self.config_value(inis, "main", "host/handheld", "auto"));
        if matches!(forced.as_str(), "1" | "on" | "true" | "yes") {
            return true;
        }
        if matches!(forced.as_str(), "0" | "off" | "false" | "no") {
            return false;
        }
        if std::env::var("SteamDeck").map(|v| low_word(&v) == "1").unwrap_or(false) {
            return true;
        }
        let (product, family) = dmi_product_family();
        product == "jupiter" || product == "galileo" || family.starts_with("legion go s")
    }

    /// Only the Steam Deck preset on a handheld host may select handheld console mode; every other preset and every
    /// desktop host gets docked. Mirrors nxrt::graphics_preset_value_for_host().
    fn preset_effective_value<'a>(&self, preset: &PresetChoice, config: &str, key: &str, value: &'a str, handheld_host: bool) -> &'a str {
        if config == "main" && key == "am/operation_mode" && low_word(value) == "handheld" {
            if preset.id.eq_ignore_ascii_case("steam_deck") && handheld_host {
                return value;
            }
            return "docked";
        }
        value
    }

    /// One-time migration of values written by earlier builds when they still hold the old preset defaults.
    fn migrate_old_preset_defaults(
        &self,
        preset: &PresetChoice,
        inis: &mut BTreeMap<String, Ini>,
        handheld_host: bool,
    ) -> BTreeSet<String> {
        let mut touched = BTreeSet::new();
        // Inspect the old preset before changing any distances. Preserve TAAU selected after migration.
        let old_machine = preset.id.eq_ignore_ascii_case("steam_machine")
            && inis.get("main").and_then(|i| i.get("xc3", "field_model_distance"))
                .is_some_and(|v| low_word(&v) == "1.25");
        for (cfg, values) in &preset.values {
            let Some(ini) = inis.get_mut(cfg) else { continue };
            for (key, raw) in values {
                let (sec, name) = split_key(key);
                let want = if cfg == "main" {
                    self.preset_effective_value(preset, cfg, key, raw, handheld_host)
                } else {
                    raw.as_str()
                };
                let cur = ini.get(sec, name).unwrap_or_else(|| self.setting_default(cfg, key));
                let machine = preset.id.eq_ignore_ascii_case("steam_machine");
                let old = match (cfg.as_str(), key.as_str()) {
                    ("main", "am/operation_mode") => low_word(&cur) == "handheld" && low_word(want) != "handheld",
                    ("main", "gfx/present_mode") => low_word(&cur) == "fifo" && low_word(want) == "mailbox",
                    ("main", "dlss/upscaler") => {
                        old_machine && (low_word(&cur).is_empty() || low_word(&cur) == "taau") && low_word(want) == "fsr"
                    }
                    ("main", "xc3/field_model_distance") => machine && low_word(&cur) == "1.25" && low_word(want) == "1",
                    ("main", "xc3/grass_dense_distance") => machine && low_word(&cur) == "1.25" && low_word(want) == "1",
                    ("main", "xc3/grass_distance") => machine && low_word(&cur) == "1.5" && low_word(want) == "1",
                    ("main", "xc3/pickup_distance") => machine && low_word(&cur) == "2" && low_word(want) == "1",
                    ("main", "xc3/scenery_distance") => machine && low_word(&cur) == "1.5" && low_word(want) == "1",
                    ("main", "xc3/shadow_distance") => machine && low_word(&cur) == "1.25" && low_word(want) == "1",
                    ("main", "xc3/shadow_quality") => machine && low_word(&cur) == "2" && low_word(want) == "1",
                    ("controls", "latency/mode") => low_word(&cur) == "off" && low_word(want) == "auto",
                    ("controls", "display/fps_limit") => low_word(&cur) == "auto" && low_word(want) == "60",
                    _ => false,
                };
                if old {
                    ini.set(sec, name, want);
                    touched.insert(cfg.clone());
                }
            }
        }
        touched
    }

    fn setting_default(&self, config: &str, key: &str) -> String {
        self.settings
            .iter()
            .find(|s| s.config == config && s.key == key)
            .map(|s| s.default.clone())
            .unwrap_or_default()
    }

    fn preset_union_keys(&self) -> Vec<(String, String)> {
        let mut keys: BTreeSet<(String, String)> = BTreeSet::new();
        if let Some(p) = &self.presets {
            for c in &p.choices {
                for (cfg, vals) in &c.values {
                    for key in vals.keys() {
                        if player_choice_key(cfg, key) {
                            continue;
                        }
                        keys.insert((cfg.clone(), key.clone()));
                    }
                }
            }
        }
        keys.into_iter().collect()
    }

    fn saved_entries(&self, inis: &BTreeMap<String, Ini>) -> BTreeMap<String, Option<String>> {
        let mut out = BTreeMap::new();
        let raw = inis
            .get("main")
            .and_then(|i| i.get("xc3", PRESET_SAVED_KEY))
            .unwrap_or_default();
        for item in raw.split(';').filter(|s| !s.is_empty()) {
            let Some((id, val)) = item.split_once('=') else { continue };
            let parts: Vec<&str> = id.split('/').collect();
            if parts.len() != 3 || parts.iter().any(|p| p.is_empty()) {
                continue;
            }
            out.insert(id.to_string(), if val == "~" { None } else { Some(val.to_string()) });
        }
        out
    }

    fn write_saved_entries(&self, inis: &mut BTreeMap<String, Ini>, saved: &BTreeMap<String, Option<String>>) {
        let mut raw = String::new();
        for (id, v) in saved {
            if !raw.is_empty() {
                raw.push(';');
            }
            raw.push_str(id);
            raw.push('=');
            match v {
                Some(val) => raw.push_str(val),
                None => raw.push('~'),
            }
        }
        if let Some(ini) = inis.get_mut("main") {
            ini.set("xc3", PRESET_SAVED_KEY, &raw);
        }
    }

    fn clear_saved_entries(&self, inis: &mut BTreeMap<String, Ini>) {
        if let Some(ini) = inis.get_mut("main") {
            ini.set("xc3", PRESET_SAVED_KEY, "");
        }
    }

    fn effective_current_value(&self, config: &str, key: &str, inis: &BTreeMap<String, Ini>) -> String {
        let (sec, name) = split_key(key);
        inis.get(config)
            .and_then(|i| i.get(sec, name))
            .filter(|v| !v.is_empty())
            .map(|v| v.to_string())
            .unwrap_or_else(|| self.setting_default(config, key))
    }

    /// A key is known to carry the previous preset's value only when that preset owns it and the current value still
    /// equals that preset's effective value; anything else is manual/uncertain and must be preserved.
    fn previous_value_in_place(
        &self,
        previous: &PresetChoice,
        config: &str,
        key: &str,
        inis: &BTreeMap<String, Ini>,
        handheld_host: bool,
    ) -> bool {
        let Some(raw) = self.preset_value(previous, config, key) else {
            return false;
        };
        let want = self.preset_effective_value(previous, config, key, raw, handheld_host);
        low_word(&self.effective_current_value(config, key, inis)) == low_word(want)
    }

    fn apply_preset_values_with_restore(
        &self,
        preset: &PresetChoice,
        previous: Option<&PresetChoice>,
        inis: &mut BTreeMap<String, Ini>,
        handheld_host: bool,
    ) -> Result<BTreeSet<String>, String> {
        let saved = self.saved_entries(inis);
        let mut next_saved: BTreeMap<String, Option<String>> = BTreeMap::new();
        let mut touched = BTreeSet::new();
        for (cfg, key) in self.preset_union_keys() {
            let joined = format!("{cfg}/{key}");
            let owned_new = self.preset_value(preset, &cfg, &key).is_some();
            let prev_here = previous.map_or(false, |p| self.previous_value_in_place(p, &cfg, &key, inis, handheld_host));
            let (sec, name) = split_key(&key);
            if owned_new {
                let baseline = if let Some(v) = saved.get(&joined) {
                    v.clone()
                } else if prev_here {
                    Some(self.setting_default(&cfg, &key))
                } else {
                    inis.get(&cfg).and_then(|i| i.get(sec, name))
                };
                next_saved.insert(joined, baseline);
            } else if let Some(v) = saved.get(&joined) {
                let ini = inis
                    .get_mut(&cfg)
                    .ok_or_else(|| format!("preset {key} names unknown config {cfg}"))?;
                match v {
                    Some(val) => ini.set(sec, name, val),
                    None => ini.remove(sec, name),
                }
                touched.insert(cfg);
            } else if prev_here {
                let def = self.setting_default(&cfg, &key);
                let ini = inis
                    .get_mut(&cfg)
                    .ok_or_else(|| format!("preset {key} names unknown config {cfg}"))?;
                ini.set(sec, name, &def);
                touched.insert(cfg);
            }
        }
        for (cfg, values) in &preset.values {
            let ini = inis
                .get_mut(cfg)
                .ok_or_else(|| format!("preset {} names unknown config {cfg}", preset.id))?;
            for (key, val) in values {
                let (sec, name) = split_key(key);
                let value = if cfg == "main" {
                    self.preset_effective_value(preset, cfg, key, val, handheld_host)
                } else {
                    val.as_str()
                };
                ini.set(sec, name, value);
            }
            touched.insert(cfg.clone());
        }
        self.write_saved_entries(inis, &next_saved);
        touched.insert("main".to_string());
        Ok(touched)
    }

    fn read_ini(&self, data: &Path, config: &str) -> (Ini, Option<PathBuf>, bool, Option<String>) {
        let Some(path) = self.file_of(data, config) else {
            return (Ini::parse(""), None, false, None);
        };
        match std::fs::read(&path) {
            Ok(bytes) => {
                if bytes.starts_with(&[0xFF, 0xFE]) || bytes.starts_with(&[0xFE, 0xFF]) || bytes.contains(&0) {
                    return (Ini::parse(""), Some(path.clone()), true,
                            Some(format!("{} is not UTF-8 text (UTF-16 or binary encoding); left unchanged", path.display())));
                }
                match String::from_utf8(bytes) {
                    Ok(text) => (Ini::parse(&text), Some(path), true, None),
                    Err(_) => (Ini::parse(""), Some(path.clone()), true,
                               Some(format!("{} is not valid UTF-8; left unchanged", path.display()))),
                }
            }
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => (Ini::parse(""), Some(path), false, None),
            Err(e) => (Ini::parse(""), Some(path.clone()), true,
                       Some(format!("cannot read {}: {}; left unchanged", path.display(), e))),
        }
    }

    fn load_inis(&self, data: &Path) -> (BTreeMap<String, Ini>, BTreeMap<String, bool>, Option<String>) {
        let mut inis = BTreeMap::new();
        let mut existed = BTreeMap::new();
        let mut error: Option<String> = None;
        for c in &self.configs {
            let (ini, _path, ex, err) = self.read_ini(data, &c.id);
            inis.insert(c.id.clone(), ini);
            existed.insert(c.id.clone(), ex);
            if error.is_none() {
                error = err;
            }
        }
        (inis, existed, error)
    }

    fn config_value(&self, inis: &BTreeMap<String, Ini>, config: &str, key: &str, default: &str) -> String {
        let (sec, name) = split_key(key);
        inis.get(config)
            .and_then(|ini| ini.get(sec, name))
            .filter(|v| !v.is_empty())
            .unwrap_or_else(|| default.to_string())
    }

    fn marker_words(&self, inis: &BTreeMap<String, Ini>) -> (String, String) {
        let (raw, applied) = if let Some(m) = self.marker_setting() {
            let raw = low_word(&self.config_value(inis, &m.config, &m.key, "custom"));
            let (sec, _) = split_key(&m.key);
            let applied_key = format!("{sec}/graphics_preset_applied");
            let applied = low_word(&self.config_value(inis, &m.config, &applied_key, "custom"));
            (raw, applied)
        } else {
            ("custom".into(), "custom".into())
        };
        (raw, applied)
    }

    /// Whether the raw active preset agrees with every concrete value in the files. `applied != marker` means the
    /// preset was only selected (RecompLauncher writes just the marker) and still has to be materialized.
    fn preset_diverged(&self, preset: &PresetChoice, inis: &BTreeMap<String, Ini>, applied: &str, handheld_host: bool) -> bool {
        if applied != norm(&preset.id) {
            return false;
        }
        for (cfg, keys) in &preset.values {
            let ini = inis.get(cfg);
            for (key, raw) in keys {
                if player_choice_key(cfg, key) {
                    continue;
                }
                let want = if cfg == "main" {
                    self.preset_effective_value(preset, cfg, key, raw, handheld_host)
                } else {
                    raw.as_str()
                };
                let got = ini
                    .and_then(|i| {
                        let (sec, name) = split_key(key);
                        i.get(sec, name)
                    })
                    .unwrap_or_default();
                if low_word(&got) != low_word(want) {
                    return true;
                }
            }
        }
        false
    }

    fn set_markers(&self, inis: &mut BTreeMap<String, Ini>, marker: &str, applied: &str) -> Result<(), String> {
        let m = self.marker_setting().ok_or("settings.json has no preset marker setting")?;
        let ini = inis.get_mut(&m.config).ok_or("unknown settings file for the preset marker")?;
        let (sec, name) = split_key(&m.key);
        ini.set(sec, name, marker);
        ini.set(sec, "graphics_preset_applied", applied);
        Ok(())
    }

    fn save_inis(&self, data: &Path, inis: &BTreeMap<String, Ini>, touched: &BTreeSet<String>) -> Result<(), String> {
        // Write the non-main files first; the marker in nxrt.ini follows only once the concrete values are on disk.
        let mut ids: Vec<String> = touched.iter().filter(|c| c.as_str() != "main").cloned().collect();
        ids.sort();
        if touched.contains("main") {
            ids.push("main".to_string());
        }
        for id in &ids {
            let Some(path) = self.file_of(data, id) else {
                return Err(format!("unknown settings file {id}"));
            };
            if id == "main" && !path.is_file() {
                return Err("build the game first: nxrt.ini is written by the setup".into());
            }
            if let Some(dir) = path.parent() {
                std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
            }
            let text = inis.get(id).map(Ini::to_text).unwrap_or_default();
            std::fs::write(&path, text).map_err(|e| e.to_string())?;
        }
        Ok(())
    }

    /// Every setting's value: what its file says, else its default. An active graphics preset overlays its values, and
    /// a preset whose concrete value was changed by hand reads as Custom until the runtime/launcher normalizes it.
    pub fn values(&self, data: &Path) -> BTreeMap<String, String> {
        let (mut inis, _, _) = self.load_inis(data);
        let handheld = self.host_is_handheld(&inis);
        let (raw_marker, applied) = self.marker_words(&inis);
        if let Some(p) = self.preset(&raw_marker) {
            if applied == norm(&p.id) {
                self.migrate_old_preset_defaults(p, &mut inis, handheld);
            }
        }
        let active = self.preset(&raw_marker).filter(|p| !self.preset_diverged(p, &inis, &applied, handheld));
        let mut out = BTreeMap::new();
        for s in &self.settings {
            let (sec, key) = split_key(&s.key);
            let mut v = inis
                .get(&s.config)
                .and_then(|ini| ini.get(sec, key))
                .filter(|v| !v.is_empty())
                .unwrap_or_else(|| s.default.clone());
            if let Some(p) = active {
                if !player_choice_key(&s.config, &s.key) {
                    if let Some(pv) = self.preset_value(p, &s.config, &s.key) {
                        v = self.preset_effective_value(p, &s.config, &s.key, pv, handheld).to_string();
                    }
                }
            }
            if self.is_marker(&s.id) {
                v = if active.is_some() { raw_marker.clone() } else { "custom".into() };
            }
            v = canonical_setting_value(&s.id, &v);
            out.insert(s.id.clone(), v);
        }
        out
    }

    /// Checks `value` against the setting's choices or range and writes it, leaving every other line of the file alone.
    /// Preset-owned changes follow the preset rules: selecting a preset materializes its values; changing a preset-owned
    /// setting individually first materializes the active preset, then switches the marker to Custom.
    pub fn set(&self, data: &Path, id: &str, value: &str) -> Result<(), String> {
        let s = self.setting(id).ok_or_else(|| format!("{id} is not a launcher setting"))?;
        let canonical = canonical_setting_value(id, value);
        let value = canonical.as_str();
        if let Some(sl) = &s.slider {
            let x: f64 = value.parse().map_err(|_| format!("{id}: {value} is not a number"))?;
            if !(sl.min..=sl.max).contains(&x) {
                return Err(format!("{id}: {value} is outside {}..{}", sl.min, sl.max));
            }
        } else if s.dynamic.is_none() && !s.choices.iter().any(|c| c.value == value) {
            return Err(format!("{id}: {value} is not one of its choices"));
        }
        if value.contains(['\n', '\r']) {
            return Err(format!("{id}: a value cannot span lines"));
        }

        let (mut inis, existed, load_error) = self.load_inis(data);
        if let Some(err) = load_error {
            return Err(err);
        }
        let mut touched: BTreeSet<String> = BTreeSet::new();
        let handheld = self.host_is_handheld(&inis);
        let (raw_marker, applied) = self.marker_words(&inis);
        if let Some(p) = self.preset(&raw_marker) {
            if applied == norm(&p.id) {
                touched.extend(self.migrate_old_preset_defaults(p, &mut inis, handheld));
            }
        }
        let (raw_marker, applied) = self.marker_words(&inis);
        let raw_preset = self.preset(&raw_marker);
        let diverged = raw_preset.map_or(false, |p| self.preset_diverged(p, &inis, &applied, handheld));
        let consistent = raw_preset.filter(|_| !diverged);

        if self.is_marker(id) {
            let presets = self.presets.as_ref().ok_or("settings.json has no presets block")?;
            let m = self.marker_setting().ok_or("settings.json has no preset marker setting")?;
            if norm(value) == norm(&presets.custom) {
                self.set_markers(&mut inis, &presets.custom, &presets.custom)?;
                self.clear_saved_entries(&mut inis);
                touched.insert(m.config.clone());
            } else {
                let preset = self
                    .preset(value)
                    .ok_or_else(|| format!("{id}: {value} is not one of its presets"))?;
                let previous = self.preset(&applied);
                let applied_keys = self.apply_preset_values_with_restore(preset, previous, &mut inis, handheld)?;
                touched.extend(applied_keys);
                self.set_markers(&mut inis, &preset.id, &preset.id)?;
                touched.insert(m.config.clone());
            }
            if touched.contains("main") && !existed.get("main").copied().unwrap_or(false) {
                return Err("build the game first: nxrt.ini is written by the setup".into());
            }
            return self.save_inis(data, &inis, &touched);
        }

        let (sec, key) = split_key(&s.key);
        let mut markers_to_custom = false;
        if let Some(preset) = consistent {
            let owned = if player_choice_key(&s.config, &s.key) {
                None
            } else {
                self.preset_value(preset, &s.config, &s.key)
                    .map(|v| self.preset_effective_value(preset, &s.config, &s.key, v, handheld).to_string())
            };
            let m = self.marker_setting().ok_or("settings.json has no preset marker setting")?;
            if owned.is_some() || applied != norm(&preset.id) {
                // Materialize the active preset before changing one of its keys or before setting something else
                // while a just-selected preset has not been materialized yet.
                let applied_keys =
                    self.apply_preset_values_with_restore(preset, self.preset(&applied), &mut inis, handheld)?;
                touched.extend(applied_keys);
                touched.insert(m.config.clone());
                if let Some(want) = owned {
                    if low_word(value) != low_word(&want) {
                        markers_to_custom = true;
                    } else {
                        self.set_markers(&mut inis, &preset.id, &preset.id)?;
                    }
                } else {
                    self.set_markers(&mut inis, &preset.id, &preset.id)?;
                }
            }
        } else if raw_preset.is_some() && diverged {
            // A concrete value had already been changed (e.g. by RecompLauncher): keep it and normalize to Custom.
            markers_to_custom = true;
        }
        if markers_to_custom {
            let presets = self.presets.as_ref().ok_or("settings.json has no presets block")?;
            let m = self.marker_setting().ok_or("settings.json has no preset marker setting")?;
            self.set_markers(&mut inis, &presets.custom, &presets.custom)?;
            self.clear_saved_entries(&mut inis);
            touched.insert(m.config.clone());
        }
        let ini = inis.get_mut(&s.config).ok_or("unknown settings file")?;
        ini.set(sec, key, value);
        touched.insert(s.config.clone());

        // nxrt.ini is required for any setting in main and for the marker writes above.
        if touched.contains("main") && !existed.get("main").copied().unwrap_or(false) {
            return Err("build the game first: nxrt.ini is written by the setup".into());
        }
        self.save_inis(data, &inis, &touched)
    }

    /// The launcher's own switch (launcher.ini), "1" unless set otherwise.
    pub fn launcher_flag(&self, data: &Path, id: &str) -> bool {
        self.values(data).get(id).map(|v| v != "0").unwrap_or(true)
    }
}

// ---- choices filled in on this PC -------------------------------------------------------------------------------

/// Active audio outputs by their Windows name ("Speakers (Realtek(R) Audio)"). The runtime takes part of a device's
/// name for [audio] device (services/audio_devices.cpp matches PKEY_Device_FriendlyName), so the name is the value.
#[cfg(windows)]
pub fn audio_devices() -> Vec<String> {
    use winreg::enums::HKEY_LOCAL_MACHINE;
    use winreg::RegKey;
    const RENDER: &str = r"SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render";
    const DESC: &str = "{a45c254e-df1c-4efd-8020-67d146a850e0},2"; // PKEY_Device_DeviceDesc ("Speakers")
    const IFACE: &str = "{b3f8fa53-0004-438e-9003-51a46e139bfc},6"; // PKEY_DeviceInterface_FriendlyName ("Realtek(R) Audio")
    let mut out = Vec::new();
    let Ok(render) = RegKey::predef(HKEY_LOCAL_MACHINE).open_subkey(RENDER) else { return out };
    for name in render.enum_keys().map_while(Result::ok) {
        let Ok(dev) = render.open_subkey(&name) else { continue };
        let state: u32 = dev.get_value("DeviceState").unwrap_or(0);
        if state != 1 {
            continue; // 1 = DEVICE_STATE_ACTIVE
        }
        let Ok(props) = dev.open_subkey("Properties") else { continue };
        let desc: String = props.get_value(DESC).unwrap_or_default();
        let iface: String = props.get_value(IFACE).unwrap_or_default();
        let full = match (desc.is_empty(), iface.is_empty()) {
            (false, false) => format!("{desc} ({iface})"),
            (false, true) => desc,
            (true, false) => iface,
            _ => continue,
        };
        if !out.contains(&full) {
            out.push(full);
        }
    }
    out.sort();
    out
}

#[cfg(not(windows))]
pub fn audio_devices() -> Vec<String> {
    Vec::new()
}

/// The files in the data folder's amiibo folder that have the size of a dump (runtime/src/services/amiibo_file.cpp checks the rest).
pub fn amiibo_files(data: &Path) -> Vec<String> {
    let mut out: Vec<String> = std::fs::read_dir(data.join("amiibo"))
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.metadata().is_ok_and(|m| m.is_file() && matches!(m.len(), 532 | 540 | 572)))
        .filter_map(|e| e.file_name().into_string().ok())
        .collect();
    out.sort();
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::{AtomicU64, Ordering};

    static NEXT: AtomicU64 = AtomicU64::new(1);

    fn temp_data(name: &str) -> PathBuf {
        let id = NEXT.fetch_add(1, Ordering::Relaxed);
        let p = std::env::temp_dir().join(format!("aionios_settings_{}_{}_{}", std::process::id(), id, name));
        let _ = std::fs::remove_dir_all(&p);
        std::fs::create_dir_all(&p).unwrap();
        std::fs::write(p.join("nxrt.ini"), "[am]\nresolution = 1920x1080\n").unwrap();
        p
    }

    fn read(data: &Path, file: &str) -> String {
        std::fs::read_to_string(data.join(file)).unwrap_or_default()
    }

    fn host_main(extra: &str) -> String {
        format!("[host]\nhandheld = {extra}\n[am]\nresolution = 1920x1080\n")
    }

    #[test]
    fn selecting_a_preset_materializes_both_files() {
        let data = temp_data("select");
        std::fs::write(data.join("nxrt.ini"), host_main("on")).unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "steam_deck").unwrap();
        let main = read(&data, "nxrt.ini");
        let controls = read(&data, "controls.ini");
        assert!(main.contains("graphics_preset = steam_deck"), "{main}");
        assert!(main.contains("graphics_preset_applied = steam_deck"), "{main}");
        assert!(main.contains("resolution = 1280x720"), "{main}");
        assert!(main.contains("operation_mode = handheld"), "{main}");
        assert!(main.contains("present_mode = mailbox"), "{main}");
        assert!(controls.contains("fps_limit = 30"), "{controls}");
        assert!(controls.contains("anisotropy = 4"), "{controls}");
        assert!(controls.contains("[latency]\nmode = auto"), "{controls}");
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_deck"));
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1280x720"));
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("handheld"));
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("30"));
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn steam_deck_preset_selects_handheld_only_on_a_handheld_host() {
        let t = table();
        for (host, expected) in [("off", "docked"), ("auto", "docked"), ("on", "handheld")] {
            let data = temp_data("hostguard");
            std::fs::write(data.join("nxrt.ini"), host_main(host)).unwrap();
            t.set(&data, "graphics_preset", "steam_deck").unwrap();
            let main = read(&data, "nxrt.ini");
            assert!(main.contains(&format!("operation_mode = {expected}")), "host={host}: {main}");
            assert_eq!(t.values(&data).get("operation_mode").map(String::as_str), Some(expected));
            let _ = std::fs::remove_dir_all(&data);
        }
    }

    #[test]
    fn changing_a_preset_owned_setting_switches_to_custom_and_keeps_other_values() {
        let data = temp_data("custom");
        std::fs::write(data.join("nxrt.ini"), host_main("on")).unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "steam_deck").unwrap();
        t.set(&data, "anisotropy", "16").unwrap();
        let main = read(&data, "nxrt.ini");
        let controls = read(&data, "controls.ini");
        assert!(main.contains("graphics_preset = custom"), "{main}");
        assert!(main.contains("graphics_preset_applied = custom"), "{main}");
        assert!(main.contains("resolution = 1280x720"), "{main}");
        assert!(controls.contains("anisotropy = 16"), "{controls}");
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("custom"));
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1280x720"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn steam_machine_keeps_pc_display_and_uses_frame_friendly_pacing() {
        let data = temp_data("machine");
        std::fs::write(data.join("nxrt.ini"), "[am]\nresolution = 3440x1440\n[xc3]\naspect = 21:9\nhud = stretch\n").unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "steam_machine").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("resolution = 3440x1440"), "{main}");
        assert!(!main.contains("1280x720"), "{main}");
        assert!(main.contains("aspect = 21:9"), "{main}");
        assert!(main.contains("hud = stretch"), "{main}");
        let controls = read(&data, "controls.ini");
        assert!(controls.contains("fps_limit = 60"), "{controls}");
        assert!(controls.contains("[latency]\nmode = auto"), "{controls}");
        let vals = t.values(&data);
        assert_eq!(vals.get("resolution").map(String::as_str), Some("3440x1440"));
        assert_eq!(vals.get("aspect").map(String::as_str), Some("21:9"));
        assert_eq!(vals.get("hud").map(String::as_str), Some("stretch"));
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("60"));
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("docked"));
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_machine"));
        assert_eq!(vals.get("upscaler").map(String::as_str), Some("fsr"));
        assert_eq!(vals.get("render_quality").map(String::as_str), Some("quality"));
        assert!(main.lines().any(|line| line.trim() == "upscaler = fsr"), "{main}");
        assert!(main.contains("grass_distance = 1\n"), "{main}");
        assert!(main.contains("shadow_quality = 1\n"), "{main}");
        // The upscaler is a player choice: changing it does not switch Steam Machine to Custom or enter the baseline.
        t.set(&data, "upscaler", "taau").unwrap();
        assert_eq!(t.values(&data).get("upscaler").map(String::as_str), Some("taau"));
        assert_eq!(t.values(&data).get("graphics_preset").map(String::as_str), Some("steam_machine"));
        t.set(&data, "upscaler", "fsr3").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.lines().any(|line| line.trim() == "upscaler = fsr"), "{main}");
        assert!(main.contains("graphics_preset = steam_machine"), "{main}");
        assert!(main.contains("graphics_preset_applied = steam_machine"), "{main}");
        assert_eq!(t.values(&data).get("upscaler").map(String::as_str), Some("fsr"));
        let saved = main.lines().find(|l| l.trim_start().starts_with("graphics_preset_saved")).unwrap_or("");
        assert!(!saved.contains("dlss"), "{saved}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn quality_presets_set_mailbox_and_auto_latency_and_dock() {
        let t = table();
        for id in ["low", "medium", "high", "ultra"] {
            let data = temp_data(id);
            let r = t.set(&data, "graphics_preset", id).unwrap();
            assert_eq!(r, ());
            let main = read(&data, "nxrt.ini");
            let controls = read(&data, "controls.ini");
            assert!(main.contains("present_mode = mailbox"), "{id}: {main}");
            assert!(main.contains("operation_mode = docked"), "{id}: {main}");
            assert!(controls.contains("[latency]\nmode = auto"), "{id}: {controls}");
            assert!(!controls.contains("fps_limit ="), "{id}: {controls}");
            let vals = t.values(&data);
            assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
            assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
            assert_eq!(vals.get("graphics_preset").map(String::as_str), Some(id));
            let _ = std::fs::remove_dir_all(&data);
        }
    }

    #[test]
    fn frame_generation_changes_never_switch_the_preset_to_custom() {
        let data = temp_data("framegen");
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        t.set(&data, "frame_gen", "fsr").unwrap();
        t.set(&data, "upscaler", "fsr").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("frame_gen = fsr"), "{main}");
        assert!(main.lines().any(|line| line.trim() == "upscaler = fsr"), "{main}");
        assert!(main.contains("graphics_preset = ultra"), "{main}");
        assert!(main.contains("graphics_preset_applied = ultra"), "{main}");
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"));
        assert_eq!(vals.get("frame_gen").map(String::as_str), Some("fsr"));
        assert_eq!(vals.get("upscaler").map(String::as_str), Some("fsr"));
        // Old launcher values (fsr3 / fsr4) still read as the unified FSR choice.
        std::fs::write(data.join("nxrt.ini"), "[am]\nresolution = 1920x1080\n[dlss]\nupscaler = fsr4\nframe_gen = fsr3\n").unwrap();
        let old = t.values(&data);
        assert_eq!(old.get("upscaler").map(String::as_str), Some("fsr"));
        assert_eq!(old.get("frame_gen").map(String::as_str), Some("fsr"));
        assert_eq!(t.setting_default("main", "dlss/frame_gen"), "0");
        let saved = main.lines().find(|l| l.trim_start().starts_with("graphics_preset_saved")).unwrap_or("");
        assert!(!saved.contains("dlss"), "{saved}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn fsr_model_round_trips_and_is_not_preset_owned() {
        let data = temp_data("fsr-model");
        let t = table();
        t.set(&data, "graphics_preset", "steam_machine").unwrap();
        t.set(&data, "fsr_model", "fsr4_lite").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.lines().any(|line| line.trim() == "fsr_model = fsr4_lite"), "{main}");
        assert!(main.contains("graphics_preset = steam_machine"), "{main}");
        assert_eq!(t.values(&data).get("fsr_model").map(String::as_str), Some("fsr4_lite"));
        t.set(&data, "fsr_model", "fsr3").unwrap();
        assert_eq!(t.values(&data).get("fsr_model").map(String::as_str), Some("fsr3"));
        t.set(&data, "fsr_model", "auto").unwrap();
        assert_eq!(t.values(&data).get("fsr_model").map(String::as_str), Some("auto"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn old_preset_defaults_migrate_without_becoming_custom() {
        let data = temp_data("migrate");
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let main = read(&data, "nxrt.ini")
            .replace("present_mode = mailbox", "present_mode = fifo")
            .replace("operation_mode = docked", "operation_mode = handheld");
        std::fs::write(data.join("nxrt.ini"), main).unwrap();
        let controls = read(&data, "controls.ini").replace("[latency]\nmode = auto", "[latency]\nmode = off");
        std::fs::write(data.join("controls.ini"), controls).unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"), "{vals:?}");
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("docked"));
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
        t.set(&data, "fps_limit", "120").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("present_mode = mailbox"), "{main}");
        assert!(main.contains("operation_mode = docked"), "{main}");
        assert!(!main.contains("handheld"), "{main}");
        assert!(main.contains("graphics_preset = ultra"), "{main}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn steam_machine_old_workload_and_upscaler_migrate_without_custom() {
        let data = temp_data("machine_migrate");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = docked\nresolution = 1920x1080\n[gfx]\npresent_mode = fifo\n\
             [nvn]\nmirror_capture = auto\n[dlss]\nupscaler = taau\n[upscale]\nrender_quality = quality\n\
             [xc3]\nfield_model_distance = 1.25\ngrass_dense_distance = 1.25\ngrass_distance = 1.5\n\
             pickup_distance = 2\nscenery_distance = 1.5\nshadow_distance = 1.25\nshadow_quality = 2\n\
             scene_scaling = true\ngraphics_preset = steam_machine\ngraphics_preset_applied = steam_machine\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = auto\nanisotropy = 16\n[latency]\nmode = off\n",
        )
        .unwrap();
        let t = table();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_machine"), "{vals:?}");
        assert_eq!(vals.get("upscaler").map(String::as_str), Some("fsr"), "{vals:?}");
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"), "{vals:?}");
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"), "{vals:?}");
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("60"), "{vals:?}");
        for key in ["grass_distance", "grass_dense_distance", "field_model_distance", "scenery_distance", "shadow_distance", "shadow_quality", "pickup_distance"] {
            assert_eq!(vals.get(key).map(String::as_str), Some("1"), "{key}: {vals:?}");
        }
        // Persist the migrated values; the preset remains active.
        t.set(&data, "fps_limit", "60").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.lines().any(|line| line.trim() == "upscaler = fsr"), "{main}");
        assert!(main.contains("present_mode = mailbox"), "{main}");
        assert!(main.contains("grass_distance = 1\n"), "{main}");
        assert!(main.contains("graphics_preset = steam_machine"), "{main}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn steam_machine_preserves_a_manual_upscaler_choice() {
        let data = temp_data("machine_manual_up");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = docked\nresolution = 1920x1080\n[gfx]\npresent_mode = mailbox\n\
             [nvn]\nmirror_capture = auto\n[dlss]\nupscaler = fsr3\n[upscale]\nrender_quality = quality\n\
             [xc3]\nfield_model_distance = 1\ngrass_dense_distance = 1\ngrass_distance = 1\n\
             pickup_distance = 1\nscenery_distance = 1\nshadow_distance = 1\nshadow_quality = 1\n\
             scene_scaling = true\ngraphics_preset = steam_machine\ngraphics_preset_applied = steam_machine\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = 60\nanisotropy = 16\n[latency]\nmode = auto\n",
        )
        .unwrap();
        let t = table();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_machine"), "{vals:?}");
        assert_eq!(vals.get("upscaler").map(String::as_str), Some("fsr"), "{vals:?}");
        // Changing it through the launcher also keeps the preset active.
        t.set(&data, "upscaler", "fsr4").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_machine"), "{vals:?}");
        assert_eq!(vals.get("upscaler").map(String::as_str), Some("fsr"), "{vals:?}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn marker_only_selection_overlays_and_a_later_change_normalizes_to_custom() {
        let data = temp_data("marker");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\nresolution = 1920x1080\n[xc3]\ngraphics_preset = steam_machine\ngraphics_preset_applied = custom\n",
        )
        .unwrap();
        let t = table();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("steam_machine"));
        assert_eq!(vals.get("render_quality").map(String::as_str), Some("quality"));
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1920x1080"));
        // Materialize it once, then change a preset-owned value by hand (as RecompLauncher does): it reads as Custom,
        // and the launcher's next write keeps the player's value and normalizes the marker.
        t.set(&data, "graphics_preset", "steam_machine").unwrap();
        let controls = read(&data, "controls.ini").replace("anisotropy = 16", "anisotropy = 8");
        std::fs::write(data.join("controls.ini"), controls).unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("custom"));
        assert_eq!(vals.get("anisotropy").map(String::as_str), Some("8"));
        t.set(&data, "fps_limit", "120").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("graphics_preset = custom"), "{main}");
        let controls = read(&data, "controls.ini");
        assert!(controls.contains("anisotropy = 8"), "{controls}");
        assert!(controls.contains("fps_limit = 120"), "{controls}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn unreadable_existing_ini_is_preserved() {
        for (name, bytes) in [
            ("invalid_utf8", b"[display]\nfps_limit = 30\n\xff\xfe\x80\n".to_vec()),
            ("utf16le", b"\xff\xfe[\x00d\x00i\x00s\x00p\x00l\x00a\x00y\x00]\x00\n\x00".to_vec()),
        ] {
            let data = temp_data(name);
            let controls = data.join("controls.ini");
            std::fs::write(&controls, &bytes).unwrap();
            let before_main = std::fs::read(data.join("nxrt.ini")).unwrap();
            let t = table();
            let err = t.set(&data, "graphics_preset", "low").unwrap_err();
            assert!(err.contains("controls.ini"), "{err}");
            assert_eq!(std::fs::read(&controls).unwrap(), bytes, "{name}");
            assert_eq!(std::fs::read(data.join("nxrt.ini")).unwrap(), before_main, "{name}");
            let _ = std::fs::remove_dir_all(&data);
        }
    }

    #[test]
    fn custom_keeps_the_concrete_values() {
        let data = temp_data("keep");
        let t = table();
        t.set(&data, "graphics_preset", "low").unwrap();
        t.set(&data, "graphics_preset", "custom").unwrap();
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("graphics_preset = custom"), "{main}");
        assert!(main.contains("render_quality = performance"), "{main}");
        let vals = t.values(&data);
        assert_eq!(vals.get("render_quality").map(String::as_str), Some("performance"));
        let main_ini = Ini::parse(&main);
        assert_eq!(main_ini.get("xc3", "graphics_preset_saved").as_deref(), Some(""));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn switching_from_steam_deck_to_ultra_restores_the_players_previous_values() {
        let data = temp_data("restore");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = docked\nresolution = 2560x1440\n[gfx]\npresent_mode = immediate\n\
             [xc3]\naspect = 16:9\ngraphics_preset = custom\ngraphics_preset_applied = custom\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = 240\nanisotropy = 2\n[latency]\nmode = auto\n",
        )
        .unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "steam_deck").unwrap();
        assert_eq!(t.values(&data).get("resolution").map(String::as_str), Some("1280x720"));
        assert_eq!(t.values(&data).get("fps_limit").map(String::as_str), Some("30"));
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"));
        assert_eq!(vals.get("resolution").map(String::as_str), Some("2560x1440"), "{vals:?}");
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("docked"));
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
        assert_eq!(vals.get("aspect").map(String::as_str), Some("16:9"));
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("240"));
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
        assert_eq!(vals.get("anisotropy").map(String::as_str), Some("16"));   // Ultra owns texture filtering
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("resolution = 2560x1440"), "{main}");
        assert!(main.contains("operation_mode = docked"), "{main}");
        assert!(main.contains("present_mode = mailbox"), "{main}");
        let controls = read(&data, "controls.ini");
        assert!(controls.contains("fps_limit = 240"), "{controls}");
        assert!(controls.contains("[latency]\nmode = auto"), "{controls}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn fresh_steam_deck_without_baseline_restores_defaults_on_ultra() {
        let data = temp_data("freshdeck");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = handheld\nresolution = 1280x720\n[gfx]\npresent_mode = fifo\n\
             [xc3]\naspect = 16:10\nhud = fit\ngraphics_preset = steam_deck\ngraphics_preset_applied = steam_deck\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = 30\nanisotropy = 4\n[latency]\nmode = off\n",
        )
        .unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1920x1080"));
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("docked"));
        assert_eq!(vals.get("aspect").map(String::as_str), Some("16:9"));
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("auto"));
        assert_eq!(vals.get("present_mode").map(String::as_str), Some("mailbox"));
        assert_eq!(vals.get("low_latency").map(String::as_str), Some("auto"));
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"));
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("present_mode = mailbox"), "{main}");
        assert!(!main.contains("handheld"), "{main}");
        assert!(!main.contains("16:10"), "{main}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn custom_display_values_survive_switching_to_ultra() {
        let data = temp_data("custom_display");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\nresolution = 1280x720\n[xc3]\ngraphics_preset = custom\ngraphics_preset_applied = custom\n",
        )
        .unwrap();
        std::fs::write(data.join("controls.ini"), "[display]\nfps_limit = 30\n").unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1280x720"), "{vals:?}");
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("30"), "{vals:?}");
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"), "{vals:?}");
        assert!(read(&data, "nxrt.ini").contains("resolution = 1280x720"));
        assert!(read(&data, "controls.ini").contains("fps_limit = 30"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn known_previous_preset_clears_only_matching_values_without_baseline() {
        let data = temp_data("known_prev");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\nresolution = 1280x720\noperation_mode = docked\n[gfx]\npresent_mode = mailbox\n\
             [xc3]\naspect = 16:10\nhud = fit\ngraphics_preset = steam_deck\ngraphics_preset_applied = steam_deck\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = 60\nanisotropy = 4\n[latency]\nmode = auto\n",
        )
        .unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1920x1080"), "{vals:?}");
        assert_eq!(vals.get("aspect").map(String::as_str), Some("16:9"), "{vals:?}");
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("60"), "{vals:?}");
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"), "{vals:?}");
        assert!(read(&data, "controls.ini").contains("fps_limit = 60"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn legacy_leftovers_without_known_previous_preset_are_preserved() {
        let data = temp_data("uncertain");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\nresolution = 1280x720\noperation_mode = docked\n[gfx]\npresent_mode = mailbox\n\
             [xc3]\naspect = 16:10\nhud = fit\ngraphics_preset = ultra\ngraphics_preset_applied = ultra\n",
        )
        .unwrap();
        std::fs::write(
            data.join("controls.ini"),
            "[display]\nfps_limit = 30\nanisotropy = 4\n[latency]\nmode = auto\n",
        )
        .unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "low").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("resolution").map(String::as_str), Some("1280x720"), "{vals:?}");
        assert_eq!(vals.get("fps_limit").map(String::as_str), Some("30"), "{vals:?}");
        assert_eq!(vals.get("aspect").map(String::as_str), Some("16:10"), "{vals:?}");
        assert_eq!(vals.get("hud").map(String::as_str), Some("fit"), "{vals:?}");
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("low"), "{vals:?}");
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn custom_handheld_mode_is_preserved() {
        let data = temp_data("custom_handheld");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = handheld\nresolution = 1920x1080\n\
             [xc3]\ngraphics_preset = custom\ngraphics_preset_applied = custom\n",
        )
        .unwrap();
        std::fs::write(data.join("controls.ini"), "[display]\nfps_limit = auto\n").unwrap();
        let t = table();
        assert_eq!(t.values(&data).get("operation_mode").map(String::as_str), Some("handheld"));
        t.set(&data, "fps_limit", "60").unwrap();
        assert_eq!(t.values(&data).get("operation_mode").map(String::as_str), Some("handheld"));
        assert!(read(&data, "nxrt.ini").contains("operation_mode = handheld"));
        let _ = std::fs::remove_dir_all(&data);
    }

    #[test]
    fn quality_preset_sets_docked_operation_mode() {
        let data = temp_data("singleleftover");
        std::fs::write(
            data.join("nxrt.ini"),
            "[am]\noperation_mode = handheld\nresolution = 2560x1440\n\
             [xc3]\naspect = 16:9\ngraphics_preset = custom\ngraphics_preset_applied = custom\n",
        )
        .unwrap();
        std::fs::write(data.join("controls.ini"), "[display]\nfps_limit = auto\nanisotropy = 16\n").unwrap();
        let t = table();
        t.set(&data, "graphics_preset", "ultra").unwrap();
        let vals = t.values(&data);
        assert_eq!(vals.get("operation_mode").map(String::as_str), Some("docked"), "{vals:?}");
        assert_eq!(vals.get("resolution").map(String::as_str), Some("2560x1440"), "{vals:?}");
        assert_eq!(vals.get("aspect").map(String::as_str), Some("16:9"), "{vals:?}");
        assert_eq!(vals.get("graphics_preset").map(String::as_str), Some("ultra"), "{vals:?}");
        let main = read(&data, "nxrt.ini");
        assert!(main.contains("operation_mode = docked"), "{main}");
        assert!(main.contains("resolution = 2560x1440"), "{main}");
        assert!(!main.lines().any(|l| l.trim() == "operation_mode = handheld"), "{main}");
        let _ = std::fs::remove_dir_all(&data);
    }
}
