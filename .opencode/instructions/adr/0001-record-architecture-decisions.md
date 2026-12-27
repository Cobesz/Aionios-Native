# 0001 — Record Architecture Decisions

**Status:** Accepted

## Context

Aionios Native is a large fork of a volatile upstream with a vendored runtime, a noisy changelog and AI-assisted development. Significant choices — the split between `xc3_boot.exe` and `xc3_rt.dll`, keeping the shader cache append-only, publishing hook address tables without game bytes, keeping the launcher thin — were previously explained only in `docs/INVARIANTS.md`, `AGENTS.md` and dated notes. New contributors and AI agents need a durable record of why the project is shaped this way.

## Decision

We record significant architectural decisions as Markdown ADRs in `.opencode/instructions/adr/` with four-digit incrementing prefixes. Each ADR contains Title, Status, Context, Decision, Consequences and Open questions. Instructions for agents are wired through `opencode.json`, with workflow, domain and convention docs under `.opencode/instructions/`, while `docs/` remains the canonical user and developer documentation.

## Consequences

- Every significant decision has a located paper trail.
- AI agents reading the instruction tree understand why constraints exist before editing.
- Writing an ADR adds small overhead per decision; intentional, because undocumented decisions get re-litigated.
- ADRs are immutable once Accepted: the decision section is superseded by a newer ADR rather than edited.
- The repository root gains two entries (`.opencode/` and `opencode.json`), so `tools/ci/check_invariants.py` must allow them in its top-level allowlist.

## Open questions

- Which of the existing decisions in `docs/INVARIANTS.md` should be backfilled as individual ADRs?
- Should rejected alternatives be recorded with `Status: Superseded` or kept only in the Consequences section?
