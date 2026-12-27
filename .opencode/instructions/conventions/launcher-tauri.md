# Launcher (Tauri) Conventions

These conventions apply to `launcher/`: the Tauri 2 wrapper (`src-tauri/src/*.rs`), the page (`src/main.js`, `src/style.css`), the settings table (`launcher/settings.json`) and the generated root `recomplauncher.json`.

---

## General rules

### Thin launcher
- Keep game-specific and live toggles out of the launcher; live features belong in the in-game F1 overlay. The launcher should stay a setup, play, settings and folders shell over `engine/xc3_setup.py`.
- Window mode and command mode (`--prepare`, `--play`, `--shaders`, `--set`, `--get-settings`, `--import-save`, `--list-mods`, `--mod`) must call the same engine.

### Settings table
- `launcher/settings.json` is the single source for option ids, labels, help, file (`main`, `controls`, `launcher`), section/key, choices/range, defaults, groups and advanced flags.
- Regenerate `recomplauncher.json` with `python tools/build/gen_launcher_manifest.py` (or `--check`) after changing settings.
- Validate every value written against the schema; keep F1 menu choices identical.

### Rust side (`src-tauri/src/`)
- Separate concerns by existing modules: `ini.rs`, `settings.rs`, `mods.rs`, `saves.rs`, `main.rs`.
- Never embed builder paths or personal data in user-visible strings; the release build uses `build-launcher.ps1` to strip builder paths and embed the page.

### Frontend (`src/`)
- Plain JavaScript/CSS with no heavy framework; follow existing page structure and styles.
- Only write under the configured data folder (`recompdata` or `RECOMPLAUNCHER_DATA`).

### Builds and packaging
- Release builds must come from `pwsh -File tools/build/build-launcher.ps1`; a bare `cargo build` is a development build that loads from localhost and leaks paths.
- Packaging is driven by `tools/build/make-package.ps1`.

---

## Open questions

- Should launcher option changes be covered by a JSON schema test in `tools/tests`?
