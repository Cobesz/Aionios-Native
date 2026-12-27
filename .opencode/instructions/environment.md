# Environment

This file is the agent-facing entry point for local setup, building and running Aionios Native; the detailed reference remains [docs/ENVIRONMENT.md](../../docs/ENVIRONMENT.md) and [docs/BUILD.md](../../docs/BUILD.md). Windows x86-64 remains the primary target; a native Linux x86-64 target and portable AppImage were added (ADR 0002, [docs/LINUX.md](../../docs/LINUX.md)). Linux runners run the repository hygiene checks, Python unit tests and the Linux GitHub Actions release/test job (`.github/workflows/release.yml`, ubuntu-22.04 with clang-18).

---

## Linux build

Install clang-18/LLD, CMake 3.25+, Ninja, pkg-config, `libvorbis-dev libogg-dev libvpx-dev zlib1g-dev`,
`libasound2-dev libpulse-dev libpipewire-0.3-dev` (SDL3 audio) and `libudev-dev libusb-1.0-0-dev` (SDL3 HIDAPI
gamepads; without them controllers such as the Steam Controller are not detected), X11/Wayland dev packages for
SDL3 and for the Tauri launcher `libwebkit2gtk-4.1-dev libgtk-3-dev librsvg2-dev libssl-dev` (Node 22 and Rust
stable). See [docs/BUILD.md](../../docs/BUILD.md#linux-build-and-appimage) and
[docs/LINUX.md](../../docs/LINUX.md). Commands: `tools/build/build-harness.py` for the linux-x64 harness,
`tools/build/build-launcher-linux.sh` for the launcher, `tools/build/build-linux.py` for the AppImage, and
`tools/setup/xc3_setup.py` for `prepare`/`play`. `xc3_setup.py` is platform-aware (Linux binary names, Zig
`x86_64-linux`, static media libs, writable data folder outside the AppImage).

## Prerequisites

| Tool | Version | Notes |
|------|---------|-------|
| PowerShell | 7+ (`pwsh`) | Scripts use `ForEach-Object -Parallel`. |
| Visual Studio Build Tools | 2022+ (MSVC 14.4x, Windows SDK 10.0.2xxxx) | Headers and libraries for `clang-cl`. |
| LLVM / clang-cl | 23.x for releases, 18+ minimum | Also `llvm-lib`, `llvm-objdump`, `llvm-profdata`. |
| CMake + Ninja | CMake 3.25+ (3.28+ recommended) | Builds `xc3_rt.dll` and the runtime tests. |
| Zig | version pinned in `tools/setup/xc3_setup.py` or bundled | Compiles the lift and links `xc3_boot.exe`. |
| Python | 3.12 with `lz4`, `capstone` 5.0.9, `zstandard` | Lifter, setup engine, shader tools and tests. |
| .NET SDK | 10 | Ryujinx-derived shader harness. |
| Vulkan SDK | 1.4+ | `spirv-val`, validation layers, renderer probes. |
| vcpkg | `libvpx`, `libvorbis` (`x64-windows-static`) | Runtime media dependencies; set `VCPKG_ROOT` or `NXRT_*` paths. |
| Node.js + Rust toolchain | current | Tauri launcher (`launcher/`). |
| Git | any | Build stamp from `git describe`. |

Optional environment variables keep their inherited XC2 names: `XC2_ENV` (script that puts tools on `PATH`), `XC2_PYTHON`, `XC2_ZIG`. `XC2_PRESS` scripts controller input for headless runs.

---

## Sources that are not checked in

- `third_party/nxrecomp`: unpack the pinned XC2 release archive rather than cloning upstream; see [docs/BUILD.md](../../docs/BUILD.md).
- Runtime third-party libraries: fetched by CMake `FetchContent` on first configure.
- ASTC transcoder sources: `pwsh -File third_party\fefw-recomp\tools\textures\scripts\fetch_third_party.ps1`.
- Shader harness: `pwsh -File third_party\fefw-recomp\tools\shaders\scripts\setup_ryujinx.ps1`.

---

## Developer build and run

Run from the repository root with absolute paths in scripts:

```powershell
python tools\setup\check-env.ps1
.\tools\build\build.ps1 -LiftOnly
.\tools\build\build-release.ps1
.\tools\run\play.ps1 -Profile xc3dev
.\tools\run\play.ps1 -Profile xc3dev -Headless -Seconds 60
```

Your dump belongs in the git-ignored `xc3\game\{exefs,romfs,dlc\<id>\romfs}`; build output goes to `xc3\build\`. Never commit either tree.

---

## Launcher build

```powershell
pwsh -File tools\build\build-launcher.ps1
```

The release launcher is `launcher\src-tauri\target\release\Aionios.exe`; do not ship a bare `cargo build` executable.

---

## Release package

```powershell
pwsh -File tools\build\build-release.ps1
.\tools\build\make-package.ps1
```

Output lands in `xc3\build\package\`; `make-package.ps1` also regenerates the manifest and runs the private-content check.

---

## CI/CD

GitHub Actions only. `.github/workflows/ci.yml` runs invariant, settings-table, link and Python unit-test checks on Ubuntu. `.github/workflows/cpp-build.yml` builds the runtime, `nxrt_tests` and `xc3_rt.dll` on Windows and (on `ubuntu-22.04` with clang-18) builds `libxc3_rt.so` and runs `nxrt_tests --all` when C++ or CMake files change. `.github/workflows/release.yml` builds the Windows ZIP and Linux AppImage on tags or manual dispatch: its Linux job runs the Python/CI checks and `nxrt_tests` before packaging, then unpacks the AppImage and smoke-tests the embedded RecompLauncher manifest, `AppRun`, root `Aionios` and engine CLI entry points. Releases are packaged locally and uploaded manually; nothing is game-derived.

---

## Operational constraints

1. The game is single-instance and operator-owned; never kill or restart it from automation.
2. Wait about 25 seconds after the game exits before relaunching.
3. The shader cache is append-only.
4. Hook site tables and `.cmd` files must stay pure ASCII.
5. All build outputs, logs, saves and shader caches stay outside git.

---

## Open questions

- Can the Windows build check be made a required status check for the launcher and engine changes too?
- Should `check-env.ps1` be extended to cover the rendering probe toolchain (`dotnet`, `glslangValidator`)?
