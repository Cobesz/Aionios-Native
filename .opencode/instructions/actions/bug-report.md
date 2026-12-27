# Action: Capture and Share a Bug Report

This workflow captures a reproducible snapshot (logs, build stamps, settings, optional screenshot/save) for troubleshooting without violating the single-instance or game-data rules.

---

## Trigger

A player presses F8 in game, then uses Bug report in the launcher; or a developer runs `tools/run/report.ps1` for a scripted headless run.

---

## Flow

### Step 1 — Capture
The report collector gathers recent logs, build stamps (`tools/run/build-stamp.ps1`), relevant settings and hardware/runtime details. F8 captures the moment so the log and screenshot correspond.

### Step 2 — Review
The bug report documentation describes what the report contains, including saves and screenshots that may be personal or game-derived. The user reviews before sharing.

### Step 3 — Triage
A maintainer reads the log (and `xc3_rt.map` for offset-to-symbol resolution), checks `[gfx] validation = 1` output, and reproduces with the operator's consent. Automation may read logs and snapshots at any time but never kills or restarts the operator's instance.

### Step 4 — Fix and verify
Attach the smallest reproducible scripted run (`XC2_PRESS`, `NXRT_PLAY_SELFTEST`, headless profile) and compare against a baseline with `settings_smoke.py` or `render_bench.py`.

---

## External tools called

| Tool | Why |
|------|-----|
| `tools/run/report.ps1`, `report.py` | Collects logs, stamps and settings. |
| `tools/run/build-stamp.ps1` | Identifies which build produced the executable. |
| `tools/run/capture_window.ps1` | Captures the game window without focus. |

---

## Files written

| Path | Operation | Notes |
|------|-----------|-------|
| Temporary report archive | create | Contains logs/settings/saves; review before publishing. |

---

## Error cases

| Condition | Behavior |
|-----------|----------|
| Build mismatch between exe and DLL | Stub refuses to start; report records both stamps. |
| Crash without log tail | `[debug] dump_ptrs` / `dump_at` switches can dump memory at a crash. |
| Visual-only issue | Start with Vulkan validation and compare TAAU / 1280x720 variants. |

---

## Open questions

- Should the report tool offer an explicit redaction pass for personal paths and names?
