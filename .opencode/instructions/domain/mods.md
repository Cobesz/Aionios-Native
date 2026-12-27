# Domain: Mods

A mod is a folder under the player's `recompdata/mods` laid out as it would be on a console. It can overlay game files, patch code, convert Switch 1 models and provide cheat codes.

---

## Fields

| Field | Type | Description |
|-------|------|-------------|
| `romfs/` | directory | Replaces game files by path, including files inside `bf3.ard` and DLC archives. |
| `exefs/*.ips`, `*.pchtxt` | files | Code patches built into the game at the next start. |
| `cheats/<build id>.txt` | file | Atmosphère cheat lists, off until enabled in the F1 Cheats tab. |
| `cache/mods/` | directory | Converted Switch 1 model output. |
| `[mods] disabled` | `nxrt.ini` key | Listed mod folders turned off. |
| `tools/mods/` | code | Archive tools, ExeFS patcher, mod check, model conversion. |

---

## Relationships

- Consumes game files and the player's install through the **setup engine** and **runtime**.
- Manipulated through the launcher Mods page and the F1 Cheats tab.
- Switch 1 model conversion borrows shaders from the matching model in the player's own Switch 2 copy.

---

## Rules and invariants

- Code patches and code-rewriting cheats cannot be applied at run time; they are built in before startup.
- Mod contents are never committed and never included in releases.
- A mod folder's ambiguity (multiple romfs variants) or oversized code cave stops setup with a clear message.

---

## Lifecycle

Placed/disabled in `recompdata/mods` -> next start scans and converts models -> code patches trigger partial re-lift/recompile -> runtime overlay and selected cheats apply -> `mods:` lines in the session log record replacements.

---

## Open questions

- Should the launcher offer a diff preview before a code patch triggers a recompile?
