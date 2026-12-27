# Action: Prepare a Player Install and Package a Release

This workflow covers the player-facing setup path (`.nup` to playable game) and the maintainer path that produces the portable release ZIP.

---

## Trigger

- Player: runs `Aionios.exe` window mode, or RecompLauncher calls `Aionios.exe --prepare/--play`.
- Maintainer: runs the release packaging scripts.

---

## Flow

### Setup engine stages (`tools/setup/xc3_setup.py`)
1. `check` — reads the `.nup` table and verifies `exefs/main` build id 3.0.0 plus the data add-on.
2. `tools` — downloads the pinned Zig archive when `--fetch-zig` is given and absent.
3. `extract` — streams all files with SHA-256 checks into `cache/game/` (about 32 GB).
4. `lift` — runs nxrecomp with game `xc3ns2` and the sdk/rtld hook sites.
5. `compile` — Zig compiles each translation unit.
6. `link` — links `bin/xc3_boot.exe` against `runtime/xc3_rt.lib`.
7. `shaders` — builds the shader cache from the archives via `tools/shader/cache`.
8. `config` — writes `nxrt.ini`, `save/`, `logs/`.

Each stage records inputs in `<data>/build.json`; `complete` is written last, and `play` re-runs `prepare` if the release changed.

### Release packaging
1. `pwsh -File tools/build/build-launcher.ps1` builds the stripped Tauri release executable.
2. `.\tools\build\build-release.ps1` produces the runtime DLL, map, import library, bundled Python and shader harness.
3. `.\tools\build\make-package.ps1` regenerates `recomplauncher.json`, runs private-content checks, assembles `xc3/build/package/Aionios-Native-v<ver>-Windows-x64` and zips it.

---

## External services called

| Service | Why |
|---------|-----|
| ziglang.org | Setup downloads the pinned Zig archive when `--fetch-zig` is used. |
| NVIDIA Streamline release (HTTP range requests) | On demand, when DLSS/frame generation is selected. |
| GitHub releases (manual) | Maintainer uploads packaged ZIPs. |

---

## Database / state writes

| Path | Operation | Notes |
|------|-----------|-------|
| `<data>/cache/game/` | create | Unpacked `.nup` contents. |
| `<data>/build.json` | update | Stage fingerprints and completion. |
| `<data>/bin/xc3_boot.exe` | create/update | Player-built game executable. |
| `<data>/cache/shaders/spirv/` | append | Translated shader cache. |
| `xc3/build/package/` | create/update | Release output, git-ignored. |
| `recomplauncher.json` | overwrite | Generated from `launcher/settings.json`. |

---

## Error cases

| Condition | Behavior |
|-----------|----------|
| Wrong game version in `.nup` | `wrong-input game <reason>` and non-zero exit. |
| Stopped build | `prepare` resumes from recorded stage state. |
| Missing Zig without `--fetch-zig` | Stops and says so. |
| Release newer than install after updating | `play` runs `prepare` without downloads; exits 4 if it cannot finish. |
| DLSS download failure | Runtime falls back to built-in temporal upscaler. |

---

## Open questions

- Should the release pipeline ever be automated in CI, given it needs a player-owned dump?
