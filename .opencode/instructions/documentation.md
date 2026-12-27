# Documentation Guide

Project documentation is split between the canonical user/developer docs under `docs/` and the agent guidance under `.opencode/instructions/`. Both must be updated in the same change as the code they describe; stale docs are worse than no docs.

---

## Directory layout

```
docs/                                canonical user and developer documentation
.opencode/instructions/
  ARCHITECTURE.md                    high-level system overview
  documentation.md                   this file
  environment.md                     local setup, build, run, deploy
  testing.md                         testing strategy and commands
  actions/                           one .md per major workflow
  adr/                               Architecture Decision Records
  conventions/                       language / tooling conventions
  domain/                            one .md per core domain concept
AGENTS.md                            top-level agent instructions and ground rules
opencode.json                        wires the instruction globs into OpenCode
```

Canonical project docs remain the source of truth for build and player-facing details in [`docs/`](../../docs/). The `.opencode/instructions/` tree summarizes the same system for agents and links back to the canonical pages rather than duplicating long tables.

---

## File conventions

Every instruction file must contain at minimum:

1. A `#` title.
2. A one-paragraph summary immediately below the title.
3. An `## Open questions` section at the bottom.

Relative links must resolve to tracked files; `python tools/ci/check_links.py` enforces this. Do not add personal paths, private folder references or game-derived content.

---

## When to create or update a doc

| Situation | Action |
|-----------|--------|
| Adding a user-facing feature or workflow | Create / update `.opencode/instructions/actions/` |
| Changing a domain concept or data format | Create / update `.opencode/instructions/domain/` |
| Significant architectural decision | Add an ADR under `.opencode/instructions/adr/` |
| New coding convention | Add / update `.opencode/instructions/conventions/` |
| Setup, build or diagnostics change | Update `.opencode/instructions/environment.md` and `docs/ENVIRONMENT.md` / `docs/BUILD.md` |
| Testing strategy or commands change | Update `.opencode/instructions/testing.md` |
| Runtime key, F1 setting or launcher option changes | Follow the gates in [docs/SETTINGS.md](../../docs/SETTINGS.md#settings-the-two-files-the-two-layers-and-who-maintains-what) |
| Release invariants or licensing rules change | Update [docs/INVARIANTS.md](../../docs/INVARIANTS.md) and `AGENTS.md` |

---

## ADR format

```
.opencode/instructions/adr/
  0001-record-architecture-decisions.md
  0002-<short-imperative-title>.md
```

Each ADR contains **Title**, **Status**, **Context**, **Decision**, **Consequences** and **Open questions**. Accepted ADRs are immutable; record a new ADR and mark the old one superseded instead of editing its Decision section.

---

## Actions doc format

- What triggers the workflow.
- Which scripts, modules or executables are involved.
- Which external tools or inputs are called.
- What is written and where.
- Error cases and operational constraints (single-instance game, append-only cache, no game data).

---

## Domain doc format

- What the concept is and why it exists.
- Its files, fields or schema.
- Its relationships to other concepts.
- Rules and invariants that always hold.

---

## Open questions

- Should `.opencode/instructions/` be checked by a markdown linter in CI?
- Should the instruction docs be generated from `docs/` instead of maintained as linked summaries?
