# Testing

Testing in Aionios Native is layered by what can run without game data: fast repository and Python tool tests on every change, Windows and Linux CMake builds and runtime unit tests for C++ changes, deterministic renderer probes for pure graphics helpers, and operator-run scripted game runs for end-to-end validation. On Linux build `nxrt_tests` with `-DNXRT_BUILD_TESTS=ON -DNXRT_BUILD_GFX=ON -DNXRT_BUILD_GAMES=ON` and run `nxrt_tests --all`; the Linux `cpp-build.yml` job runs this on C++/CMake changes, and `release.yml` runs it (plus the Python/CI checks) before packaging, then unpacks and smoke-tests the AppImage's RecompLauncher manifest and CLI entry points before upload.

---

## Repository and CI checks

Run these before committing; they also run in `.github/workflows/ci.yml`:

```bash
python tools/ci/check_invariants.py
python tools/ci/check_links.py
python tools/ci/config_table.py --check
python tools/ci/check_play_settings.py
python tools/ci/check_install_template.py
python tools/ci/check_profiles.py --check
python tools/build/gen_launcher_manifest.py --check
python -m unittest discover -s tools/tests -p "test_*.py" -v
```

On Windows, install the local hooks with `pwsh -File tools/ci/install-git-hooks.ps1`.

---

## Python tools and tests (`tools/tests/`)

### Runner
Standard library `unittest`, discovered with `-s tools/tests -p "test_*.py"`.

### File placement
Tests are separate files under `tools/tests/`, named `test_<area>.py`, matching the tool modules they import. No game files are required; synthetic data (shared prefixes, generated archives) is used.

### What is covered
- CI helpers and invariant guards (`test_tools_ci.py`).
- Mod, model-conversion, setup, INI, shader-record and inventory helpers.
- Tool-level behavior that must stay deterministic on Linux and Windows.

---

## C++ runtime tests (`third_party/fefw-recomp/runtime/tests/`)

### Runner
CMake target `nxrt_tests` with registered CTest groups (`nxrt_tests.exe <group>` or `--all`). CI configures with `-DNXRT_BUILD_TESTS=ON` on Windows, builds `nxrt_tests`, and runs `build/ci/nxrt_tests.exe`.

### What to test
Pure decision logic should live in runtime-independent headers (for example `nvn_bind_plan.h`, `nvn_pool_policy.h`, `tl_counts.h`) so it can be tested on the CPU without Vulkan or the game. Every fix to rendering, memory, timing or media behavior should add a regression test where the code can be isolated.

### Graphics shell
`nxrt_gfx_tests` carries graphics-specific groups; the renderer probes are separate (next section).

---

## Host and renderer probes (`tools/tests/`)

- Pure-CPU C++ probe sources compile standalone; `python tools/tests/run_renderer_checks.py` builds and runs them in a temporary directory. Use `--gpu` for Vulkan stream-out probes that require a GPU.
- `dotnet build third_party/fefw-recomp/tools/shaders/harness/SpirvHarness.csproj -c Release` builds the shader harness.
- `pwsh -NoProfile -File tools/tests/test_shader_optimizer.ps1` runs optimizer regression cases.
- Pure gameplay helpers such as `test_lifted_vectors.cpp`, `test_prompts.cpp` and `test_geometry_xfb.cpp` are built by the same probe script or checked at integration time.

---

## Scripted game runs (operator-owned)

These require a prepared install and game data and must not be run by automation that kills or restarts the operator's game instance:

- `python tools/tests/settings_smoke.py --install <dir> --set key=value --expect "<log text>"` sets launcher options, runs headlessly, checks log lines, and restores the settings files.
- `python tools/tests/render_bench.py --install <dir> --runs 3 --target 5.0` measures render-thread frame time and can capture fixed frames for comparison.
- `python tools/tests/run_renderer_checks.py --gpu` additionally needs the Vulkan SDK and staged runtime dependencies.

Detailed routes, environment switches (`NXRT_PLAY_SELFTEST`, `NXRT_NVN_SHOT_FRAMES`, `XC2_PRESS`) and results are in [docs/RENDERER-VALIDATION.md](../../docs/RENDERER-VALIDATION.md).

---

## Shared principles

1. Test observable behavior, not internal implementation details.
2. Tests must run without a game dump wherever possible.
3. Never commit captures, saves, logs or anything derived from game data.
4. Add a regression test for every bug fix that can be expressed without the game running.
5. Tests must be deterministic; avoid unseeded time or randomness.

---

## Open questions

- Should a coverage threshold be enforced for `tools/tests`?
- Should the standalone probe sources be wired into CI on Windows?
