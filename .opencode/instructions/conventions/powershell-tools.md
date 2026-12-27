# PowerShell and Tool Script Conventions

These conventions apply to `tools/**/*.ps1`, `tools/**/*.cmd` and build or run commands written in documentation. The scripts drive the Windows toolchain and must remain safe on a developer machine holding game data.

---

## General rules

### Environment and paths
- Use PowerShell 7 (`pwsh`); Windows PowerShell 5.1 lacks features the scripts rely on.
- Prefer absolute paths in scripted build and run commands because several scripts change directory part-way through.
- Toolchain lookup order is: environment overrides (`XC2_ENV`, `XC2_PYTHON`, `XC2_ZIG`), bundled copies in `third_party/fefw-recomp/game-build/release/zig`, then `PATH`.
- Build outputs, logs and scratch go outside tracked paths (`xc3/build`, `work`), never into source trees.

### Encoding and line endings
- Hook site tables and `.cmd` files must be pure ASCII; cmd files use CRLF.
- Keep `pwsh -NoProfile` in CI and documented commands.

### Safety
- The game is single-instance and operator-owned: scripts must not kill or restart it.
- Never `git add -A`; stage by path. Never commit `xc3/game/`, `xc3/build/`, `work/` or `docs/internal/`.
- Scripts that automate runs must use the configured profile/exe and leave settings files unchanged afterwards unless explicitly asked.

### Structure
- Shared logic belongs in the existing tool families (`tools/build`, `tools/run`, `tools/setup`, `tools/shader`, `tools/mods`, `tools/ci`, `tools/tests`) and is registered in `tools/README.md`.
- Do not add one-off scripts under `tools/`; a new top-level entry also requires review by `tools/ci/check_invariants.py`.

---

## Open questions

- Should PowerShell scripts be linted (PSScriptAnalyzer) in CI?
- Should all scripts accept a common `-DryRun` switch for machine-wide operations?
