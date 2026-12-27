# Linux target and portable AppImage

**Status:** Accepted

## Context

Aionios Native builds and runs on Windows x86-64 only: the runtime (`third_party/fefw-recomp/runtime`)
requires Win32, its CMake project fails when `NOT WIN32`, the stub and lifted code link an import library into
`xc3_boot.exe` / `xc3_rt.dll`, the setup engine and build scripts name `.exe` files and download Windows tools
(Python, shader harness, `spirv-val`, Zig), and the Tauri launcher has Windows-specific branches (`winreg`,
`taskkill`). The request is a native Linux build that ships as a portable AppImage containing the whole program
(launcher, setup engine, runtime, tools), keeps every feature, and runs on Bazzite, a Steam Machine and a Steam
Deck from the player's own `.nup`. The repository invariants still hold: no game data is shipped, the shader
cache stays append-only, and the game is operator-owned and single-instance.

## Decision

1. Add native Linux x86-64 as a second target built from the same sources, keeping Windows untouched behind
   platform guards and shims. The process split stays: `xc3_boot` (ELF, stub plus the player's lifted code,
   built on the player's PC) links `libxc3_rt.so` (runtime and boot code, prebuilt and shipped in the AppImage).
   Both halves keep the build-stamp check.
2. Port the runtime with a hybrid platform layer: an internal POSIX shim implements the low-level primitives the
   runtime already uses (`VirtualAlloc`/`VirtualProtect`, sync, threads, files, clocks, dynamic loading) over
   `mmap`/`pthread`/futex, while display, audio, input, telemetry and the Windows-only graphics extras get
   targeted Linux implementations. Every edit under `third_party/fefw-recomp/` is recorded in `MODIFICATIONS.md`.
3. Keep the full feature set. Each Windows-only backend gets a Linux counterpart or, where no native Linux
   runtime exists (notably NVIDIA Streamline/DLSS), keeps the setting visible and reports it as unavailable on
   Linux the way it already reports unsupported hardware on Windows. FSR, NIS, TAAU, HDR, hardware decode
   (VA-API/Vulkan Video), audio (PipeWire/PulseAudio through SDL3 or a native backend), HD rumble, hardware
   telemetry and the F1 overlay/editor stay.
4. Ship a portable AppImage built in an older-glibc container (glibc baseline fixed in `tools/build/`), with
   `AppRun` setting `LD_LIBRARY_PATH`/`WEBKIT` paths and rpath `$ORIGIN` on the shipped library. It bundles the
   launcher, the setup engine, the runtime, the Python side, the shader harness, `spirv-val` and the tools;
   anything not shipped is downloaded only on request with a pinned SHA-256 (as Zig already is on Windows).
   User data (`recompdata`) stays outside the read-only AppImage mount.
5. Validate in stages on Bazzite first, then SteamOS (Steam Deck) and the Steam Machine, using the existing
   headless/scripted checks where possible. The plan, coverage matrix and risks live in
   [docs/LINUX.md](../../../docs/LINUX.md).

## Consequences

- Windows and Linux share one source tree; platform code is separated behind `#ifdef _WIN32` plus an internal
  `nxrt` OS layer, and the Windows build path must keep working after every Linux change.
- New Linux-only files live under existing tool families (`tools/build/`, `tools/setup/`, `launcher/`); no new
  top-level tree is needed.
- The setup engine becomes platform-aware (`xc3_setup.py` binary names, data paths, bundled-tool directories);
  the build path gains a Python/Linux driver beside the PowerShell scripts rather than duplicating them.
- `third_party/fefw-recomp/MODIFICATIONS.md` grows for every runtime edit.
- CI adds a Linux build/test job (no game data): compile `libxc3_rt.so`, run `nxrt_tests`, run Python checks.
- Docs to update when the port lands: `README.md`, `docs/BUILD.md`, `docs/ENVIRONMENT.md`,
  `docs/QUICKSTART.md`, `docs/SETTINGS.md`, `docs/TROUBLESHOOTING.md`, `tools/setup/README.md`, `AGENTS.md` and
  the `.opencode/instructions/` pages.

## Implementation notes (2026-12-24)

- The Linux target, POSIX Win32 shim (`third_party/fefw-recomp/runtime/platform/linux/`), portable fixes, setup
  engine changes, AppImage builder (`tools/build/build-linux.py` + `tools/build/linux/`) and the release workflow
  (`.github/workflows/release.yml`) are implemented and documented in [docs/LINUX.md](../../../docs/LINUX.md).
- Verified on Bazzite (AMD RX 9070 XT, RADV): the engine's full `prepare` from a retail 3.0.0 `.nup`, headless play
  at 60 fps during load with SDL3 audio, title screen/menu input and screenshots; `nxrt_tests --all` passes on Linux
  (Windows-only host cases skip); Python tool tests pass. The Ubuntu 22.04 build keeps the glibc 2.35 baseline.
- Known gaps: VAMM pool mirroring defaults off on Linux (`[memory] vamm_write_watch`), so alias-window pools are read
  in place (correct, ~42 fps title on the discrete test card); DLSS/Streamline/frame generation/HD Rumble/Media
  Foundation are unavailable stubs; windowed play/F1 and the Steam Deck/Machine hosts still need validation; the
  Tauri launcher needs the host WebKitGTK 4.1 libraries; host ELF map symbolisation is still open.
- Advertising on NVIDIA Streamline, frame generation and Linux hardware decode remains future work as listed in the
  ADR's open questions; nothing in this note changes the target decisions above.

## Open questions

- Which glibc baseline should the AppImage target (Ubuntu 22.04's 2.35 covers Bazzite and SteamOS 3, but is it
  the oldest base that still has clang 18+/CMake 3.28)?
- Can the Tauri launcher rely on the host's `webkit2gtk-4.1`, or must WebKitGTK be bundled for immutable
  Bazzite/SteamOS installs? Verify in the first packaging spike.
- What is the Linux story for DLSS/Streamline and FFX frame generation: native NVIDIA/AMD backend, or
  unavailable-with-explanation until an upstream Linux runtime exists?
- Should the Linux build use clang + libc++ (matching Zig's default) or keep the runtime C++ ABI strictly at a
  C boundary?
- Is a separate Linux PGO profile worth collecting after functional parity?
