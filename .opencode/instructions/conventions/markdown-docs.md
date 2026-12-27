# Documentation and Markdown Conventions

These conventions apply to `docs/`, `.opencode/instructions/`, `AGENTS.md`, `README.md` and any Markdown added to the repository. Documentation is part of the change: update it alongside the code it describes.

---

## General rules

### Structure
- Every file in `.opencode/instructions/` starts with a `#` title, a one-paragraph summary and ends with `## Open questions`.
- Canonical user/developer docs live under `docs/`; `.opencode/instructions/` summarizes and links to them instead of duplicating long tables.
- ADRs use the format in [adr/0001-record-architecture-decisions.md](../adr/0001-record-architecture-decisions.md): Title, Status, Context, Decision, Consequences, Open questions. Accepted ADRs are immutable.

### Links and paths
- Use relative Markdown links to tracked files or directories; `python tools/ci/check_links.py` checks that they resolve.
- Do not write personal paths, private folder references (`docs/internal`), maintainer workspace paths or build-machine-specific locations. `tools/ci/check_invariants.py` rejects them.
- Link to external projects only when needed for provenance or credits.

### Content rules
- Never include game bytes, addresses that only make sense with game data, shader hashes derived from the game, keys or lifted code.
- Keep claims measurable: name the build or commit and the scene for performance numbers; state what was not verified.
- Keep `.editorconfig` formatting: UTF-8, LF, two-space indent for Markdown/JSON/YAML.

### Documentation gates
- Settings changes require synced docs (`docs/SETTINGS.md`, `runtime/docs/CONFIG.md`, `launcher/settings.json`, manifest).
- Build or workflow changes require checking `docs/BUILD.md`, `docs/ENVIRONMENT.md` and the matching `.opencode/instructions/` page.
- Run `python tools/ci/check_links.py` and `python tools/ci/check_invariants.py` before committing.

---

## Open questions

- Should `markdownlint` be run in CI on `docs/` and `.opencode/instructions/`?
