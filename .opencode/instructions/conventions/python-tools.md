# Python Tool Conventions

These conventions apply to Python under `tools/` and `launcher/` helper scripts. Python tools are expected to run without a game dump unless they explicitly operate on one, and to stay compatible with Python 3.12 and the pinned packages in `tools/setup/deps.lock.json`.

---

## General rules

### Dependencies
- Use the standard library first. Third-party packages are limited to pinned ones (`lz4`, `capstone` 5.0.9, `zstandard`, optional `unicorn`/`pyelftools`).
- Import the embedded/lifter modules only where needed; repository CI runs without them.

### Structure and CLI
- Provide `argparse`-based CLIs with `--help` text and deterministic exit codes.
- Use `pathlib` for paths and explicit encodings when reading text files (`encoding="utf-8"` unless a format requires otherwise).
- Shared parsing helpers belong in their tool folder (`tools/shader/cache`, `tools/mods`, `tools/ci`) and are tested from `tools/tests`.

### Error handling
- Report actionable errors (missing archive, wrong game version, unsupported record) and return non-zero; never silently swallow failures.
- Respect RecompLauncher output protocol in `xc3_setup.py`: `progress <0..1> <text>`, `wrong-input game <reason>`, then reason before exit.

### Safety and invariants
- Never delete or rebuild the shader cache; tools append only missing entries.
- Never write derived game files into tracked paths; outputs go to the configured data folder or git-ignored scratch trees.
- Do not embed personal or maintainer paths, and do not print secrets.

### Tests
- Pure helpers get a `test_*.py` under `tools/tests/`; run `python -m unittest discover -s tools/tests -p "test_*.py" -v`.

---

## Open questions

- Should Python code be checked with a formatter/linter such as `ruff` in CI?
