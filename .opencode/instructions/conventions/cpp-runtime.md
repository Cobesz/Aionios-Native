# C++ and CMake Conventions

These conventions apply to `xc3/src/`, `xc3/release/` and `third_party/fefw-recomp/runtime/` (including the `xc3ns2` game profile). The runtime fork is upstream-derived, so match its local style and record every edit in `MODIFICATIONS.md`.

---

## General rules

### Standard and runtime
- C++20, compiled with `clang-cl` and linked with native Windows x64 targets only.
- Static MSVC runtime (`/MT`) is required so players need no Visual C++ Redistributable.
- Builds use CMake 3.25+ with Ninja; do not add literal machine paths to any `CMakeLists.txt`. Locate media libraries via `VCPKG_ROOT` / `NXRT_LIBVPX_ROOT` / `NXRT_VORBIS_ROOT` in `runtime/cmake/media_deps.cmake`.

### Typing and structure
- Keep title-specific behavior in `xc3/src` or the `xc3ns2` game profile, not in generic runtime code.
- Put pure decision logic in Vulkan-independent headers so host tests can cover it (`nvn_bind_plan.h`, `nvn_pool_policy.h`, `tl_counts.h`).
- Prefer existing helper abstractions and descriptor tables (for example `GameToggle` / `GameDefaults`) over hardcoded keys in generic UI.

### Error handling and diagnostics
- Log with the runtime logging macros (`NXLOG_*`); avoid unconditional dereferences of guest pointers in log arguments because arguments evaluate regardless of log level.
- Add or extend the relevant `nxrt.ini` diagnostic switch in `runtime/docs/CONFIG.md` when adding a new one, through `config/keys.tsv`.

### Licensing and modification notices
- Keep the `SPDX-License-Identifier: GPL-3.0-or-later` header on project sources where present.
- Every behavioral change under `third_party/fefw-recomp/` must be added to `third_party/fefw-recomp/MODIFICATIONS.md` with date, files and reason.

### Configuration keys
- New runtime keys are added to `config/keys.tsv`, read through the config helpers, and reflected in an install-template row if needed.
- F1 menu and launcher choices must stay in sync (see [actions/settings-and-hud.md](../actions/settings-and-hud.md)).

### Formatting
- Follow `.editorconfig`: UTF-8, LF, four-space indentation for C/C++, final newline, no trailing spaces.
- Comments in this project often explain a measured reason or a game-specific address; preserve those explanations when editing nearby code.

---

## Open questions

- Should the runtime fork move to a stricter compiler warning policy than `/W3`?
- Should ADRs replace the long explanation paragraphs inside `MODIFICATIONS.md` over time?
