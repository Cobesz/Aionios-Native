# Architecture

Aionios Native statically recompiles *Xenoblade Chronicles 3 — Nintendo Switch 2 Edition* 3.0.0 (program `040074F013262001`) to a native Windows x86-64 program that renders through Vulkan. The game's seven Switch modules are lifted to C++ ahead of time and split into a player-built executable plus a generic runtime DLL; no game code or data is ever shipped by this repository.

---

## System Overview

```
your .nup dump
   │ tools/setup/xc3_setup.py prepare      (player path; a release ships the same engine)
   ▼
cache/game/{exefs,romfs,dlc/<id>/romfs}
   │ nxrecomp lift (xc3/recomp/xc3ns2/config.py + xc3/sites/)
   ▼
lifted C++  ──Zig──▶ xc3_boot.exe (stub + lifted game code, no runtime)
                           │ imports
third_party/fefw-recomp    ▼
  kernel, services, NVN/NVN2 replay ──lives in──▶ xc3_rt.dll (boot code in xc3/src + runtime)
                           │ NVN stream
                           ▼
                       Vulkan ──▶ SPIR-V cache (tools/shader/cache, keyed by shader hash)
```

The two halves deliberately never mix: `xc3_rt.dll` contains the runtime and boot code but no game code, while `xc3_boot.exe` contains the lifted game code and links against the DLL. Both carry the same build stamp. The canonical description is [docs/ARCHITECTURE.md](../../docs/ARCHITECTURE.md).

---

## Applications

### Lifted game executable (`xc3_boot.exe`)
A thin stub (`xc3/src/xc3_stub.cpp`, `xc3_modules.h`) plus the C++ emitted by nxrecomp from the user's own ExeFS. Built on the player's PC by Zig; linked against `xc3_rt.lib`. Hooks registered in `xc3/src/xc3_boot.cpp` fire at addresses listed in `xc3/sites/sites-<module>.txt`. Hook tables stay public because they are addresses and names only; any `patch` lines carrying game bytes belong in the git-ignored `xc3/build/sites-<module>.txt`.

### Runtime DLL (`xc3_rt.dll`, CMake project `xc3/release`)
Built with CMake + clang-cl from `xc3/src` (game boot code, HUD, helpers, audio shims) and `third_party/fefw-recomp/runtime`. Provides Switch kernel services, IPC services, display/input/audio, and an NVN/NVN2 command-stream replay layer over Vulkan. Game-specific title logic lives in `runtime/games/xc3ns2`. Changes to vendored runtime files must be recorded in `third_party/fefw-recomp/MODIFICATIONS.md`.

### Setup engine (`tools/setup/xc3_setup.py`)
The single path from a `.nup` to a playable install: check, tools (optional Zig download), extract, lift, compile, link, shaders, config. It records stage state in `<data>/build.json` so runs resume, and emits `nxrt.ini`. Releases ship it as `engine/xc3_setup.py`. See [tools/setup/README.md](../../tools/setup/README.md).

### Launcher (`launcher/`, `Aionios.exe`)
A Tauri 2 app (Rust in `launcher/src-tauri/src/`, vanilla JS/CSS in `launcher/src/`). Window mode offers setup, play, settings and folders; command mode (`--prepare`, `--play`, `--shaders`, `--set`, etc.) is used by RecompLauncher through the generated root `recomplauncher.json`. Its options are described once in `launcher/settings.json`.

### Shader pipeline (`tools/shader/cache/`)
Extracts NVN2 shader records from the game's archives (`bf3.ard`, four DLC archives), translates them offline to SPIR-V through the Ryujinx-derived harness, and stores the result keyed by shader hash. The cache is append-only and receives run-time-only shaders through `NXRT_NVN_DUMP_MISSING`. See [tools/shader/cache/README.md](../../tools/shader/cache/README.md).

### Tooling (`tools/`)
Build, run, setup, shader, mod, analysis, CI and test scripts. See [tools/README.md](../../tools/README.md).

---

## Data Model (core entities)

| Entity | Description |
|--------|-------------|
| Game dump | The user's `.nup` and its unpacked ExeFS/romfs/DLC tree, always git-ignored. |
| Lift | C++ and build metadata derived from ExeFS by nxrecomp; lives in `xc3/build/lift` or `cache/build/lift`. |
| Runtime configuration | `nxrt.ini` (runtime keys, gated by `config/keys.tsv`) and `controls.ini` (play layer settings). |
| Shader cache | Append-only SPIR-V programs under `<data>/cache/shaders/spirv` or `xc3/build/boot/shader_cache/spirv`. |
| Mod | Folder under `recompdata/mods` with optional romfs, exefs patches, cheats and Switch 1 model conversions. |
| Save data | Player saves in `recompdata/save`, or `work/save-xc3` for the developer profile. |
| Release package | `Aionios.exe`, engine, runtime DLL/lib/map, bundled Python, shader harness, `recomplauncher.json`; never game-derived files. |

---

## Infrastructure

There is no hosted service or cloud infrastructure. CI runs on GitHub Actions: `ci.yml` executes repository hygiene, Python unit tests and settings-table checks on Ubuntu; `cpp-build.yml` runs CMake builds and `nxrt_tests` on Windows when C++ or CMake changes. Builds and releases are produced locally on Windows with the toolchain in [docs/BUILD.md](../../docs/BUILD.md); players build the game-derived half on their own PC.

---

## Open questions

- Should the runtime fork ever be split into its own repository, or remain vendored with `MODIFICATIONS.md`?
- Which additional machines (AMD/Intel) are needed before renderer validation can be declared representative?
