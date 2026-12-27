# Domain: Settings

Settings are split across two runtime files plus the launcher's own file, and one table describes the launcher options. The same F1 menu reads and writes the same keys as the launcher.

---

## Fields

| File | Read by | Holds | Gate |
|------|---------|-------|------|
| `nxrt.ini` | Runtime (`runtime/src/**`) | Rendering switches, media, memory, filesystem, game toggles | `config/keys.tsv` + `tools/ci/config_table.py --check` |
| `controls.ini` | Play layer (`runtime/src/gfx/play/**`) | Window, resolution, upscale, audio, HDR, input, menu settings | `tools/ci/check_play_settings.py` |
| `launcher.ini` | Launcher only | Launcher behavior and show/hide options | Launcher schema |
| `launcher/settings.json` | Launcher and manifest generator | Option definitions: id, label, file, section/key, choices, default, group, advanced | `gen_launcher_manifest.py --check` |
| `config/keys.tsv` | CI and config doc generator | Every runtime key row | `config_table.py --check` |
| `config/nxrt.ini.in` | Install template | Defaults written by setup | `check_install_template.py` |

---

## Relationships

- The **launcher** writes `nxrt.ini`/`controls.ini`/`launcher.ini` and projects its table into `recomplauncher.json`.
- The **F1 menu** (`play_ui.cpp`) mirrors the launcher table under the same names and keys.
- The **setup engine** writes `nxrt.ini` from the install template on prepare.

---

## Rules and invariants

- A new runtime key needs a `keys.tsv` row, regenerated `runtime/docs/CONFIG.md`, and an install-template/default review.
- A new or changed launcher option must be updated in both `launcher/settings.json` and the F1 card.
- `tools/tests/settings_smoke.py` must pass for a new option's log line.
- Developer-only switches (for example `[xc3] no_aggro`, `[xc3] grass_native`) are documented as such.

---

## Lifecycle

Defaults in template/table -> launcher or F1 writes -> runtime reads at start or live via the play layer -> smoke test verifies the log line.

---

## Open questions

- Should settings gain a migration layer for users updating from older releases?
