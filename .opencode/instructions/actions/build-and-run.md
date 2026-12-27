# Action: Lift, Build and Run Locally

This workflow takes a developer checkout plus a local game dump to a running developer build: lift the seven ExeFS modules, build the DLL executable split, then launch through the `xc3dev` profile.

---

## Trigger

A developer runs the build scripts from the repository root on Windows. Not a user-facing release path; players use the setup engine instead.

---

## Flow

### Step 1 — Prepare data and dependencies
One-time: unpack `third_party/nxrecomp` as pinned in `tools/setup/deps.lock.json`, fetch ASTC transcoder sources and the shader harness, and place the ExeFS/romfs/DLC tree under the git-ignored `xc3/game/`.

### Step 2 — Lift
`.\tools\build\build.ps1 -LiftOnly` copies `xc3/recomp/xc3ns2/config.py` into `third_party/nxrecomp`, lifts the modules with nxrecomp using `xc3/sites/sites-<module>.txt`, and writes C++ into `xc3\build\lift`. It also produces `guest-symbols.names`.

### Step 3 — Build the split
`.\tools\build\build-release.ps1` builds `xc3_rt.dll` with CMake + clang-cl into `xc3\build\release\dll`, compiles the lift and links `xc3_boot.exe` with Zig, and optionally bundles Python and the shader harness.

### Step 4 — Run
`.\tools\run\play.ps1 -Profile xc3dev` reads `config/profiles/xc3dev.ini` and starts `xc3_boot.exe` with logs in `work\logs-xc3\`. Use `-Headless -Seconds 60` for a scripted run.

---

## External tools called

| Tool | Why |
|------|-----|
| nxrecomp (`python -m nxrecomp lift`) | Translates ARM64 modules into C++. |
| CMake + Ninja + clang-cl + MSVC | Builds `xc3_rt.dll`. |
| Zig | Compiles lifted translation units and links `xc3_boot.exe`. |
| PowerShell 7 | Runs the build and run scripts. |

---

## Files written

| Path | Operation | Notes |
|------|-----------|-------|
| `xc3/build/lift/`, `xc3/build/release/` | create/update | Git-ignored build outputs. |
| `work/logs-xc3/`, `work/save-xc3/` | create/update | Git-ignored profile data. |

---

## Operational constraints

- Never commit `xc3/game/`, `xc3/build/` or `work/`.
- The game is single-instance; linking fails while it runs and relaunch should wait about 25 seconds.
- Hook site tables and `.cmd` files stay ASCII.
- A release build must be created with `build-launcher.ps1` and `make-package.ps1`, not raw build outputs.

---

## Open questions

- Should `-SkipDll`/`-SkipExe` usage recipes be documented in a short table here?
