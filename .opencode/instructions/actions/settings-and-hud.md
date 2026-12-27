# Action: Change Settings and Edit the HUD

This workflow covers adding or changing runtime keys, launcher options, F1 menu cards and the in-game HUD/menu editor layout.

---

## Trigger

- Developer adds a runtime `config_get_*` key, an F1 setting, an install template entry or a launcher option.
- Player changes options in the launcher, the F1 menu or the HUD editor.

---

## Flow

### Step 1 — Settings sources of truth
- Runtime keys: `config/keys.tsv`, read by `config_get_*` and documented in `third_party/fefw-recomp/runtime/docs/CONFIG.md`.
- Play-layer settings: `controls.ini`, written by the F1 settings page.
- Launcher options: `launcher/settings.json`; `gen_launcher_manifest.py` projects them into root `recomplauncher.json`.
- Install template: `config/nxrt.ini.in`.

### Step 2 — Gate checks
Run `config_table.py --emit` after key changes, then `config_table.py --check`, `check_play_settings.py`, `check_install_template.py`, `check_profiles.py --check`, and `gen_launcher_manifest.py --check`.

### Step 3 — F1 menu parity
The in-game F1 menu shows the same options under the same names and reads/writes the same keys as the launcher. Update both `launcher/settings.json` and the corresponding card in `runtime/src/gfx/play/play_ui.cpp` when choices change.

### Step 4 — HUD editor
The F1 Display -> Edit HUD editor moves, resizes, fades and hides HUD parts and menu panels; layout is stored in `[xc3] hud_custom` for sharing and saved as changes are made.

---

## External tools called

| Tool | Why |
|------|-----|
| `tools/ci/config_table.py` | Generates/checks `docs/CONFIG.md` from `keys.tsv`. |
| `tools/build/gen_launcher_manifest.py` | Checks or writes `recomplauncher.json`. |
| `tools/tests/settings_smoke.py` | Verifies a launcher option reaches the runtime log. |

---

## Files written

| Path | Operation | Notes |
|------|-----------|-------|
| `config/keys.tsv` | update | Gate for runtime keys. |
| `third_party/fefw-recomp/runtime/docs/CONFIG.md` | regenerate | Via `config_table.py --emit`. |
| `launcher/settings.json` | update | Launcher options table. |
| `recomplauncher.json` | regenerate | Via `gen_launcher_manifest.py`. |
| `config/nxrt.ini.in` | update | Default runtime configuration template. |
| `nxrt.ini`, `controls.ini`, `launcher.ini` | runtime | Player/developer settings files. |

---

## Error cases

| Condition | Behavior |
|-----------|----------|
| Key added without updating `keys.tsv` / `CONFIG.md` | `config_table.py --check` fails CI. |
| Launcher and F1 choices diverge | `check_play_settings.py` or manifest check fails. |
| Runtime key only changed in one file | CI or runtime settings smoke test catches mismatch. |

---

## Open questions

- Should HUD layout strings have a public schema/version to protect saved layouts across releases?
