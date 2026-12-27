# Domain: Setup Engine

`tools/setup/xc3_setup.py` is the single engine that turns a player's `.nup` into a playable install and that both the launcher and RecompLauncher drive. A release ships it as `engine/xc3_setup.py`.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| Data folder | path | Default `recompdata`, or `RECOMPLAUNCHER_DATA` when set. |
| `build.json` | file | Stage fingerprints and completion state under `<data>/`. |
| `complete` | marker | Written after all stages pass. |
| Stages | list | `check`, `tools`, `extract`, `lift`, `compile`, `link`, `shaders`, `config`. |
| Commands | CLI | `prepare`, `play`, `shaders`, `status`, `dlss`, `emit-env`. |
| Pinned tools | `tools/setup/deps.lock.json` | Pinned versions and hashes for downloads. |

---

## Relationships

- Invoked by `launcher/` (window and command modes) and RecompLauncher's manifest.
- Reads the **game dump** (`.nup` or cache), drives the **lift**, compiles with Zig, links against `xc3_rt.lib`, builds the **shader cache** and writes **settings**.
- Emits `GAME_ENV` consumed by `tools/run/play.ps1`.

---

## Rules and invariants

- Only `check` and `extract` read the `.nup`; later stages use the unpacked cache and verify `unpacked.json`.
- Stages are resumable and skip when their recorded fingerprint still matches.
- Output follows RecompLauncher's protocol: `progress <0..1> <text>`, `wrong-input game <reason>`, reason before non-zero exit.
- The release ships no game data and no Zig; Zig is downloaded on request with a pinned SHA-256.

---

## Lifecycle

`.nup` -> `prepare` stages -> `complete` -> `play` starts `bin/xc3_boot.exe`; a newer release triggers `prepare` again before launch.

---

## Open questions

- Should stage fingerprints include the launcher/engine version explicitly in addition to `RECIPE`?
